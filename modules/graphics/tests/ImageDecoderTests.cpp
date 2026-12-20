#include "StratiumEngine/Graphics/ImageDecoder.hpp"
#include "ImageTestFixtures.hpp"

#include <array>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

    using Stratium::Graphics::DecodeImageAsset;
    using Stratium::Graphics::DecodedImage;
    using Stratium::Graphics::ImageAssetFormat;
    using Stratium::Graphics::TestFixtures::MakePng;
    using Stratium::Graphics::TestFixtures::MakeJpeg;
    using Stratium::Graphics::TestFixtures::MakeKtx2;
    using Stratium::Graphics::TestFixtures::WriteU32;
    using Stratium::Graphics::TestFixtures::WriteU64;

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void TestJpegDecodingAndMalformedInput()
    {
        const auto jpeg = MakeJpeg();
        DecodedImage decoded;
        std::string error;
        Check(DecodeImageAsset(
                  ImageAssetFormat::JPEG, jpeg, decoded, error),
            "valid JPEG should decode");
        Check(decoded.width == 2 && decoded.height == 2 &&
                  decoded.rgba8.size() == 16 &&
                  decoded.rgba8[3] == std::byte{0xFF},
            "JPEG should decode to RGBA8 with opaque alpha");
        Check(std::to_integer<unsigned int>(decoded.rgba8[0]) > 160u &&
                  std::to_integer<unsigned int>(decoded.rgba8[1]) < 100u &&
                  std::to_integer<unsigned int>(decoded.rgba8[2]) < 80u,
            "JPEG decoder should preserve the fixture's dominant pixel colors");

        constexpr std::array<std::byte, 4> Malformed{
            std::byte{0xFF}, std::byte{0xD8},
            std::byte{0xFF}, std::byte{0xD9}};
        Check(!DecodeImageAsset(
                  ImageAssetFormat::JPEG, Malformed, decoded, error) &&
                  !error.empty() && decoded.rgba8.empty(),
            "malformed JPEG should fail and clear the output image");
    }

    void TestPngDecodingPreservesPixelsAndAlpha()
    {
        const auto png = MakePng();
        Check(!png.empty(), "PNG fixture should encode successfully");
        DecodedImage decoded;
        std::string error;
        Check(DecodeImageAsset(ImageAssetFormat::PNG, png, decoded, error),
            "valid PNG should decode");
        Check(decoded.width == 2 && decoded.height == 2 &&
                  decoded.rgba8.size() == 16,
            "PNG should decode to a 2x2 RGBA8 image");
        Check(decoded.rgba8[0] == std::byte{0x10} &&
                  decoded.rgba8[1] == std::byte{0x20} &&
                  decoded.rgba8[2] == std::byte{0x30} &&
                  decoded.rgba8[3] == std::byte{0x40} &&
                  decoded.rgba8[4] == std::byte{0x50} &&
                  decoded.rgba8[7] == std::byte{0x80},
            "PNG decoder should preserve channel order and per-pixel alpha");

        constexpr std::array<std::byte, 4> Malformed{
            std::byte{0x89}, std::byte{0x50},
            std::byte{0x4E}, std::byte{0x47}};
        Check(!DecodeImageAsset(
                  ImageAssetFormat::PNG, Malformed, decoded, error) &&
                  !error.empty() && decoded.rgba8.empty(),
            "malformed PNG should fail and clear the output image");
    }

    void TestKtx2RgbaDecodingAndUnsupportedContent()
    {
        constexpr std::array<std::byte, 8> Pixels{
            std::byte{0x10}, std::byte{0x20}, std::byte{0x30}, std::byte{0xFF},
            std::byte{0x40}, std::byte{0x50}, std::byte{0x60}, std::byte{0x80}};
        auto ktx2 = MakeKtx2(2, 1, Pixels);
        DecodedImage decoded;
        std::string error;
        Check(DecodeImageAsset(
                  ImageAssetFormat::KTX2, ktx2, decoded, error),
            "uncompressed RGBA8 KTX2 should decode");
        Check(decoded.width == 2 && decoded.height == 1 &&
                  !decoded.srgb &&
                  decoded.rgba8.size() == Pixels.size() &&
                  decoded.rgba8 == std::vector<std::byte>(
                                       Pixels.begin(), Pixels.end()),
            "KTX2 base level should be copied in RGBA order");

        auto srgb_ktx2 = MakeKtx2(2, 1, Pixels, true);
        Check(DecodeImageAsset(
                  ImageAssetFormat::KTX2, srgb_ktx2, decoded, error) &&
                  decoded.srgb,
            "KTX2 sRGB format should be retained for GPU texture creation");

        auto flipped_ktx2 =
            MakeKtx2(2, 1, Pixels, false, "S=l,T=d");
        Check(DecodeImageAsset(
                  ImageAssetFormat::KTX2, flipped_ktx2, decoded, error) &&
                  decoded.rgba8[0] == Pixels[4],
            "KTX2 horizontal orientation metadata should be applied");

        WriteU32(ktx2, 44, 2);
        Check(!DecodeImageAsset(
                  ImageAssetFormat::KTX2, ktx2, decoded, error) &&
                  error.find("supercompression") != std::string::npos,
            "supercompressed KTX2 should fail with an explicit diagnostic");

        ktx2 = MakeKtx2(2, 1, Pixels);
        WriteU64(ktx2, 80, UINT64_MAX);
        Check(!DecodeImageAsset(
                  ImageAssetFormat::KTX2, ktx2, decoded, error) &&
                  !error.empty(),
            "truncated KTX2 level data should be rejected");
    }

} // namespace

int main()
{
    TestJpegDecodingAndMalformedInput();
    TestPngDecodingPreservesPixelsAndAlpha();
    TestKtx2RgbaDecodingAndUnsupportedContent();
    std::cout << "Image decoder tests passed.\n";
    return EXIT_SUCCESS;
}
