#pragma once

#include <iostream>
#include <string>
#include <format>

namespace Stratium {

    // ============================================================================
    // Logger Class - Basit Loglama Sistemi
    // ============================================================================

    class Logger {
    public:
        Logger() = default;
        ~Logger() = default;

        // Basit log metotları
        void Info(const std::string& message);
        void Warn(const std::string& message);
        void Error(const std::string& message);
        void Debug(const std::string& message);
    };

} // namespace Stratium

// ============================================================================
// Logging Macros - Loglama Makroları (C++20 std::format kullanıyor)
// ============================================================================

#ifdef STRATIUM_DEBUG
    #define STRATIUM_LOG_INFO(fmt, ...) \
        std::cout << "[INFO] " << std::format(fmt __VA_OPT__(,) __VA_ARGS__) << std::endl

    #define STRATIUM_LOG_WARN(fmt, ...) \
        std::cerr << "[WARN] " << std::format(fmt __VA_OPT__(,) __VA_ARGS__) << std::endl

    #define STRATIUM_LOG_ERROR(fmt, ...) \
        std::cerr << "[ERROR] " << std::format(fmt __VA_OPT__(,) __VA_ARGS__) << std::endl

    #define STRATIUM_LOG_DEBUG(fmt, ...) \
        std::cout << "[DEBUG] " << std::format(fmt __VA_OPT__(,) __VA_ARGS__) << std::endl

    #define STRATIUM_LOG_TRACE(fmt, ...) \
        std::cout << "[TRACE] " << std::format(fmt __VA_OPT__(,) __VA_ARGS__) << std::endl
#else
    #define STRATIUM_LOG_INFO(fmt, ...) ((void)0)
    #define STRATIUM_LOG_WARN(fmt, ...) ((void)0)
    #define STRATIUM_LOG_ERROR(fmt, ...) ((void)0)
    #define STRATIUM_LOG_DEBUG(fmt, ...) ((void)0)
    #define STRATIUM_LOG_TRACE(fmt, ...) ((void)0)
#endif
