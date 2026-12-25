#include "resonance/dsp.hpp"
#include "resonance/runtime.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace resonance {
namespace {

constexpr double pi = std::numbers::pi_v<double>;

double slaney_hz(double mel) {
    constexpr double transition = 15;
    constexpr double ratio = 6.4;
    return mel < transition ? mel * (200.0 / 3)
                            : 1'000 * std::exp(std::log(ratio) * (mel - transition) / 27);
}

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

WhisperFeatures::WhisperFeatures(std::size_t bands) {
    if (bands != 80 && bands != 128) {
        throw Error(ErrorCode::usage, "Whisper features require 80 or 128 Mel bands");
    }

    for (std::size_t i = 0; i < fft_size; ++i) {
        const auto angle = 2 * pi * static_cast<double>(i) / fft_size;
        hann_[i] = static_cast<float>((1 - std::cos(angle)) / 2);
        roots_[i] = {static_cast<float>(std::cos(angle)), static_cast<float>(-std::sin(angle))};
    }
    const double mel_max = 15 + 27 * (std::log(8.0) / std::log(6.4));
    for (std::size_t band = 0; band < bands; ++band) {
        auto edge = [bands, mel_max](std::size_t i) {
            return slaney_hz(mel_max * static_cast<double>(i) / static_cast<double>(bands + 1));
        };
        const auto lo = edge(band);
        const auto center = edge(band + 1);
        const auto hi = edge(band + 2);
        Filter filter{fft_size / 2 + 1, {}};
        for (std::size_t bin = 0; bin <= fft_size / 2; ++bin) {
            const auto frequency = static_cast<double>(bin * model_sample_rate) / fft_size;
            const auto weight = std::min((frequency - lo) / (center - lo),
                                         (hi - frequency) / (hi - center));
            if (weight > 0) {
                filter.start = std::min(filter.start, bin);
                filter.weights.push_back(static_cast<float>(2 * weight / (hi - lo)));
            }
        }
        filters_.push_back(std::move(filter));
    }
}

void WhisperFeatures::fft(const float* input, std::size_t stride,
                          std::span<std::complex<float>> output) const {
    if (output.size() == 1) {
        output[0] = *input;
        return;
    }
    const std::size_t radix = output.size() % 2 == 0 ? 2 : 5;
    const std::size_t count = output.size() / radix;
    for (std::size_t i = 0; i < radix; ++i) {
        fft(input + i * stride, stride * radix, output.subspan(i * count, count));
    }
    std::array<std::complex<float>, fft_size> combined;
    const auto step = fft_size / output.size();
    for (std::size_t bin = 0; bin < output.size(); ++bin) {
        std::complex<float> value{};
        for (std::size_t i = 0; i < radix; ++i) {
            value += output[i * count + bin % count] * roots_[(i * bin * step) % fft_size];
        }
        combined[bin] = value;
    }
    std::copy_n(combined.begin(), output.size(), output.begin());
}

LogMel WhisperFeatures::extract(std::span<const float> mono) {
    if (mono.empty() || mono.size() > model_sample_rate * max_seconds) {
        throw Error(ErrorCode::audio, "feature extraction accepts up to 60 seconds of mono audio");
    }
    const auto count = mono.size() / hop_samples + 3'000;
    LogMel result{filters_.size(), count, std::vector<float>(filters_.size() * count, -10.0F)};
    std::array<float, fft_size> window;
    std::array<std::complex<float>, fft_size> spectrum;
    std::array<float, fft_size / 2 + 1> power;
    float maximum = -10.0F;
    for (std::size_t frame = 0; frame <= (mono.size() + fft_size / 2) / hop_samples; ++frame) {
        for (std::size_t i = 0; i < fft_size; ++i) {
            const auto position = static_cast<std::int64_t>(frame * hop_samples + i) -
                                  static_cast<std::int64_t>(fft_size / 2);
            const auto index = static_cast<std::size_t>(std::abs(position));
            window[i] = index < mono.size() ? mono[index] * hann_[i] : 0.0F;
        }
        fft(window.data(), 1, spectrum);
        for (std::size_t i = 0; i < power.size(); ++i) {
            power[i] = std::norm(spectrum[i]);
        }
        for (std::size_t band = 0; band < filters_.size(); ++band) {
            const auto& filter = filters_[band];
            float energy = 0;
            for (std::size_t bin = 0; bin < filter.weights.size(); ++bin) {
                energy += filter.weights[bin] * power[filter.start + bin];
            }
            const auto log = std::log10(std::max(1e-10F, energy));
            result.values[band * count + frame] = log;
            maximum = std::max(maximum, log);
        }
    }
    for (auto& value : result.values) {
        value = (std::max(value, maximum - 8) + 4) / 4;
    }
    return result;
}

} // namespace resonance
