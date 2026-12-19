#pragma once

#include <ogg/ogg.h>
#include <vorbis/vorbisenc.h>

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace Stratium::Audio::TestFixtures {

    inline void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    inline void WriteOggPage(std::ofstream& file, const ogg_page& page)
    {
        file.write(reinterpret_cast<const char*>(page.header),
            static_cast<std::streamsize>(page.header_len));
        file.write(reinterpret_cast<const char*>(page.body),
            static_cast<std::streamsize>(page.body_len));
        Check(static_cast<bool>(file), "Vorbis OGG fixture should be writable");
    }

    inline void WriteToneOgg(const std::filesystem::path& path)
    {
        constexpr int SampleRate = 22050;
        constexpr int SampleCount = 4096;
        constexpr double ToneFrequency = 440.0;
        constexpr double Pi = 3.14159265358979323846;

        vorbis_info info{};
        vorbis_info_init(&info);
        Check(vorbis_encode_init_vbr(&info, 1, SampleRate, 0.4f) == 0,
            "Vorbis encoder should initialize");

        vorbis_comment comment{};
        vorbis_comment_init(&comment);
        vorbis_dsp_state dsp{};
        Check(vorbis_analysis_init(&dsp, &info) == 0,
            "Vorbis analysis should initialize");
        vorbis_block block{};
        Check(vorbis_block_init(&dsp, &block) == 0,
            "Vorbis block should initialize");
        ogg_stream_state stream{};
        Check(ogg_stream_init(&stream, 1) == 0,
            "Ogg stream should initialize");

        std::ofstream file{path, std::ios::binary};
        Check(static_cast<bool>(file), "Vorbis OGG fixture should be writable");

        ogg_packet header{};
        ogg_packet comment_header{};
        ogg_packet codebook_header{};
        Check(vorbis_analysis_headerout(
                  &dsp, &comment, &header, &comment_header, &codebook_header) == 0,
            "Vorbis headers should be generated");
        Check(ogg_stream_packetin(&stream, &header) == 0 &&
                  ogg_stream_packetin(&stream, &comment_header) == 0 &&
                  ogg_stream_packetin(&stream, &codebook_header) == 0,
            "Vorbis headers should be added to the Ogg stream");

        ogg_page page{};
        while (ogg_stream_flush(&stream, &page) != 0) {
            WriteOggPage(file, page);
        }

        auto** samples = vorbis_analysis_buffer(&dsp, SampleCount);
        Check(samples != nullptr, "Vorbis sample buffer should be available");
        for (int frame = 0; frame < SampleCount; ++frame) {
            samples[0][frame] = static_cast<float>(
                0.25 * std::sin(
                    2.0 * Pi * ToneFrequency * frame / SampleRate));
        }
        Check(vorbis_analysis_wrote(&dsp, SampleCount) == 0 &&
                  vorbis_analysis_wrote(&dsp, 0) == 0,
            "Vorbis samples should be submitted");

        bool end_of_stream = false;
        for (;;) {
            const int block_result = vorbis_analysis_blockout(&dsp, &block);
            if (block_result == 0) {
                break;
            }
            Check(block_result == 1, "Vorbis analysis block should be available");
            Check(vorbis_analysis(&block, nullptr) == 0 &&
                      vorbis_bitrate_addblock(&block) == 0,
                "Vorbis samples should be encoded");

            ogg_packet packet{};
            while (vorbis_bitrate_flushpacket(&dsp, &packet) == 1) {
                Check(ogg_stream_packetin(&stream, &packet) == 0,
                    "Vorbis packet should be added to the Ogg stream");
                while (ogg_stream_pageout(&stream, &page) != 0) {
                    WriteOggPage(file, page);
                    end_of_stream = end_of_stream || ogg_page_eos(&page) != 0;
                }
            }
        }

        while (ogg_stream_flush(&stream, &page) != 0) {
            WriteOggPage(file, page);
            end_of_stream = end_of_stream || ogg_page_eos(&page) != 0;
        }
        Check(end_of_stream, "Vorbis OGG stream should finish cleanly");

        ogg_stream_clear(&stream);
        vorbis_block_clear(&block);
        vorbis_dsp_clear(&dsp);
        vorbis_comment_clear(&comment);
        vorbis_info_clear(&info);
    }

} // namespace Stratium::Audio::TestFixtures