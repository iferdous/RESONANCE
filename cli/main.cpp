#include "resonance/runtime.hpp"

#include <iostream>
#include <string_view>

#ifdef __APPLE__
#include "capture.hpp"
#endif
#ifdef RESONANCE_HAS_WHISPER
#include "transcribe.hpp"
#endif

int main(int argc, char** argv) {
    const resonance::Logger log(std::cerr, resonance::LogLevel::info);
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "Resonance " RESONANCE_VERSION "\n";
        return 0;
    }
    if (argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--help")) {
        std::cout << "Usage: resonance [--help | --version]\n";
#ifdef __APPLE__
        std::cout << "       resonance capture [SECONDS]\n";
#endif
#ifdef RESONANCE_HAS_WHISPER
        std::cout << "       resonance transcribe RECORDING.wav [--model NAME_OR_PATH]\n"
                     "                            [--threads N] [--output text|json]\n";
#endif
        return 0;
    }
    const std::string_view command(argv[1]);
    try {
#if defined(__APPLE__) || defined(RESONANCE_HAS_WHISPER)
        const std::span<char*> args(argv + 2, static_cast<std::size_t>(argc - 2));
#endif
#ifdef __APPLE__
        if (command == "capture") {
            return capture(args);
        }
#endif
#ifdef RESONANCE_HAS_WHISPER
        if (command == "transcribe") {
            return transcribe(args);
        }
#endif
        throw resonance::Error(resonance::ErrorCode::usage,
                               "unknown command or option. Run resonance --help.");
    } catch (const resonance::Error& error) {
        log.write(resonance::LogLevel::error, error.what());
        return static_cast<int>(error.code());
    } catch (const std::exception& error) {
        log.write(resonance::LogLevel::error, error.what());
        return static_cast<int>(resonance::ErrorCode::internal);
    }
}
