#include "resonance/pipeline.hpp"
#include "resonance/runtime.hpp"

#include <iostream>
#include <sstream>

using namespace resonance;

int main() {
    TranscriptionConfig config;
    config.validate();
    config.threads = 0;
    bool rejected = false;
    try {
        config.validate();
    } catch (const Error& error) {
        rejected = error.code() == ErrorCode::usage;
    }
    if (!rejected) {
        std::cerr << "invalid thread count was not rejected as a usage error\n";
        return 1;
    }
    config.threads = 4;
    config.model_path.clear();
    rejected = false;
    try {
        config.validate();
    } catch (const Error& error) {
        rejected = error.code() == ErrorCode::usage;
    }
    if (!rejected) {
        std::cerr << "empty model path was not rejected as a usage error\n";
        return 1;
    }

    std::ostringstream stream;
    const Logger log(stream, LogLevel::warning);
    log.write(LogLevel::info, "filtered");
    log.write(LogLevel::warning, "visible");
    if (stream.str() != "resonance [warning] visible\n") {
        std::cerr << "unexpected log output: " << stream.str();
        return 1;
    }

    static_assert(model_sample_rate == 16'000);
}
