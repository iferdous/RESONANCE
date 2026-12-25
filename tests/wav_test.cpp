#include "resonance/runtime.hpp"
#include "resonance/wav.hpp"

#include <iostream>
#include <string_view>

int main(int argc, char** argv) {
    if (argc != 3) {
        return 2;
    }
    const bool valid = std::string_view(argv[1]) == "valid";
    try {
        const auto audio = resonance::read_wav(argv[2]);
        if (valid && audio.format.sample_rate == 16'000 && audio.format.channels == 1 &&
            audio.interleaved == std::vector<float>{-1.0F, -0.5F, 0.0F, 0.5F}) {
            return 0;
        }
    } catch (const resonance::Error& error) {
        if (!valid && error.code() == resonance::ErrorCode::audio) {
            return 0;
        }
        std::cerr << error.what() << '\n';
    }
    return 1;
}
