#include "resonance/runtime.hpp"

#include <iostream>
#include <string_view>

#include "capture.hpp"
#include "inspect.hpp"
#include "vad.hpp"
#ifdef RESONANCE_HAS_WHISPER
#include "stream.hpp"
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
        std::cout << "       resonance capture [SECONDS] [--json]\n";
#endif
        std::cout << "       resonance capture --replay RECORDING.wav [--json]\n"
                     "       resonance inspect RECORDING.wav --spectrogram [--bands 80|128]\n"
                     "       resonance vad RECORDING.wav";
#ifdef RESONANCE_HAS_WHISPER
        std::cout << " [--silero MODEL]\n"
                     "       resonance transcribe RECORDING.wav [--model NAME_OR_PATH]\n"
                     "                            [--threads N] [--output text|json] [--features backend|custom]\n"
                     "       resonance replay RECORDING.wav [--model FILE] [--silero MODEL] [--threads N]\n"
                     "                        [--interval-ms MS] [--window-ms MS] [--decoder consensus|endpoint] [--json]\n";
#ifdef __APPLE__
        std::cout << "       resonance live [--seconds N] [--model FILE] [--silero MODEL] [--threads N]\n"
                     "                      [--interval-ms MS] [--window-ms MS] [--decoder consensus|endpoint] [--json]\n";
#endif
#else
        std::cout << '\n';
#endif
        return 0;
    }
    const std::string_view command(argv[1]);
    try {
        const std::span<char*> args(argv + 2, static_cast<std::size_t>(argc - 2));
        if (command == "capture") {
            return capture(args);
        }
        if (command == "inspect") {
            return inspect(args);
        }
        if (command == "vad") {
            return inspect_vad(args);
        }
#ifdef RESONANCE_HAS_WHISPER
        if (command == "transcribe") {
            return transcribe(args);
        }
        if (command == "replay" || command == "live") {
            return stream(args, command == "replay");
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
