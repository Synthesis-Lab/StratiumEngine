#pragma once

#include <cstddef>
#include <cstdlib>

namespace Stratium::Scripting::Detail {

    class LuaHeapAllocator {
    public:
        explicit LuaHeapAllocator(std::size_t limit) noexcept : m_limit(limit) {}

        static void* Reallocate(
            void* user_data, void* pointer, std::size_t old_size,
            std::size_t new_size) noexcept
        {
            return static_cast<LuaHeapAllocator*>(user_data)->Resize(
                pointer, old_size, new_size);
        }

        std::size_t UsedBytes() const noexcept { return m_used; }
        std::size_t PeakBytes() const noexcept { return m_peak; }
        std::size_t LimitBytes() const noexcept { return m_limit; }
        bool WasQuotaExceeded() const noexcept { return m_quota_exceeded; }
        void ClearQuotaExceeded() noexcept { m_quota_exceeded = false; }

    private:
        void* Resize(
            void* pointer, std::size_t old_size,
            std::size_t new_size) noexcept
        {
            if (new_size == 0) {
                std::free(pointer);
                if (pointer) {
                    m_used -= old_size > m_used ? m_used : old_size;
                }
                return nullptr;
            }

            const auto accounted_old = pointer
                ? (old_size > m_used ? m_used : old_size)
                : 0;
            const auto retained = m_used - accounted_old;
            if (retained > m_limit || new_size > m_limit - retained) {
                m_quota_exceeded = true;
                return nullptr;
            }

            void* resized = std::realloc(pointer, new_size);
            if (!resized) {
                return nullptr;
            }
            m_used = retained + new_size;
            if (m_used > m_peak) {
                m_peak = m_used;
            }
            return resized;
        }

        std::size_t m_limit;
        std::size_t m_used = 0;
        std::size_t m_peak = 0;
        bool m_quota_exceeded = false;
    };

} // namespace Stratium::Scripting::Detail
