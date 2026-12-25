#pragma once

#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <stdexcept>
#include <string_view>

namespace resonance {

enum class ErrorCode : int {
    usage = 2,
    audio = 3,
    model = 4,
    inference = 5,
    cancelled = 6,
    internal = 70,
};

class Error final : public std::runtime_error {
public:
    Error(ErrorCode code, const char* message) : std::runtime_error(message), code_(code) {}
    [[nodiscard]] ErrorCode code() const noexcept { return code_; }

private:
    ErrorCode code_;
};

enum class LogLevel { debug, info, warning, error };
enum class OutputFormat { text, json };

struct TranscriptionConfig {
    std::filesystem::path model_path{"models/ggml-tiny.en.bin"};
    std::uint32_t threads{4};
    OutputFormat output{OutputFormat::text};
    bool custom_features{false};
    void validate() const;
};

class Logger {
public:
    Logger(std::ostream& stream, LogLevel minimum) : stream_(stream), minimum_(minimum) {}
    void write(LogLevel level, std::string_view message) const;

private:
    std::ostream& stream_;
    LogLevel minimum_;
};

} // namespace resonance
