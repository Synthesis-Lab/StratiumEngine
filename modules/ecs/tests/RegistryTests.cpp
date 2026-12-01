#include "StratiumEngine/ECS/Registry.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

    struct Position {
        float x;
        float y;
    };

    struct Velocity {
        float x;
        float y;
    };

    struct Counter {
        int value;
    };

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void TestEntityAndComponentLifecycle()
    {
        Stratium::ECS::Registry registry;
        const auto entity = registry.CreateEntity();
        auto& position = registry.Emplace<Position>(entity, Position{1.0f, 2.0f});
        registry.Emplace<Velocity>(entity, Velocity{3.0f, 4.0f});

        Check(registry.IsAlive(entity), "new entity should be alive");
        Check(registry.EntityCount() == 1, "entity count should include the new entity");
        Check(registry.Has<Position>(entity), "component should be present");
        Check(registry.Get<Position>(entity).x == 1.0f, "component data should be accessible");
        position.y = 5.0f;
        Check(registry.Get<Position>(entity).y == 5.0f, "component references should be mutable");
        Check(registry.Remove<Velocity>(entity), "existing component should be removable");
        Check(!registry.Remove<Velocity>(entity), "removed component should not be removable twice");

        bool rejected_duplicate = false;
        try {
            registry.Emplace<Position>(entity, Position{});
        } catch (const std::logic_error&) {
            rejected_duplicate = true;
        }
        Check(rejected_duplicate, "duplicate component insertion should be rejected");
    }

    void TestGenerationAndStaleHandles()
    {
        Stratium::ECS::Registry registry;
        const auto original = registry.CreateEntity();
        registry.Emplace<Position>(original, Position{});
        Check(registry.DestroyEntity(original), "live entity should be destroyed");
        Check(!registry.IsAlive(original), "destroyed handle should be stale");
        Check(!registry.Has<Position>(original), "destroyed entity components should be removed");
        Check(!registry.DestroyEntity(original), "stale entity should not be destroyable again");

        const auto replacement = registry.CreateEntity();
        Check(replacement.index == original.index, "destroyed slot should be reused");
        Check(replacement.generation != original.generation, "reused slot should advance its generation");
        Check(!registry.IsAlive(original), "old generation should remain stale after slot reuse");

        bool rejected_stale_access = false;
        try {
            registry.Emplace<Position>(original, Position{});
        } catch (const std::invalid_argument&) {
            rejected_stale_access = true;
        }
        Check(rejected_stale_access, "stale handles must not access component storage");
    }

    void TestQueryIteration()
    {
        Stratium::ECS::Registry registry;
        for (int index = 0; index < 100; ++index) {
            const auto entity = registry.CreateEntity();
            registry.Emplace<Position>(entity, Position{static_cast<float>(index), 1.0f});
            if (index % 2 == 0) {
                registry.Emplace<Velocity>(entity, Velocity{2.0f, 0.0f});
            }
        }

        int visited = 0;
        registry.Each<Position, Velocity>([&](Stratium::ECS::Entity, Position& position, Velocity& velocity) {
            position.x += velocity.x;
            ++visited;
        });
        Check(visited == 50, "query should visit entities with all requested components");

        visited = 0;
        registry.Each<std::string>([&](Stratium::ECS::Entity, std::string&) { ++visited; });
        Check(visited == 0, "query over a missing component pool should be empty");
        Check(registry.EntityCount() == 100, "query iteration should not change entity count");

        bool mutation_rejected = false;
        registry.Each<Position>([&](Stratium::ECS::Entity entity, Position&) {
            if (!mutation_rejected) {
                try {
                    registry.DestroyEntity(entity);
                } catch (const std::logic_error&) {
                    mutation_rejected = true;
                }
            }
        });
        Check(mutation_rejected, "structural changes during iteration should be rejected");
        Check(registry.EntityCount() == 100, "rejected mutation should preserve registry state");
    }

    void TestStorageGrowth()
    {
        Stratium::ECS::Registry registry;
        constexpr int EntityCount = 20000;
        for (int index = 0; index < EntityCount; ++index) {
            const auto entity = registry.CreateEntity();
            registry.Emplace<Counter>(entity, Counter{index});
        }

        int sum = 0;
        registry.Each<Counter>([&](Stratium::ECS::Entity, Counter& counter) { sum += counter.value; });
        const auto expected = (EntityCount - 1) * EntityCount / 2;
        Check(sum == expected, "component storage should grow and retain all elements");
    }

} // namespace

int main()
{
    TestEntityAndComponentLifecycle();
    TestGenerationAndStaleHandles();
    TestQueryIteration();
    TestStorageGrowth();
    std::cout << "ECS tests passed.\n";
    return EXIT_SUCCESS;
}
