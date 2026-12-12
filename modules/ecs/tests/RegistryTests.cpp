#include "StratiumEngine/ECS/DeferredCommands.hpp"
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

    void TestDeferredCommandsDuringIteration()
    {
        Stratium::ECS::Registry registry;
        Stratium::ECS::DeferredCommands commands;
        const auto first = registry.CreateEntity();
        const auto second = registry.CreateEntity();
        const auto third = registry.CreateEntity();
        Stratium::ECS::Entity created_entity;
        registry.Emplace<Position>(first, Position{1.0f, 0.0f});
        registry.Emplace<Position>(second, Position{2.0f, 0.0f});
        registry.Emplace<Position>(third, Position{3.0f, 0.0f});
        registry.Emplace<Velocity>(second, Velocity{1.0f, 0.0f});

        commands.Enqueue([first](Stratium::ECS::Registry& target) {
            Check(target.DestroyEntity(first),
                "deferred entity destruction should succeed after iteration");
        });
        commands.Enqueue([second](Stratium::ECS::Registry& target) {
            Check(target.Remove<Velocity>(second),
                "deferred component removal should succeed after iteration");
        });
        commands.Enqueue([&commands, &created_entity](
                             Stratium::ECS::Registry& target) {
            created_entity = target.CreateEntity();
            target.Emplace<Position>(
                created_entity, Position{4.0f, 0.0f});
            commands.Enqueue([created_entity](
                                 Stratium::ECS::Registry& next_target) {
                next_target.Emplace<Velocity>(
                    created_entity, Velocity{2.0f, 0.0f});
            });
        });

        std::size_t visited = 0;
        bool flush_rejected = false;
        registry.Each<Position>(
            [&](Stratium::ECS::Entity entity, Position&) {
                ++visited;
                if (entity == first) {
                    try {
                        commands.Flush(registry);
                    } catch (const std::logic_error&) {
                        flush_rejected = true;
                    }
                }
            });
        Check(visited == 3,
            "iteration should see the stable component set before deferred commands run");
        Check(flush_rejected && commands.PendingCount() == 3,
            "flush during iteration should fail without consuming queued commands");
        Check(registry.IsAlive(first) && registry.Has<Velocity>(second),
            "rejected in-iteration flush must not mutate Registry structure");

        Check(commands.Flush(registry) == 3,
            "flush should execute the batch queued before playback");
        Check(
            commands.PendingCount() == 1 &&
                !registry.IsAlive(first) &&
                !registry.Has<Velocity>(second) &&
                registry.EntityCount() == 3,
            "commands should apply in order and commands queued during flush wait for next batch");
        Check(
            registry.Has<Position>(created_entity) &&
                !registry.Has<Velocity>(created_entity),
            "commands queued while flushing must not execute in the active batch");
        Check(commands.Flush(registry) == 1 && commands.PendingCount() == 0,
            "a later flush should execute commands deferred from the prior batch");
        Check(registry.Has<Velocity>(created_entity),
            "deferred component insertion should be applied on the next flush");
    }

    void TestDeferredCommandFailureRetention()
    {
        Stratium::ECS::Registry registry;
        Stratium::ECS::DeferredCommands commands;
        bool later_command_executed = false;
        commands.Enqueue([](Stratium::ECS::Registry&) {
            throw std::runtime_error("expected deferred command failure");
        });
        commands.Enqueue([&later_command_executed](
                             Stratium::ECS::Registry&) {
            later_command_executed = true;
        });

        bool failure_propagated = false;
        try {
            commands.Flush(registry);
        } catch (const std::runtime_error&) {
            failure_propagated = true;
        }
        Check(
            failure_propagated && !later_command_executed &&
                commands.PendingCount() == 1,
            "a failed command should propagate and leave later commands queued");
        Check(
            commands.Flush(registry) == 1 && later_command_executed &&
                commands.PendingCount() == 0,
            "remaining commands should still be executable after a failure");
    }

    void TestDeferredCommandReentrantFlushRejected()
    {
        Stratium::ECS::Registry registry;
        Stratium::ECS::DeferredCommands commands;
        bool reentrant_flush_rejected = false;
        commands.Enqueue([&commands, &reentrant_flush_rejected](
                             Stratium::ECS::Registry& target) {
            try {
                commands.Flush(target);
            } catch (const std::logic_error&) {
                reentrant_flush_rejected = true;
            }
        });

        Check(
            commands.Flush(registry) == 1 && reentrant_flush_rejected &&
                commands.PendingCount() == 0,
            "reentrant flush should be rejected without losing the active command");
    }
} // namespace

int main()
{
    TestEntityAndComponentLifecycle();
    TestGenerationAndStaleHandles();
    TestQueryIteration();
    TestStorageGrowth();
    TestDeferredCommandsDuringIteration();
    TestDeferredCommandFailureRetention();
    TestDeferredCommandReentrantFlushRejected();
    std::cout << "ECS tests passed.\n";
    return EXIT_SUCCESS;
}
