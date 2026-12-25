#include "resonance/runtime.hpp"

#include <mutex>
#include <ostream>

namespace resonance {

void TranscriptionConfig::validate() const {
    if (model_path.empty()) {
        throw Error(ErrorCode::usage, "model path must be nonempty");
    }
    if (threads == 0 || threads > 64) {
        throw Error(ErrorCode::usage, "threads must be between 1 and 64");
    }
}

void Logger::write(LogLevel level, std::string_view message) const {
    if (level < minimum_) {
        return;
    }
    const auto label = [level] {
        switch (level) {
            case LogLevel::debug: return "debug";
            case LogLevel::info: return "info";
            case LogLevel::warning: return "warning";
            case LogLevel::error: return "error";
        }
        return "unknown";
    }();
    static std::mutex output_mutex;
    const std::lock_guard lock(output_mutex);
    stream_ << "resonance [" << label << "] " << message << '\n';
}

} // namespace resonance
