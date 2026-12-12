#include "StratiumEngine/Graphics/ImageDecoder.hpp"

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string_view>
#include <utility>

namespace Stratium::Graphics {
    namespace {

        constexpr std::size_t MaxEncodedImageBytes = 128u * 1024u * 1024u;
        constexpr std::uint32_t MaxImageDimension = 16384;
        constexpr std::uint64_t MaxDecodedPixels = 64u * 1024u * 1024u;
        constexpr std::array<std::byte, 12> Ktx2Identifier{
            std::byte{0xAB}, std::byte{0x4B}, std::byte{0x54}, std::byte{0x58},
            std::byte{0x20}, std::byte{0x32}, std::byte{0x30}, std::byte{0xBB},
            std::byte{0x0D}, std::byte{0x0A}, std::byte{0x1A}, std::byte{0x0A}};

        bool IsRangeValid(
            std::uint64_t offset, std::uint64_t length,
            std::size_t total_size) noexcept
        {
            return offset <= total_size && length <= total_size - offset;
        }

        bool RangesOverlap(
            std::uint64_t first_offset, std::uint64_t first_size,
            std::uint64_t second_offset, std::uint64_t second_size) noexcept
        {
            return first_offset < second_offset + second_size &&
                   second_offset < first_offset + first_size;
        }

        bool ReadU16(
            std::span<const std::byte> bytes, std::size_t offset,
            std::uint16_t& value) noexcept
        {
            if (!IsRangeValid(offset, 2, bytes.size())) {
                return false;
            }
            value = static_cast<std::uint16_t>(
                std::to_integer<std::uint8_t>(bytes[offset]) |
                (static_cast<std::uint16_t>(
                     std::to_integer<std::uint8_t>(bytes[offset + 1]))
                 << 8u));
            return true;
        }

        bool ReadBEU16(
            std::span<const std::byte> bytes, std::size_t offset,
            std::uint16_t& value) noexcept
        {
            if (!IsRangeValid(offset, 2, bytes.size())) {
                return false;
            }
            value = static_cast<std::uint16_t>(
                (static_cast<std::uint16_t>(
                     std::to_integer<std::uint8_t>(bytes[offset]))
                 << 8u) |
                std::to_integer<std::uint8_t>(bytes[offset + 1]));
            return true;
        }

        bool ReadBEU32(
            std::span<const std::byte> bytes, std::size_t offset,
            std::uint32_t& value) noexcept
        {
            if (!IsRangeValid(offset, 4, bytes.size())) {
                return false;
            }
            value = 0;
            for (std::size_t index = 0; index < 4; ++index) {
                value = (value << 8u) |
                        std::to_integer<std::uint8_t>(bytes[offset + index]);
            }
            return true;
        }

        bool ValidatePngDimensions(
            std::span<const std::byte> bytes, std::string& error)
        {
            constexpr std::array<std::byte, 8> Signature{
                std::byte{0x89}, std::byte{0x50}, std::byte{0x4E},
                std::byte{0x47}, std::byte{0x0D}, std::byte{0x0A},
                std::byte{0x1A}, std::byte{0x0A}};
            std::uint32_t width = 0;
            std::uint32_t height = 0;
            if (bytes.size() < 24 ||
                !std::equal(Signature.begin(), Signature.end(), bytes.begin()) ||
                !ReadBEU32(bytes, 8, width) || width != 13 ||
                bytes[12] != std::byte{0x49} ||
                bytes[13] != std::byte{0x48} ||
                bytes[14] != std::byte{0x44} ||
                bytes[15] != std::byte{0x52} ||
                !ReadBEU32(bytes, 16, width) ||
                !ReadBEU32(bytes, 20, height) || width == 0 || height == 0 ||
                width > MaxImageDimension || height > MaxImageDimension ||
                static_cast<std::uint64_t>(width) * height >
                    MaxDecodedPixels) {
                error = "PNG header is invalid or dimensions exceed supported limits.";
                return false;
            }
            return true;
        }

        bool ReadU32(
            std::span<const std::byte> bytes, std::size_t offset,
            std::uint32_t& value) noexcept
        {
            if (!IsRangeValid(offset, 4, bytes.size())) {
                return false;
            }
            value = 0;
            for (std::size_t index = 0; index < 4; ++index) {
                value |= static_cast<std::uint32_t>(
                             std::to_integer<std::uint8_t>(
                                 bytes[offset + index]))
                         << (index * 8u);
            }
            return true;
        }

        bool ReadU64(
            std::span<const std::byte> bytes, std::size_t offset,
            std::uint64_t& value) noexcept
        {
            if (!IsRangeValid(offset, 8, bytes.size())) {
                return false;
            }
            value = 0;
            for (std::size_t index = 0; index < 8; ++index) {
                value |= static_cast<std::uint64_t>(
                             std::to_integer<std::uint8_t>(
                                 bytes[offset + index]))
                         << (index * 8u);
            }
            return true;
        }

        bool ValidateJpegDimensions(
            std::span<const std::byte> bytes, std::string& error)
        {
            if (bytes.size() < 4 ||
                bytes[0] != std::byte{0xFF} ||
                bytes[1] != std::byte{0xD8}) {
                error = "JPEG data has no valid SOI marker.";
                return false;
            }

            std::size_t offset = 2;
            while (offset < bytes.size()) {
                if (bytes[offset] != std::byte{0xFF}) {
                    error = "JPEG marker sequence is malformed.";
                    return false;
                }
                while (offset < bytes.size() &&
                       bytes[offset] == std::byte{0xFF}) {
                    ++offset;
                }
                if (offset >= bytes.size()) {
                    break;
                }
                const auto marker =
                    std::to_integer<std::uint8_t>(bytes[offset++]);
                if (marker == 0xD9 || marker == 0xDA) {
                    break;
                }
                if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD8)) {
                    continue;
                }

                std::uint16_t segment_length = 0;
                if (!ReadBEU16(bytes, offset, segment_length) ||
                    segment_length < 2 ||
                    !IsRangeValid(offset, segment_length, bytes.size())) {
                    error = "JPEG contains a truncated or invalid segment.";
                    return false;
                }
                const bool is_start_of_frame =
                    (marker >= 0xC0 && marker <= 0xC3) ||
                    (marker >= 0xC5 && marker <= 0xC7) ||
                    (marker >= 0xC9 && marker <= 0xCB) ||
                    (marker >= 0xCD && marker <= 0xCF);
                if (is_start_of_frame) {
                    if (segment_length < 8) {
                        error = "JPEG frame header is truncated.";
                        return false;
                    }
                    std::uint16_t height = 0;
                    std::uint16_t width = 0;
                    if (!ReadBEU16(bytes, offset + 3, height) ||
                        !ReadBEU16(bytes, offset + 5, width) ||
                        width == 0 || height == 0 ||
                        width > MaxImageDimension ||
                        height > MaxImageDimension ||
                        static_cast<std::uint64_t>(width) * height >
                            MaxDecodedPixels) {
                        error = "JPEG dimensions exceed supported limits.";
                        return false;
                    }
                    return true;
                }
                offset += segment_length;
            }
            error = "JPEG has no supported frame header.";
            return false;
        }

        bool DecodeSurface(
            SDL_Surface* decoded, std::string_view format,
            DecodedImage& image, std::string& error)
        {
            if (!decoded) {
                error = "Could not decode " + std::string{format} + ": ";
                error += SDL_GetError();
                return false;
            }
            SDL_Surface* rgba = SDL_ConvertSurface(
                decoded, SDL_PIXELFORMAT_RGBA32);
            SDL_DestroySurface(decoded);
            if (!rgba) {
                error = "Could not convert " + std::string{format} +
                        " to RGBA8: ";
                error += SDL_GetError();
                return false;
            }
            if (rgba->w <= 0 || rgba->h <= 0 || rgba->pitch <= 0 ||
                static_cast<std::uint32_t>(rgba->w) > MaxImageDimension ||
                static_cast<std::uint32_t>(rgba->h) > MaxImageDimension ||
                static_cast<std::uint64_t>(rgba->w) * rgba->h >
                    MaxDecodedPixels ||
                static_cast<std::uint64_t>(rgba->w) * 4u >
                    static_cast<std::uint64_t>(rgba->pitch)) {
                error = "Decoded " + std::string{format} +
                        " has invalid or unsupported dimensions/row pitch.";
                SDL_DestroySurface(rgba);
                return false;
            }

            const auto width = static_cast<std::uint32_t>(rgba->w);
            const auto height = static_cast<std::uint32_t>(rgba->h);
            const std::size_t row_size = static_cast<std::size_t>(width) * 4;
            const auto decoded_size =
                static_cast<std::uint64_t>(row_size) * height;
            if (decoded_size > std::numeric_limits<std::uint32_t>::max()) {
                error = "Decoded image exceeds SDL_GPU's supported upload size.";
                SDL_DestroySurface(rgba);
                return false;
            }
            if (!SDL_LockSurface(rgba)) {
                error = "Could not lock decoded image surface: ";
                error += SDL_GetError();
                SDL_DestroySurface(rgba);
                return false;
            }

            image.width = width;
            image.height = height;
            image.rgba8.resize(static_cast<std::size_t>(decoded_size));
            const auto* source_pixels =
                static_cast<const std::byte*>(rgba->pixels);
            for (std::size_t row = 0; row < height; ++row) {
                std::memcpy(
                    image.rgba8.data() + row * row_size,
                    source_pixels + row * static_cast<std::size_t>(rgba->pitch),
                    row_size);
            }
            SDL_UnlockSurface(rgba);
            SDL_DestroySurface(rgba);
            return true;
        }

        bool ValidateKtx2Dfd(
            std::span<const std::byte> bytes, std::uint32_t offset,
            std::uint32_t length, bool srgb, std::string& error)
        {
            std::uint32_t total_size = 0;
            std::uint16_t vendor_id = 0;
            std::uint16_t descriptor_type = 0;
            std::uint16_t version = 0;
            std::uint16_t descriptor_block_size = 0;
            if (length != 92 || !ReadU32(bytes, offset, total_size) ||
                total_size != length ||
                !ReadU16(bytes, static_cast<std::size_t>(offset) + 4,
                         vendor_id) ||
                !ReadU16(bytes, static_cast<std::size_t>(offset) + 6,
                         descriptor_type) ||
                !ReadU16(bytes, static_cast<std::size_t>(offset) + 8,
                         version) ||
                !ReadU16(bytes, static_cast<std::size_t>(offset) + 10,
                         descriptor_block_size) ||
                vendor_id != 0 || descriptor_type != 0 || version != 2 ||
                descriptor_block_size != 88 ||
                std::to_integer<std::uint8_t>(bytes[offset + 12]) != 1 ||
                std::to_integer<std::uint8_t>(bytes[offset + 15]) != 0 ||
                std::to_integer<std::uint8_t>(bytes[offset + 14]) !=
                    (srgb ? 2 : 1) ||
                std::to_integer<std::uint8_t>(bytes[offset + 16]) != 0 ||
                std::to_integer<std::uint8_t>(bytes[offset + 17]) != 0 ||
                std::to_integer<std::uint8_t>(bytes[offset + 18]) != 0 ||
                std::to_integer<std::uint8_t>(bytes[offset + 19]) != 0 ||
                std::to_integer<std::uint8_t>(bytes[offset + 20]) != 4) {
                error = "KTX2 data format descriptor is not RGBA8.";
                return false;
            }
            for (std::size_t plane = 1; plane < 8; ++plane) {
                if (bytes[offset + 20 + plane] != std::byte{0}) {
                    error = "KTX2 RGBA8 descriptor has an unsupported plane layout.";
                    return false;
                }
            }

            constexpr std::array<std::uint8_t, 4> Channels{0, 1, 2, 15};
            for (std::size_t channel = 0; channel < Channels.size(); ++channel) {
                const std::size_t sample_offset =
                    static_cast<std::size_t>(offset) + 28 + channel * 16;
                std::uint16_t bit_offset = 0;
                if (!ReadU16(bytes, sample_offset, bit_offset) ||
                    bit_offset != channel * 8 ||
                    std::to_integer<std::uint8_t>(
                        bytes[sample_offset + 2]) != 7 ||
                    std::to_integer<std::uint8_t>(
                        bytes[sample_offset + 3]) != Channels[channel]) {
                    error = "KTX2 data format descriptor has unsupported channels.";
                    return false;
                }
                for (std::size_t position = 4; position < 8; ++position) {
                    if (bytes[sample_offset + position] != std::byte{0}) {
                        error =
                            "KTX2 RGBA8 sample positions are unsupported.";
                        return false;
                    }
                }
                std::uint32_t lower = 0;
                std::uint32_t upper = 0;
                if (!ReadU32(bytes, sample_offset + 8, lower) ||
                    !ReadU32(bytes, sample_offset + 12, upper) ||
                    lower != 0 ||
                    upper != 255) {
                    error = "KTX2 data format descriptor has unsupported channel ranges.";
                    return false;
                }
            }
            return true;
        }

        bool ParseKtx2Metadata(
            std::span<const std::byte> bytes, std::uint32_t offset,
            std::uint32_t length, bool& flip_x, bool& flip_y,
            std::string& error)
        {
            std::size_t cursor = offset;
            const std::size_t end = cursor + length;
            std::size_t entry_count = 0;
            bool found_orientation = false;
            bool found_swizzle = false;
            bool found_premultiplied_alpha = false;
            while (cursor < end) {
                std::uint32_t entry_length = 0;
                if (++entry_count > 4096 ||
                    !ReadU32(bytes, cursor, entry_length) ||
                    entry_length == 0 ||
                    !IsRangeValid(cursor + 4, entry_length, end)) {
                    error = "KTX2 key/value metadata is malformed.";
                    return false;
                }
                const std::size_t entry_start = cursor + 4;
                const std::size_t entry_end = entry_start + entry_length;
                const auto* entry_chars = reinterpret_cast<const char*>(
                    bytes.data() + entry_start);
                std::size_t key_length = 0;
                while (key_length < entry_length &&
                       entry_chars[key_length] != '\0') {
                    ++key_length;
                }
                if (key_length == 0 || key_length == entry_length) {
                    error = "KTX2 metadata contains an invalid key.";
                    return false;
                }
                std::string_view key{entry_chars, key_length};
                std::size_t value_length =
                    entry_length - key_length - 1;
                while (value_length > 0 &&
                       entry_chars[key_length + value_length] == '\0') {
                    --value_length;
                }
                const std::string_view value{
                    entry_chars + key_length + 1, value_length};
                if (key == "KTXorientation") {
                    if (found_orientation ||
                        (value != "S=r,T=d" && value != "S=r,T=u" &&
                         value != "S=l,T=d" && value != "S=l,T=u")) {
                        error =
                            "KTX2 orientation metadata is duplicated or unsupported.";
                        return false;
                    }
                    found_orientation = true;
                    flip_x = value[2] == 'l';
                    flip_y = value[6] == 'u';
                } else if (key == "KTXswizzle") {
                    if (found_swizzle || value != "rgba") {
                        error =
                            "KTX2 swizzle metadata is duplicated or unsupported.";
                        return false;
                    }
                    found_swizzle = true;
                } else if (key == "KTXpremultipliedAlpha") {
                    if (found_premultiplied_alpha ||
                        (value != "0" && value != "false")) {
                        error =
                            "Premultiplied-alpha KTX2 data is unsupported.";
                        return false;
                    }
                    found_premultiplied_alpha = true;
                }

                const std::size_t padded_entry_length =
                    (static_cast<std::size_t>(entry_length) + 3u) & ~3u;
                const std::size_t next_cursor =
                    cursor + 4 + padded_entry_length;
                if (next_cursor > end) {
                    error = "KTX2 key/value padding is truncated.";
                    return false;
                }
                cursor = next_cursor;
            }
            return cursor == end;
        }

        bool DecodeKtx2(
            std::span<const std::byte> bytes, DecodedImage& image,
            std::string& error)
        {
            if (bytes.size() < 104 ||
                !std::equal(
                    Ktx2Identifier.begin(), Ktx2Identifier.end(),
                    bytes.begin())) {
                error = "KTX2 header or identifier is invalid.";
                return false;
            }

            std::uint32_t vk_format = 0;
            std::uint32_t type_size = 0;
            std::uint32_t width = 0;
            std::uint32_t height = 0;
            std::uint32_t depth = 0;
            std::uint32_t layer_count = 0;
            std::uint32_t face_count = 0;
            std::uint32_t level_count = 0;
            std::uint32_t supercompression = 0;
            std::uint32_t dfd_offset = 0;
            std::uint32_t dfd_length = 0;
            std::uint32_t kvd_offset = 0;
            std::uint32_t kvd_length = 0;
            std::uint64_t sgd_offset = 0;
            std::uint64_t sgd_length = 0;
            if (!ReadU32(bytes, 12, vk_format) ||
                !ReadU32(bytes, 16, type_size) ||
                !ReadU32(bytes, 20, width) ||
                !ReadU32(bytes, 24, height) ||
                !ReadU32(bytes, 28, depth) ||
                !ReadU32(bytes, 32, layer_count) ||
                !ReadU32(bytes, 36, face_count) ||
                !ReadU32(bytes, 40, level_count) ||
                !ReadU32(bytes, 44, supercompression) ||
                !ReadU32(bytes, 48, dfd_offset) ||
                !ReadU32(bytes, 52, dfd_length) ||
                !ReadU32(bytes, 56, kvd_offset) ||
                !ReadU32(bytes, 60, kvd_length) ||
                !ReadU64(bytes, 64, sgd_offset) ||
                !ReadU64(bytes, 72, sgd_length)) {
                error = "KTX2 header is truncated.";
                return false;
            }

            if ((vk_format != 37 && vk_format != 43) || type_size != 1 ||
                width == 0 || height == 0 || width > MaxImageDimension ||
                height > MaxImageDimension || depth != 0 ||
                (layer_count != 0 && layer_count != 1) || face_count != 1 ||
                level_count == 0 || level_count > 15 ||
                supercompression != 0 || sgd_offset != 0 || sgd_length != 0) {
                error =
                    "KTX2 supports only single-layer 2D RGBA8 UNORM/SRGB "
                    "textures without supercompression.";
                return false;
            }
            std::uint32_t max_levels = 1;
            for (std::uint32_t size = std::max(width, height);
                 size > 1; size >>= 1u) {
                ++max_levels;
            }
            if (level_count > max_levels) {
                error = "KTX2 mip level count exceeds its dimensions.";
                return false;
            }
            const std::uint64_t index_end =
                80u + static_cast<std::uint64_t>(level_count) * 24u;
            if (index_end > bytes.size() ||
                dfd_offset < index_end || dfd_offset % 4 != 0 ||
                !IsRangeValid(dfd_offset, dfd_length, bytes.size()) ||
                dfd_length < 28 ||
                (kvd_length != 0 &&
                 (kvd_offset < index_end || kvd_offset % 4 != 0 ||
                  !IsRangeValid(kvd_offset, kvd_length, bytes.size()))) ||
                (kvd_length == 0 && kvd_offset != 0) ||
                (kvd_length != 0 &&
                 RangesOverlap(
                     dfd_offset, dfd_length, kvd_offset, kvd_length))) {
                error = "KTX2 metadata offsets or lengths are invalid.";
                return false;
            }
            const bool srgb = vk_format == 43;
            if (!ValidateKtx2Dfd(
                    bytes, dfd_offset, dfd_length, srgb, error)) {
                return false;
            }
            bool flip_x = false;
            bool flip_y = false;
            if (kvd_length != 0 &&
                !ParseKtx2Metadata(
                    bytes, kvd_offset, kvd_length,
                    flip_x, flip_y, error)) {
                return false;
            }

            std::uint64_t total_image_bytes = 0;
            std::uint64_t base_offset = 0;
            std::array<std::pair<std::uint64_t, std::uint64_t>, 15>
                level_ranges{};
            for (std::uint32_t level = 0; level < level_count; ++level) {
                const std::size_t entry_offset =
                    80 + static_cast<std::size_t>(level) * 24;
                std::uint64_t level_offset = 0;
                std::uint64_t level_length = 0;
                std::uint64_t uncompressed_length = 0;
                if (!ReadU64(bytes, entry_offset, level_offset) ||
                    !ReadU64(bytes, entry_offset + 8, level_length) ||
                    !ReadU64(bytes, entry_offset + 16, uncompressed_length)) {
                    error = "KTX2 mip level index is truncated.";
                    return false;
                }
                const std::uint32_t mip_width =
                    std::max(1u, width >> level);
                const std::uint32_t mip_height =
                    std::max(1u, height >> level);
                const std::uint64_t expected_length =
                    static_cast<std::uint64_t>(mip_width) * mip_height * 4u;
                if (level_offset % 8 != 0 || level_length != expected_length ||
                    uncompressed_length != expected_length ||
                    !IsRangeValid(level_offset, level_length, bytes.size()) ||
                    level_offset < index_end ||
                    RangesOverlap(
                        level_offset, level_length, dfd_offset, dfd_length) ||
                    (kvd_length != 0 &&
                     RangesOverlap(
                         level_offset, level_length, kvd_offset, kvd_length))) {
                    error =
                        "KTX2 mip data is truncated or does not match RGBA8.";
                    return false;
                }
                for (std::uint32_t previous = 0; previous < level; ++previous) {
                    if (RangesOverlap(
                            level_offset, level_length,
                            level_ranges[previous].first,
                            level_ranges[previous].second)) {
                        error = "KTX2 mip data ranges overlap.";
                        return false;
                    }
                }
                level_ranges[level] = {level_offset, level_length};
                total_image_bytes += level_length;
                if (total_image_bytes >
                    MaxDecodedPixels * 4u) {
                    error = "KTX2 mip data exceeds the supported size limit.";
                    return false;
                }
                if (level == 0) {
                    base_offset = level_offset;
                }
            }

            const std::uint64_t base_length =
                static_cast<std::uint64_t>(width) * height * 4u;
            if (static_cast<std::uint64_t>(width) * height >
                    MaxDecodedPixels ||
                base_length > std::numeric_limits<std::size_t>::max()) {
                error = "KTX2 dimensions exceed supported limits.";
                return false;
            }
            image.width = width;
            image.height = height;
            image.srgb = srgb;
            const auto* data =
                bytes.data() + static_cast<std::size_t>(base_offset);
            image.rgba8.resize(static_cast<std::size_t>(base_length));
            if (!flip_x && !flip_y) {
                std::memcpy(
                    image.rgba8.data(), data,
                    static_cast<std::size_t>(base_length));
            } else {
                for (std::uint32_t row = 0; row < height; ++row) {
                    const std::uint32_t source_row =
                        flip_y ? height - row - 1 : row;
                    for (std::uint32_t column = 0; column < width; ++column) {
                        const std::uint32_t source_column =
                            flip_x ? width - column - 1 : column;
                        const std::size_t source_offset =
                            (static_cast<std::size_t>(source_row) * width +
                             source_column) *
                            4;
                        const std::size_t destination_offset =
                            (static_cast<std::size_t>(row) * width + column) *
                            4;
                        std::memcpy(
                            image.rgba8.data() + destination_offset,
                            data + source_offset, 4);
                    }
                }
            }
            return true;
        }

    } // namespace

    bool DecodeImageAsset(
        ImageAssetFormat format, std::span<const std::byte> bytes,
        DecodedImage& image, std::string& error)
    {
        image = {};
        error.clear();
        if (bytes.empty() || bytes.size() > MaxEncodedImageBytes) {
            error = "Image data is empty or exceeds the 128 MiB limit.";
            return false;
        }

        if (format == ImageAssetFormat::KTX2) {
            return DecodeKtx2(bytes, image, error);
        }

        SDL_IOStream* stream =
            SDL_IOFromConstMem(bytes.data(), bytes.size());
        if (!stream) {
            error = "Could not open image data: ";
            error += SDL_GetError();
            return false;
        }
        SDL_Surface* decoded = nullptr;
        if (format == ImageAssetFormat::PNG) {
            if (!ValidatePngDimensions(bytes, error)) {
                SDL_CloseIO(stream);
                return false;
            }
            decoded = SDL_LoadPNG_IO(stream, true);
        } else {
            if (!ValidateJpegDimensions(bytes, error)) {
                SDL_CloseIO(stream);
                return false;
            }
            decoded = IMG_Load_IO(stream, true);
        }
        if (!DecodeSurface(
                decoded,
                format == ImageAssetFormat::PNG ? "PNG" : "JPEG",
                image, error)) {
            return false;
        }
        return true;
    }

} // namespace Stratium::Graphics
