#pragma once

#include <compare>
#include <cstdint>
#include <limits>

namespace Stratium::ECS {

    struct Entity {
        static constexpr std::uint32_t InvalidIndex = std::numeric_limits<std::uint32_t>::max();

        std::uint32_t index = InvalidIndex;
        std::uint32_t generation = 0;

        constexpr explicit operator bool() const noexcept
        {
            return index != InvalidIndex;
        }

        constexpr auto operator<=>(const Entity&) const noexcept = default;
    };

} // namespace Stratium::ECS
