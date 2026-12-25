#pragma once

#include "resonance/pipeline.hpp"

#include <filesystem>

namespace resonance {

struct WavAudio {
    AudioFormat format;
    std::vector<float> interleaved;
};

[[nodiscard]] WavAudio read_wav(const std::filesystem::path& path);

} // namespace resonance
