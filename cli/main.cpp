#include "resonance/runtime.hpp"

#include <iostream>
#include <string_view>


int main(int argc, char** argv) {
    const resonance::Logger log(std::cerr, resonance::LogLevel::info);
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "Resonance " RESONANCE_VERSION "\n";
        return 0;
    }
    if (argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--help")) {
        std::cout << "Usage: resonance [--help | --version]\n";
        return 0;
    }
    try {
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
