#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "imstb_truetype.h"

#include "EditorFontValidation.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string_view>

namespace Stratium::Editor::Detail {
    namespace {

        std::uint16_t ReadU16(const std::byte* data)
        {
            return static_cast<std::uint16_t>(
                (std::to_integer<std::uint8_t>(data[0]) << 8) |
                std::to_integer<std::uint8_t>(data[1]));
        }

        std::uint32_t ReadU32(const std::byte* data)
        {
            return (static_cast<std::uint32_t>(
                        std::to_integer<std::uint8_t>(data[0])) << 24) |
                   (static_cast<std::uint32_t>(
                        std::to_integer<std::uint8_t>(data[1])) << 16) |
                   (static_cast<std::uint32_t>(
                        std::to_integer<std::uint8_t>(data[2])) << 8) |
                   static_cast<std::uint32_t>(
                       std::to_integer<std::uint8_t>(data[3]));
        }

        bool HasTag(const std::byte* data, std::string_view tag)
        {
            return tag.size() == 4 &&
                   std::memcmp(data, tag.data(), tag.size()) == 0;
        }

        struct FontTable {
            std::size_t offset = 0;
            std::size_t size = 0;
            bool present = false;
        };

        bool ValidateFontDirectory(
            std::span<const std::byte> data, std::size_t font_offset,
            std::string& error)
        {
            if (font_offset > data.size() || data.size() - font_offset < 12) {
                error = "The TrueType font header is truncated.";
                return false;
            }

            const auto* header = data.data() + font_offset;
            if (std::memcmp(header, "\0\1\0\0", 4) != 0 &&
                !HasTag(header, "true")) {
                error = "Only TrueType outline fonts are supported.";
                return false;
            }

            const std::size_t table_count = ReadU16(header + 4);
            constexpr std::size_t TableRecordSize = 16;
            if (table_count == 0 ||
                table_count >
                    (data.size() - font_offset - 12) / TableRecordSize) {
                error = "The TrueType font table directory is invalid.";
                return false;
            }

            std::array<FontTable, 7> required_tables{};
            constexpr std::array<std::string_view, 7> RequiredTags{
                "cmap", "glyf", "head", "hhea", "hmtx", "loca", "maxp"};
            const auto* records = header + 12;
            for (std::size_t index = 0; index < table_count; ++index) {
                const auto* record = records + index * TableRecordSize;
                const std::size_t offset = ReadU32(record + 8);
                const std::size_t size = ReadU32(record + 12);
                if (offset > data.size() || size > data.size() - offset) {
                    error = "A TrueType font table extends beyond the file.";
                    return false;
                }
                for (std::size_t tag_index = 0;
                     tag_index < RequiredTags.size(); ++tag_index) {
                    if (HasTag(record, RequiredTags[tag_index])) {
                        required_tables[tag_index] = {offset, size, true};
                    }
                }
            }

            for (std::size_t index = 0; index < required_tables.size(); ++index) {
                if (!required_tables[index].present) {
                    error = "The TrueType font is missing a required table.";
                    return false;
                }
            }
            if (required_tables[0].size < 4 ||
                required_tables[2].size < 54 ||
                required_tables[3].size < 36 ||
                required_tables[4].size < 2 ||
                required_tables[5].size < 2 ||
                required_tables[6].size < 6) {
                error = "A required TrueType font table is truncated.";
                return false;
            }

            const auto& cmap = required_tables[0];
            const auto* cmap_data = data.data() + cmap.offset;
            const std::size_t encoding_count = ReadU16(cmap_data + 2);
            if (ReadU16(cmap_data) != 0 || encoding_count == 0 ||
                encoding_count > (cmap.size - 4) / 8) {
                error = "The TrueType font character map is invalid.";
                return false;
            }
            for (std::size_t index = 0; index < encoding_count; ++index) {
                const auto* encoding = cmap_data + 4 + index * 8;
                const std::size_t subtable_offset = ReadU32(encoding + 4);
                if (subtable_offset > cmap.size ||
                    cmap.size - subtable_offset < 2) {
                    error = "A TrueType font character map is out of bounds.";
                    return false;
                }
            }
            return true;
        }

        bool GetFontOffset(
            std::span<const std::byte> data, std::size_t& offset,
            std::string& error)
        {
            if (data.size() < 12) {
                error = "The TrueType font header is truncated.";
                return false;
            }
            if (!HasTag(data.data(), "ttcf")) {
                offset = 0;
                return true;
            }

            const auto version = ReadU32(data.data() + 4);
            if (data.size() < 16 ||
                (version != 0x00010000 && version != 0x00020000)) {
                error = "The TrueType font collection header is invalid.";
                return false;
            }
            const std::size_t font_count = ReadU32(data.data() + 8);
            if (font_count == 0 ||
                font_count > (data.size() - 12) / sizeof(std::uint32_t)) {
                error = "The TrueType font collection is truncated.";
                return false;
            }
            offset = ReadU32(data.data() + 12);
            if (offset > data.size() || data.size() - offset < 12) {
                error = "The first font in the collection is out of bounds.";
                return false;
            }
            return true;
        }

    } // namespace

    bool ValidateEditorFont(
        std::span<const std::byte> font_data, std::string& error)
    {
        if (font_data.size() <= 100 ||
            font_data.size() >
                static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            error = "The TrueType font must be larger than 100 bytes.";
            return false;
        }

        std::size_t font_offset = 0;
        if (!GetFontOffset(font_data, font_offset, error) ||
            !ValidateFontDirectory(font_data, font_offset, error)) {
            return false;
        }

        stbtt_fontinfo font_info{};
        if (!stbtt_InitFont(
                &font_info,
                reinterpret_cast<const unsigned char*>(font_data.data()),
                static_cast<int>(font_offset))) {
            error =
                "The font is malformed or unsupported by the TrueType rasterizer.";
            return false;
        }
        error.clear();
        return true;
    }

} // namespace Stratium::Editor::Detail
