#include "resonance/dsp.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace {

using namespace resonance;
constexpr double pi = std::numbers::pi_v<double>;
constexpr double tone_hz = 1'000;
constexpr double amplitude = 0.36;
constexpr double offset = 0.02;

std::vector<float> convert(AudioFormat format, std::span<const float> samples, std::size_t chunk) {
    PcmPreprocessor preprocessor(format);
    std::vector<float> result;
    const auto channels = format.channels;
    const auto frames = samples.size() / channels;
    for (std::size_t position = 0; position < frames;) {
        const auto count = std::min(chunk, frames - position);
        preprocessor.append({samples.subspan(position * channels, count * channels), position, {}},
                            result);
        position += count;
    }
    preprocessor.finish(result);
    return result;
}

double sine(double sample, double rate, double frequency) {
    return std::sin(2 * pi * frequency * sample / rate);
}

// Direct, double-precision convolution at the exact fractional phase.
// The engine instead uses a quantized phase table and retains only streaming history.
double reference_sample(std::span<const float> stereo, std::uint32_t rate, std::size_t index) {
    constexpr int radius = 16;
    const double position = static_cast<double>(index) * rate / model_sample_rate;
    const double cutoff = 0.92 * std::min(1.0, static_cast<double>(model_sample_rate) / rate);
    const auto center = static_cast<std::ptrdiff_t>(std::floor(position));
    const auto input_frames = static_cast<std::ptrdiff_t>(stereo.size() / 2);

    double value = 0;
    double weight_sum = 0;
    for (auto frame = center - radius + 1; frame <= center + radius; ++frame) {
        const double distance = static_cast<double>(frame) - position;
        const double angle = pi * distance * cutoff;
        const double weight = cutoff * (angle == 0 ? 1.0 : std::sin(angle) / angle) *
                              (0.5 + 0.5 * std::cos(pi * distance / radius));
        weight_sum += weight;
        if (frame >= 0 && frame < input_frames) {
            const auto i = static_cast<std::size_t>(frame) * 2;
            value += weight * (static_cast<double>(stereo[i]) + stereo[i + 1]) / 2;
        }
    }
    return std::clamp(value / weight_sum, -1.0, 1.0);
}

void check_tone(std::uint32_t rate) {
    const auto frames = static_cast<std::size_t>(rate / 10 + 3);
    const AudioFormat format{rate, 2};
    std::vector<float> stereo;
    stereo.reserve(frames * 2);
    for (std::size_t i = 0; i < frames; ++i) {
        stereo.push_back(static_cast<float>(2 * amplitude * sine(static_cast<double>(i), rate, tone_hz)));
        stereo.push_back(static_cast<float>(2 * offset));
    }

    const auto output = convert(format, stereo, 137);
    const auto expected_count = (frames * model_sample_rate + rate - 1) / rate;
    if (output.size() != expected_count || output != convert(format, stereo, frames) ||
        output != convert(format, stereo, 1)) {
        throw std::runtime_error("resampling changed with block size or returned the wrong length");
    }

    double reference_error = 0;
    double tone_error = 0;
    for (std::size_t i = 0; i < output.size(); ++i) {
        reference_error = std::max(reference_error,
                                   std::abs(output[i] - reference_sample(stereo, rate, i)));
        // The analytical tone excludes the edges affected by zero padding.
        if (i >= 40 && i + 40 < output.size()) {
            const auto expected = amplitude * sine(static_cast<double>(i), model_sample_rate, tone_hz) + offset;
            tone_error = std::max(tone_error, std::abs(output[i] - expected));
        }
    }
    std::cout << "{\"rate_hz\":" << rate << ",\"max_reference_error\":" << reference_error
              << ",\"max_passband_error\":" << tone_error << "}\n";
    if (reference_error > 0.001 || tone_error > 0.002) {
        throw std::runtime_error("resampled tone differs from its numerical or analytical reference");
    }
}

void check_stopband() {
    std::vector<float> input(4'800);
    for (std::size_t i = 0; i < input.size(); ++i) {
        input[i] = static_cast<float>(sine(static_cast<double>(i), 48'000, 12'000));
    }
    const auto output = convert({48'000, 1}, input, 79);
    const auto interior = std::span(output).subspan(40, output.size() - 80);
    double power = 0;
    for (const auto sample : interior) {
        power += static_cast<double>(sample) * sample;
    }
    const auto rms = std::sqrt(power / static_cast<double>(interior.size()));
    std::cout << "{\"stopband_rms\":" << rms << "}\n";
    if (rms > 0.02) {
        throw std::runtime_error("12 kHz input aliased into the 16 kHz result");
    }
}

void check_normalization_and_reset() {
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    const std::array input{2.0F, -1.0F, nan, 0.5F, -2.0F, -0.5F};
    if (convert({16'000, 2}, input, 2) != std::vector<float>{0.0F, 0.25F, -0.75F}) {
        throw std::runtime_error("model-rate downmix did not clip or sanitize correctly");
    }

    const std::array<float, 11> silence{};
    PcmPreprocessor resampler({44'100, 1});
    std::vector<float> output;
    resampler.append({silence, 0, {}}, output);
    resampler.reset();
    resampler.finish(output);
    if (!output.empty()) {
        throw std::runtime_error("reset retained pending audio");
    }
    resampler.append({silence, 0, {}}, output);
    resampler.finish(output);
    resampler.finish(output);
    if (output != std::vector<float>(4, 0.0F)) {
        throw std::runtime_error("finish did not flush exactly one short tail");
    }
}

} // namespace

int main() {
    try {
        std::cout << std::setprecision(9);
        for (const std::uint32_t rate : {8'000U, 44'100U, 48'000U}) {
            check_tone(rate);
        }
        check_stopband();
        check_normalization_and_reset();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
