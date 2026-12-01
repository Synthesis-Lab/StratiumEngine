#pragma once

namespace Stratium {

    constexpr int ENGINE_VERSION_MAJOR = 0;
    constexpr int ENGINE_VERSION_MINOR = 1;
    constexpr int ENGINE_VERSION_PATCH = 0;

#ifdef STRATIUM_DEBUG
    constexpr bool DEBUG_MODE = true;
#else
    constexpr bool DEBUG_MODE = false;
#endif

#ifdef STRATIUM_PLATFORM_WINDOWS
    constexpr bool PLATFORM_WINDOWS = true;
    constexpr bool PLATFORM_LINUX   = false;
    constexpr bool PLATFORM_MACOS   = false;
#elif defined(STRATIUM_PLATFORM_LINUX)
    constexpr bool PLATFORM_WINDOWS = false;
    constexpr bool PLATFORM_LINUX   = true;
    constexpr bool PLATFORM_MACOS   = false;
#elif defined(STRATIUM_PLATFORM_MACOS)
    constexpr bool PLATFORM_WINDOWS = false;
    constexpr bool PLATFORM_LINUX   = false;
    constexpr bool PLATFORM_MACOS   = true;
#else
    #error "Unsupported platform"
#endif

    constexpr float TARGET_FPS = 60.0f;

} // namespace Stratium
