#pragma once

#include "StratiumEngine/ECS/Entity.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <limits>
#include <memory>
#include <stdexcept>
#include <typeindex>
#include <type_traits>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Stratium::ECS {

    class Registry {
    public:
        Entity CreateEntity()
        {
            RequireStructuralMutationAllowed();
            if (m_free_indices.empty()) {
                if (m_entities.size() >= Entity::InvalidIndex) {
                    throw std::length_error("ECS entity capacity exhausted.");
                }
                const auto index = static_cast<std::uint32_t>(m_entities.size());
                m_entities.emplace_back();
                return {index, m_entities.back().generation};
            }

            const auto index = m_free_indices.back();
            m_free_indices.pop_back();
            auto& slot = m_entities[index];
            slot.alive = true;
            return {index, slot.generation};
        }

        bool DestroyEntity(Entity entity)
        {
            if (!IsAlive(entity)) {
                return false;
            }
            RequireStructuralMutationAllowed();

            for (auto& [type, pool] : m_component_pools) {
                static_cast<void>(type);
                pool->Remove(entity);
            }

            auto& slot = m_entities[entity.index];
            slot.alive = false;
            ++slot.generation;
            if (slot.generation == 0) {
                ++slot.generation;
            }
            m_free_indices.push_back(entity.index);
            return true;
        }

        bool IsAlive(Entity entity) const noexcept
        {
            return entity.index < m_entities.size() &&
                m_entities[entity.index].alive &&
                m_entities[entity.index].generation == entity.generation;
        }

        template<typename Component, typename... Args>
        Component& Emplace(Entity entity, Args&&... args)
        {
            RequireAlive(entity);
            RequireStructuralMutationAllowed();
            return GetOrCreatePool<Component>().Emplace(entity, std::forward<Args>(args)...);
        }

        template<typename Component>
        Component* TryGet(Entity entity) noexcept
        {
            auto* pool = FindPool<Component>();
            return IsAlive(entity) && pool ? pool->TryGet(entity) : nullptr;
        }

        template<typename Component>
        const Component* TryGet(Entity entity) const noexcept
        {
            const auto* pool = FindPool<Component>();
            return IsAlive(entity) && pool ? pool->TryGet(entity) : nullptr;
        }

        template<typename Component>
        Component& Get(Entity entity)
        {
            auto* component = TryGet<Component>(entity);
            if (!component) {
                throw std::out_of_range("Entity does not contain the requested component.");
            }
            return *component;
        }

        template<typename Component>
        const Component& Get(Entity entity) const
        {
            const auto* component = TryGet<Component>(entity);
            if (!component) {
                throw std::out_of_range("Entity does not contain the requested component.");
            }
            return *component;
        }

        template<typename Component>
        bool Has(Entity entity) const noexcept
        {
            const auto* pool = FindPool<Component>();
            return IsAlive(entity) && pool && pool->Contains(entity);
        }

        template<typename Component>
        bool Remove(Entity entity)
        {
            auto* pool = FindPool<Component>();
            if (!IsAlive(entity) || !pool || !pool->Contains(entity)) {
                return false;
            }
            RequireStructuralMutationAllowed();
            return pool->Remove(entity);
        }

        std::size_t EntityCount() const noexcept
        {
            return m_entities.size() - m_free_indices.size();
        }

        std::vector<Entity> GetAliveEntities() const
        {
            std::vector<Entity> entities;
            entities.reserve(EntityCount());
            for (std::uint32_t index = 0; index < m_entities.size(); ++index) {
                const auto& slot = m_entities[index];
                if (slot.alive) {
                    entities.push_back({index, slot.generation});
                }
            }
            return entities;
        }

        bool IsIterating() const noexcept
        {
            return m_iteration_depth != 0;
        }

        std::size_t ComponentPoolCount() const noexcept
        {
            return m_component_pools.size();
        }

        std::size_t ActiveComponentPoolCount() const noexcept
        {
            std::size_t count = 0;
            for (const auto& [type, pool] : m_component_pools) {
                static_cast<void>(type);
                count += pool->Size() != 0;
            }
            return count;
        }

        template<typename Component>
        bool HasComponentPool() const noexcept
        {
            return FindPool<Component>() != nullptr;
        }

        template<typename Component>
        std::size_t ComponentPoolSize() const noexcept
        {
            const auto* pool = FindPool<Component>();
            return pool ? pool->Size() : 0;
        }

        template<typename... Components, typename Function>
        void Each(Function&& function)
        {
            static_assert(sizeof...(Components) > 0, "Each requires at least one component type.");

            auto pools = std::tuple{FindPool<Components>()...};
            if (!std::apply([](auto*... pool) { return (... && (pool != nullptr)); }, pools)) {
                return;
            }

            auto* smallest_pool = std::apply(
                [](auto*... pool) {
                    return std::min({static_cast<IPool*>(pool)...},
                        [](const IPool* left, const IPool* right) {
                            return left->Size() < right->Size();
                        });
                },
                pools);

            IterationGuard guard(*this);
            for (const Entity entity : smallest_pool->Entities()) {
                if (IsAlive(entity) && (Has<Components>(entity) && ...)) {
                    std::invoke(function, entity, Get<Components>(entity)...);
                }
            }
        }

    private:
        struct EntitySlot {
            std::uint32_t generation = 1;
            bool alive = true;
        };

        class IPool {
        public:
            virtual ~IPool() = default;
            virtual bool Remove(Entity entity) = 0;
            virtual std::size_t Size() const noexcept = 0;
            virtual const std::vector<Entity>& Entities() const noexcept = 0;
        };

        class IterationGuard {
        public:
            explicit IterationGuard(Registry& registry) : m_registry(registry)
            {
                ++m_registry.m_iteration_depth;
            }

            ~IterationGuard()
            {
                --m_registry.m_iteration_depth;
            }

            IterationGuard(const IterationGuard&) = delete;
            IterationGuard& operator=(const IterationGuard&) = delete;

        private:
            Registry& m_registry;
        };

        template<typename Component>
        class Pool final : public IPool {
        public:
            template<typename... Args>
            Component& Emplace(Entity entity, Args&&... args)
            {
                static_assert(std::is_move_constructible_v<Component>,
                    "ECS components must be move constructible.");
                static_assert(std::is_move_assignable_v<Component>,
                    "ECS components must be move assignable.");

                EnsureSparseIndex(entity.index);
                if (Contains(entity)) {
                    throw std::logic_error("Entity already has this component.");
                }

                m_entities.push_back(entity);
                try {
                    m_components.emplace_back(std::forward<Args>(args)...);
                } catch (...) {
                    m_entities.pop_back();
                    throw;
                }
                m_sparse[entity.index] = m_entities.size() - 1;
                return m_components.back();
            }

            Component* TryGet(Entity entity) noexcept
            {
                return Contains(entity) ? &m_components[m_sparse[entity.index]] : nullptr;
            }

            const Component* TryGet(Entity entity) const noexcept
            {
                return Contains(entity) ? &m_components[m_sparse[entity.index]] : nullptr;
            }

            bool Contains(Entity entity) const noexcept
            {
                if (entity.index >= m_sparse.size()) {
                    return false;
                }
                const auto dense_index = m_sparse[entity.index];
                return dense_index != InvalidDenseIndex &&
                    dense_index < m_entities.size() &&
                    m_entities[dense_index] == entity;
            }

            bool Remove(Entity entity) override
            {
                if (!Contains(entity)) {
                    return false;
                }

                const auto dense_index = m_sparse[entity.index];
                const auto last_index = m_entities.size() - 1;
                if (dense_index != last_index) {
                    m_entities[dense_index] = m_entities[last_index];
                    m_components[dense_index] = std::move(m_components[last_index]);
                    m_sparse[m_entities[dense_index].index] = dense_index;
                }
                m_entities.pop_back();
                m_components.pop_back();
                m_sparse[entity.index] = InvalidDenseIndex;
                return true;
            }

            std::size_t Size() const noexcept override
            {
                return m_entities.size();
            }

            const std::vector<Entity>& Entities() const noexcept override
            {
                return m_entities;
            }

        private:
            static constexpr std::size_t InvalidDenseIndex = std::numeric_limits<std::size_t>::max();

            void EnsureSparseIndex(std::uint32_t index)
            {
                if (index >= m_sparse.size()) {
                    m_sparse.resize(static_cast<std::size_t>(index) + 1, InvalidDenseIndex);
                }
            }

            std::vector<std::size_t> m_sparse;
            std::vector<Entity> m_entities;
            std::vector<Component> m_components;
        };

        void RequireAlive(Entity entity) const
        {
            if (!IsAlive(entity)) {
                throw std::invalid_argument("Cannot access components through an invalid entity.");
            }
        }

        void RequireStructuralMutationAllowed() const
        {
            if (m_iteration_depth != 0) {
                throw std::logic_error("Structural ECS changes are not allowed during component iteration.");
            }
        }

        template<typename Component>
        Pool<Component>& GetOrCreatePool()
        {
            const std::type_index type(typeid(Component));
            const auto found = m_component_pools.find(type);
            if (found != m_component_pools.end()) {
                return static_cast<Pool<Component>&>(*found->second);
            }

            auto pool = std::make_unique<Pool<Component>>();
            auto* result = pool.get();
            m_component_pools.emplace(type, std::move(pool));
            return *result;
        }

        template<typename Component>
        Pool<Component>* FindPool() noexcept
        {
            const auto found = m_component_pools.find(std::type_index(typeid(Component)));
            return found == m_component_pools.end()
                ? nullptr
                : static_cast<Pool<Component>*>(found->second.get());
        }

        template<typename Component>
        const Pool<Component>* FindPool() const noexcept
        {
            const auto found = m_component_pools.find(std::type_index(typeid(Component)));
            return found == m_component_pools.end()
                ? nullptr
                : static_cast<const Pool<Component>*>(found->second.get());
        }

        std::vector<EntitySlot> m_entities;
        std::vector<std::uint32_t> m_free_indices;
        std::unordered_map<std::type_index, std::unique_ptr<IPool>> m_component_pools;
        std::size_t m_iteration_depth = 0;
    };

} // namespace Stratium::ECS
