#include "resonance/wav.hpp"
#include "resonance/runtime.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <span>
#include <string_view>

namespace resonance {
namespace {

using Byte = unsigned char;

std::uint16_t little16(std::span<const Byte> bytes) {
    return static_cast<std::uint16_t>(bytes[0] | (bytes[1] << 8));
}

std::uint32_t little32(std::span<const Byte> bytes) {
    return little16(bytes) | (static_cast<std::uint32_t>(little16(bytes.subspan(2))) << 16);
}

void read_exact(std::istream& input, std::span<Byte> buffer) {
    if (!input.read(reinterpret_cast<char*>(buffer.data()),
                    static_cast<std::streamsize>(buffer.size()))) {
        throw Error(ErrorCode::audio, "truncated WAV file");
    }
}

std::string_view tag(std::span<const Byte> bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), 4};
}

struct WavHeader {
    AudioFormat format;
    std::uint64_t data_offset;
    std::uint32_t data_size;
};

WavHeader read_header(std::istream& input) {
    input.seekg(0, std::ios::end);
    const auto file_size = input.tellg();
    input.seekg(0);
    std::array<Byte, 12> riff{};
    read_exact(input, riff);
    const auto riff_bytes = std::uint64_t{little32(std::span(riff).subspan(4))} + 8;
    if (tag(riff) != "RIFF" || tag(std::span(riff).subspan(8)) != "WAVE" ||
        riff_bytes < riff.size() || std::streamoff(riff_bytes) > file_size) {
        throw Error(ErrorCode::audio, "invalid RIFF/WAVE header");
    }

    WavHeader header{};
    bool has_format = false;
    std::uint64_t offset = riff.size();
    while (offset + 8 <= riff_bytes) {
        input.seekg(static_cast<std::streamoff>(offset));
        std::array<Byte, 8> chunk{};
        read_exact(input, chunk);
        const auto length = little32(std::span(chunk).subspan(4));
        const auto payload = offset + chunk.size();
        offset = payload + length + (length % 2);
        if (offset > riff_bytes) {
            throw Error(ErrorCode::audio, "WAV chunk exceeds RIFF length");
        }
        if (tag(chunk) == "fmt ") {
            if (length < 16 || has_format) {
                throw Error(ErrorCode::audio, "invalid WAV format chunk");
            }
            std::array<Byte, 16> format{};
            read_exact(input, format);
            header.format.channels = little16(std::span(format).subspan(2));
            header.format.sample_rate = little32(std::span(format).subspan(4));
            const auto block_align = little16(std::span(format).subspan(12));
            if (little16(format) != 1 || little16(std::span(format).subspan(14)) != 16 ||
                header.format.channels == 0 || header.format.channels > 2 ||
                header.format.sample_rate < 8'000 || header.format.sample_rate > 192'000 ||
                block_align != header.format.channels * 2 ||
                little32(std::span(format).subspan(8)) != header.format.sample_rate * block_align) {
                throw Error(ErrorCode::audio, "WAV must contain mono or stereo 16-bit PCM at 8–192 kHz");
            }
            has_format = true;
        } else if (tag(chunk) == "data") {
            if (header.data_offset != 0) {
                throw Error(ErrorCode::audio, "WAV contains multiple data chunks");
            }
            header.data_offset = payload;
            header.data_size = length;
        }
    }
    constexpr auto max_pcm_bytes = 128U * 1024U * 1024U;
    if (offset != riff_bytes || !has_format || header.data_size == 0 ||
        header.data_size % (header.format.channels * 2) != 0 || header.data_size > max_pcm_bytes) {
        throw Error(ErrorCode::audio, "WAV has missing, empty, incomplete, or oversized PCM data");
    }
    return header;
}

} // namespace

WavAudio read_wav(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw Error(ErrorCode::audio, "could not open WAV file");
    }

    const auto header = read_header(input);
    WavAudio audio{header.format, std::vector<float>(header.data_size / 2)};
    input.seekg(static_cast<std::streamoff>(header.data_offset));
    std::array<Byte, 8'192> bytes{};
    for (std::size_t start = 0; start < audio.interleaved.size();) {
        const auto count = std::min(bytes.size() / 2, audio.interleaved.size() - start);
        read_exact(input, std::span(bytes).first(count * 2));
        for (std::size_t i = 0; i < count; ++i) {
            auto sample = static_cast<int>(little16(std::span(bytes).subspan(i * 2)));
            if (sample >= 32'768) {
                sample -= 65'536;
            }
            audio.interleaved[start + i] = static_cast<float>(sample) / 32'768.0F;
        }
        start += count;
    }
    return audio;
}

} // namespace resonance
