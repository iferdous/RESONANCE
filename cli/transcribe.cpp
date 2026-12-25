#include "transcribe.hpp"
#include "resonance/runtime.hpp"
#include "resonance/wav.hpp"
#include "resonance/whisper_backend.hpp"

#include <charconv>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <optional>
#include <string_view>

#if defined(__APPLE__) || defined(__linux__)
#include <sys/resource.h>
#endif

namespace {
using namespace resonance;

std::optional<std::uint64_t> peak_rss_bytes() {
#if defined(__APPLE__) || defined(__linux__)
    struct rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) == 0 && usage.ru_maxrss > 0) {
        const auto peak = static_cast<std::uint64_t>(usage.ru_maxrss);
#if defined(__APPLE__)
        return peak;
#else
        return peak * 1'024;
#endif
    }
#endif
    return std::nullopt;
}

double seconds(Clock::duration duration) {
    return std::chrono::duration<double>(duration).count();
}

void json_string(std::ostream& output, std::string_view text) {
    constexpr std::string_view hex = "0123456789abcdef";
    output << '"';
    for (char character : text) {
        const auto byte = static_cast<unsigned char>(character);
        if (character == '"' || character == '\\') {
            output << '\\' << character;
        } else if (byte < 0x20) {
            output << "\\u00" << hex[byte >> 4] << hex[byte & 0xF];
        } else {
            output << character;
        }
    }
    output << '"';
}

TranscriptionConfig parse_options(std::span<char*> options) {
    TranscriptionConfig config;
    while (!options.empty()) {
        if (options.size() < 2) {
            throw Error(ErrorCode::usage, "a transcription option is missing its value");
        }
        const std::string_view key(options[0]);
        const std::string_view value(options[1]);
        if (key == "--model") {
            if (value == "tiny" || value == "tiny.en") {
                config.model_path = "models/ggml-tiny.en.bin";
            } else if (value == "base" || value == "base.en") {
                config.model_path = "models/ggml-base.en.bin";
            } else {
                config.model_path = value;
            }
        } else if (key == "--threads") {
            const auto end = value.data() + value.size();
            const auto result = std::from_chars(value.data(), end, config.threads);
            if (result.ec != std::errc{} || result.ptr != end) {
                throw Error(ErrorCode::usage, "threads must be an integer");
            }
        } else if (key == "--output") {
            if (value != "text" && value != "json") {
                throw Error(ErrorCode::usage, "output must be text or json");
            }
            config.output = value == "json" ? OutputFormat::json : OutputFormat::text;
        } else {
            throw Error(ErrorCode::usage, "unknown transcription option. Run resonance --help.");
        }
        options = options.subspan(2);
    }
    config.validate();
    return config;
}

} // namespace

int transcribe(std::span<char*> args) {
    using namespace resonance;
    if (args.empty() || std::string_view(args.front()).starts_with("--")) {
        throw Error(ErrorCode::usage, "transcribe requires a WAV input path");
    }
    const auto config = parse_options(args.subspan(1));
    const auto audio = read_wav(args.front());
    if (audio.format.channels != 1 || audio.format.sample_rate != model_sample_rate) {
        throw Error(ErrorCode::audio, "baseline requires mono 16 kHz PCM WAV");
    }

    const auto load_started = Clock::now();
    WhisperBackend backend(config);
    const auto inference_started = Clock::now();
    const auto segments = backend.transcribe(audio.interleaved);
    const auto inference_seconds = seconds(Clock::now() - inference_started);
    if (config.output == OutputFormat::text) {
        for (const auto& segment : segments) {
            std::cout << '[' << segment.start.count() << "–" << segment.end.count() << " ms] "
                      << segment.text << '\n';
        }
        return 0;
    }

    const auto audio_seconds = static_cast<double>(audio.interleaved.size()) / model_sample_rate;
    std::cout << std::setprecision(10) << "{\"backend\":\"whisper.cpp-cpu\",\"backend_version\":";
    json_string(std::cout, backend.version());
    std::cout << ",\"model_filename\":";
    json_string(std::cout, config.model_path.filename().string());
    std::cout << ",\"model_type\":";
    json_string(std::cout, backend.model_type());
    std::cout << ",\"weight_format\":" << backend.weight_format()
              << ",\"threads\":" << config.threads
              << ",\"audio_seconds\":" << audio_seconds
              << ",\"model_load_seconds\":" << seconds(inference_started - load_started)
              << ",\"inference_seconds\":" << inference_seconds
              << ",\"real_time_factor\":" << inference_seconds / audio_seconds
              << ",\"peak_rss_bytes\":";
    if (const auto peak = peak_rss_bytes()) {
        std::cout << *peak;
    } else {
        std::cout << "null";
    }
    std::cout << ",\"segments\":[";
    bool first = true;
    for (const auto& segment : segments) {
        if (!first) {
            std::cout << ',';
        }
        first = false;
        std::cout << "{\"start_ms\":" << segment.start.count()
                  << ",\"end_ms\":" << segment.end.count() << ",\"text\":";
        json_string(std::cout, segment.text);
        std::cout << '}';
    }
    std::cout << "]}\n";
    return 0;
}
