#include "EditorFontValidation.hpp"

#include "imgui.h"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace {

    using Stratium::Editor::Detail::ValidateEditorFont;

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void WriteU16(std::byte* destination, std::uint16_t value)
    {
        destination[0] = static_cast<std::byte>(value >> 8);
        destination[1] = static_cast<std::byte>(value & 0xFF);
    }

    void WriteU32(std::byte* destination, std::uint32_t value)
    {
        destination[0] = static_cast<std::byte>((value >> 24) & 0xFF);
        destination[1] = static_cast<std::byte>((value >> 16) & 0xFF);
        destination[2] = static_cast<std::byte>((value >> 8) & 0xFF);
        destination[3] = static_cast<std::byte>(value & 0xFF);
    }

    void TestRejectsShortAndUnsupportedFontData()
    {
        std::string error;
        std::array<std::byte, 100> short_data{};
        Check(!ValidateEditorFont(short_data, error),
            "fonts of 100 bytes or less should be rejected");
        Check(!error.empty(), "short font rejection should explain the error");

        std::vector<std::byte> unsupported_data(128);
        Check(!ValidateEditorFont(unsupported_data, error),
            "non-font data should be rejected before rasterization");
        Check(!error.empty(),
            "unsupported font rejection should explain the error");
    }

    void TestRejectsOutOfBoundsFontTables()
    {
        std::vector<std::byte> font_data(128);
        font_data[0] = std::byte{0};
        font_data[1] = std::byte{1};
        font_data[2] = std::byte{0};
        font_data[3] = std::byte{0};
        WriteU16(font_data.data() + 4, 1);
        WriteU32(font_data.data() + 20, 0xFFFFFF00);
        WriteU32(font_data.data() + 24, 64);

        std::string error;
        Check(!ValidateEditorFont(font_data, error),
            "font tables outside the file should be rejected");
        Check(!error.empty(),
            "out-of-bounds table rejection should explain the error");
    }

    void TestRejectsTruncatedFontDirectory()
    {
        std::vector<std::byte> font_data(128);
        font_data[0] = std::byte{0};
        font_data[1] = std::byte{1};
        font_data[2] = std::byte{0};
        font_data[3] = std::byte{0};
        WriteU16(font_data.data() + 4, 0xFFFF);

        std::string error;
        Check(!ValidateEditorFont(font_data, error),
            "truncated font directories should be rejected");
        Check(!error.empty(),
            "truncated directory rejection should explain the error");
    }

    void TestAcceptsFontFile(const char* path)
    {
        std::ifstream input(path, std::ios::binary);
        Check(static_cast<bool>(input), "smoke-test font should be readable");
        const std::vector<char> contents{
            std::istreambuf_iterator<char>{input},
            std::istreambuf_iterator<char>{}};
        std::vector<std::byte> font_data(contents.size());
        for (std::size_t index = 0; index < contents.size(); ++index) {
            font_data[index] = static_cast<std::byte>(
                static_cast<unsigned char>(contents[index]));
        }

        std::string error;
        Check(ValidateEditorFont(font_data, error),
            "a valid TrueType font should pass validation");

        ImGui::CreateContext();
        ImFontConfig config;
        config.FontDataOwnedByAtlas = false;
        const auto font = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(
            font_data.data(), static_cast<int>(font_data.size()), 16.0f,
            &config);
        Check(font != nullptr,
            "a validated font should be accepted by the ImGui atlas");
        ImGui::DestroyContext();
    }

} // namespace

int main(int argc, char** argv)
{
    TestRejectsShortAndUnsupportedFontData();
    TestRejectsOutOfBoundsFontTables();
    TestRejectsTruncatedFontDirectory();
    if (argc == 2) {
        TestAcceptsFontFile(argv[1]);
    } else {
        Check(argc == 1, "provide at most one optional TTF smoke-test path");
    }
    return EXIT_SUCCESS;
}
