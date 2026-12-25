#include "resonance/dsp.hpp"
#include "resonance/runtime.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace resonance {
namespace {

constexpr double pi = std::numbers::pi_v<double>;

double sinc(double position) {
    return position == 0 ? 1.0 : std::sin(pi * position) / (pi * position);
}

} // namespace

PcmPreprocessor::PcmPreprocessor(AudioFormat input) : format_(input) {
    if (input.sample_rate < 8'000 || input.sample_rate > 192'000 ||
        input.channels == 0 || input.channels > 2) {
        throw Error(ErrorCode::audio, "unsupported PCM preprocessing format");
    }
    if (input.sample_rate == model_sample_rate) {
        return;
    }
    const double cutoff = 0.92 * std::min(1.0, static_cast<double>(model_sample_rate) / input.sample_rate);
    for (std::size_t phase = 0; phase < phases; ++phase) {
        const auto fraction = static_cast<double>(phase) / phases;
        double total = 0;
        for (int tap = 1 - radius; tap <= radius; ++tap) {
            const double distance = tap - fraction;
            const double window = (1 + std::cos(pi * distance / radius)) / 2;
            const double value = cutoff * sinc(cutoff * distance) * window;
            kernel_[phase][static_cast<std::size_t>(tap + radius - 1)] = static_cast<float>(value);
            total += value;
        }
        for (auto& weight : kernel_[phase]) {
            weight /= static_cast<float>(total);
        }
    }
}

void PcmPreprocessor::append(AudioBlock input, std::vector<float>& output) {
    const auto channels = format_.channels;
    if (input.interleaved.size() % channels != 0) {
        throw Error(ErrorCode::audio, "incomplete source PCM frame");
    }
    for (std::size_t i = 0; i < input.interleaved.size(); i += channels) {
        float sample = 0;
        for (std::size_t channel = 0; channel < channels; ++channel) {
            const auto value = input.interleaved[i + channel];
            sample += std::isfinite(value) ? std::clamp(value, -1.0F, 1.0F) : 0.0F;
        }
        sample /= static_cast<float>(channels);
        if (format_.sample_rate == model_sample_rate) {
            output.push_back(sample);
        } else {
            history_.push_back(sample);
            ++received_;
            emit(output, false);
        }
    }
}

void PcmPreprocessor::finish(std::vector<float>& output) {
    if (format_.sample_rate != model_sample_rate) {
        emit(output, true);
    }
    reset();
}

void PcmPreprocessor::reset() noexcept {
    history_.clear();
    received_ = 0;
    discarded_ = 0;
    next_tick_ = 0;
}

void PcmPreprocessor::emit(std::vector<float>& output, bool finishing) {
    for (;;) {
        const auto center = next_tick_ / model_sample_rate;
        if (center >= received_ || (!finishing && center + radius >= received_)) {
            return;
        }
        const auto phase = (next_tick_ % model_sample_rate) * phases / model_sample_rate;
        float sample = 0;
        for (int tap = 1 - radius; tap <= radius; ++tap) {
            const auto index = static_cast<std::int64_t>(center) + tap;
            if (index >= 0 && static_cast<std::uint64_t>(index) < received_) {
                const auto slot = static_cast<std::size_t>(index) - discarded_;
                sample += history_[slot] * kernel_[phase][static_cast<std::size_t>(tap + radius - 1)];
            }
        }
        output.push_back(std::clamp(sample, -1.0F, 1.0F));
        next_tick_ += format_.sample_rate;
        const auto next_center = next_tick_ / model_sample_rate;
        while (!history_.empty() && discarded_ + radius < next_center) {
            history_.pop_front();
            ++discarded_;
        }
    }
}

} // namespace resonance
