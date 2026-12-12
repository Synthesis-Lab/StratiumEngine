#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace Stratium::Graphics {

    enum class ImageAssetFormat {
        PNG,
        JPEG,
        KTX2
    };

    struct DecodedImage {
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        bool srgb = false;
        std::vector<std::byte> rgba8;
    };

    bool DecodeImageAsset(
        ImageAssetFormat format, std::span<const std::byte> bytes,
        DecodedImage& image, std::string& error);

} // namespace Stratium::Graphics
