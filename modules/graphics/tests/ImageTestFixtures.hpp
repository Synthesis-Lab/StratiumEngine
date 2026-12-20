#pragma once

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <vector>

namespace Stratium::Graphics::TestFixtures {

    inline std::vector<std::byte> MakePng()
    {
        SDL_Surface* surface =
            SDL_CreateSurface(2, 2, SDL_PIXELFORMAT_RGBA32);
        if (!surface || !SDL_LockSurface(surface)) {
            if (surface) {
                SDL_DestroySurface(surface);
            }
            return {};
        }
        constexpr std::array<std::uint8_t, 16> Pixels{
            0x10, 0x20, 0x30, 0x40,
            0x50, 0x60, 0x70, 0x80,
            0x90, 0xA0, 0xB0, 0xC0,
            0xD0, 0xE0, 0xF0, 0xFF};
        auto* destination = static_cast<std::byte*>(surface->pixels);
        for (int row = 0; row < surface->h; ++row) {
            std::memcpy(
                destination + static_cast<std::size_t>(row) * surface->pitch,
                Pixels.data() + static_cast<std::size_t>(row) * surface->w * 4,
                static_cast<std::size_t>(surface->w) * 4);
        }
        SDL_UnlockSurface(surface);

        std::vector<std::byte> encoded(4096);
        SDL_IOStream* stream = SDL_IOFromMem(encoded.data(), encoded.size());
        if (!stream) {
            SDL_DestroySurface(surface);
            return {};
        }
        const bool saved = SDL_SavePNG_IO(surface, stream, false);
        const Sint64 encoded_size = SDL_TellIO(stream);
        SDL_CloseIO(stream);
        SDL_DestroySurface(surface);
        if (!saved || encoded_size <= 0 ||
            static_cast<std::uint64_t>(encoded_size) > encoded.size()) {
            return {};
        }
        encoded.resize(static_cast<std::size_t>(encoded_size));
        return encoded;
    }

    inline std::vector<std::byte> MakeJpeg()
    {
        SDL_Surface* surface =
            SDL_CreateSurface(2, 2, SDL_PIXELFORMAT_RGBA32);
        if (!surface || !SDL_LockSurface(surface)) {
            if (surface) {
                SDL_DestroySurface(surface);
            }
            return {};
        }
        auto* pixels = static_cast<std::byte*>(surface->pixels);
        for (int row = 0; row < surface->h; ++row) {
            for (int column = 0; column < surface->w; ++column) {
                const std::size_t offset =
                    static_cast<std::size_t>(row) * surface->pitch +
                    static_cast<std::size_t>(column) * 4;
                pixels[offset] = std::byte{0xD0};
                pixels[offset + 1] = std::byte{0x40};
                pixels[offset + 2] = std::byte{0x20};
                pixels[offset + 3] = std::byte{0xFF};
            }
        }
        SDL_UnlockSurface(surface);

        std::vector<std::byte> encoded(4096);
        SDL_IOStream* stream =
            SDL_IOFromMem(encoded.data(), encoded.size());
        if (!stream) {
            SDL_DestroySurface(surface);
            return {};
        }
        const bool saved = IMG_SaveJPG_IO(surface, stream, false, 90);
        const Sint64 encoded_size = SDL_TellIO(stream);
        SDL_CloseIO(stream);
        SDL_DestroySurface(surface);
        if (!saved || encoded_size <= 0 ||
            static_cast<std::uint64_t>(encoded_size) > encoded.size()) {
            return {};
        }
        encoded.resize(static_cast<std::size_t>(encoded_size));
        return encoded;
    }

    inline void WriteU16(
        std::vector<std::byte>& bytes, std::size_t offset,
        std::uint16_t value)
    {
        bytes[offset] = static_cast<std::byte>(value & 0xFFu);
        bytes[offset + 1] = static_cast<std::byte>((value >> 8u) & 0xFFu);
    }

    inline void WriteU32(
        std::vector<std::byte>& bytes, std::size_t offset,
        std::uint32_t value)
    {
        for (std::size_t index = 0; index < 4; ++index) {
            bytes[offset + index] =
                static_cast<std::byte>((value >> (index * 8u)) & 0xFFu);
        }
    }

    inline void WriteU64(
        std::vector<std::byte>& bytes, std::size_t offset,
        std::uint64_t value)
    {
        for (std::size_t index = 0; index < 8; ++index) {
            bytes[offset + index] =
                static_cast<std::byte>((value >> (index * 8u)) & 0xFFu);
        }
    }

    inline std::vector<std::byte> MakeKtx2(
        std::uint32_t width, std::uint32_t height,
        std::span<const std::byte> pixels, bool srgb = false,
        std::string_view orientation = {})
    {
        constexpr std::size_t DfdOffset = 104;
        constexpr std::size_t DfdLength = 92;
        constexpr std::size_t KvdOffset = DfdOffset + DfdLength;
        constexpr std::string_view OrientationKey = "KTXorientation";
        const std::size_t kvd_entry_length = orientation.empty()
            ? 0
            : OrientationKey.size() + 1 + orientation.size() + 1;
        const std::size_t kvd_length = orientation.empty()
            ? 0
            : 4 + ((kvd_entry_length + 3u) & ~3u);
        const std::size_t image_offset =
            (KvdOffset + kvd_length + 7u) & ~7u;
        std::vector<std::byte> bytes(image_offset + pixels.size());
        constexpr std::array<std::byte, 12> Identifier{
            std::byte{0xAB}, std::byte{0x4B}, std::byte{0x54}, std::byte{0x58},
            std::byte{0x20}, std::byte{0x32}, std::byte{0x30}, std::byte{0xBB},
            std::byte{0x0D}, std::byte{0x0A}, std::byte{0x1A}, std::byte{0x0A}};
        std::memcpy(bytes.data(), Identifier.data(), Identifier.size());
        WriteU32(bytes, 12, srgb ? 43 : 37);
        WriteU32(bytes, 16, 1);
        WriteU32(bytes, 20, width);
        WriteU32(bytes, 24, height);
        WriteU32(bytes, 36, 1);
        WriteU32(bytes, 40, 1);
        WriteU32(bytes, 48, DfdOffset);
        WriteU32(bytes, 52, DfdLength);
        if (kvd_length != 0) {
            WriteU32(bytes, 56, KvdOffset);
            WriteU32(bytes, 60, static_cast<std::uint32_t>(kvd_length));
            WriteU32(bytes, KvdOffset, static_cast<std::uint32_t>(
                                           kvd_entry_length));
            std::memcpy(
                bytes.data() + KvdOffset + 4,
                OrientationKey.data(), OrientationKey.size());
            bytes[KvdOffset + 4 + OrientationKey.size()] = std::byte{0};
            std::memcpy(
                bytes.data() + KvdOffset + 5 + OrientationKey.size(),
                orientation.data(), orientation.size());
            bytes[KvdOffset + 5 + OrientationKey.size() +
                  orientation.size()] = std::byte{0};
        }
        WriteU64(bytes, 80, image_offset);
        WriteU64(bytes, 88, pixels.size());
        WriteU64(bytes, 96, pixels.size());

        WriteU32(bytes, DfdOffset, DfdLength);
        WriteU16(bytes, DfdOffset + 8, 2);
        WriteU16(bytes, DfdOffset + 10, 88);
        bytes[DfdOffset + 12] = std::byte{1};
        bytes[DfdOffset + 13] = std::byte{1};
        bytes[DfdOffset + 14] = srgb ? std::byte{2} : std::byte{1};
        bytes[DfdOffset + 20] = std::byte{4};
        constexpr std::array<std::uint8_t, 4> Channels{0, 1, 2, 15};
        for (std::size_t channel = 0; channel < Channels.size(); ++channel) {
            const std::size_t sample_offset =
                DfdOffset + 28 + channel * 16;
            WriteU16(
                bytes, sample_offset,
                static_cast<std::uint16_t>(channel * 8));
            bytes[sample_offset + 2] = std::byte{7};
            bytes[sample_offset + 3] =
                static_cast<std::byte>(Channels[channel]);
            WriteU32(bytes, sample_offset + 12, 255);
        }
        std::memcpy(
            bytes.data() + image_offset, pixels.data(), pixels.size());
        return bytes;
    }

} // namespace Stratium::Graphics::TestFixtures
