#include "resonance/audio_sources.hpp"
#include "resonance/runtime.hpp"

#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>
#include <CoreAudio/HostTime.h>

#include <cmath>

namespace resonance {
namespace {

double input_sample_rate() {
    AudioObjectPropertyAddress property{
        kAudioHardwarePropertyDefaultInputDevice, kAudioObjectPropertyScopeGlobal,
        kAudioObjectPropertyElementMain};
    AudioDeviceID device = kAudioObjectUnknown;
    UInt32 size = sizeof(device);
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &property, 0, nullptr, &size, &device)
            != noErr || device == kAudioObjectUnknown) {
        throw Error(ErrorCode::audio, "no default macOS input device");
    }
    property.mSelector = kAudioDevicePropertyNominalSampleRate;
    Float64 rate = 0;
    size = sizeof(rate);
    if (AudioObjectGetPropertyData(device, &property, 0, nullptr, &size, &rate) != noErr ||
        !std::isfinite(rate) || rate < 8'000 || rate > 192'000) {
        throw Error(ErrorCode::audio, "unsupported macOS input device sample rate");
    }
    return rate;
}

} // namespace

struct MicrophoneSource::Capture {
    const double rate = input_sample_rate();
    const AudioFormat format{static_cast<std::uint32_t>(std::lround(rate)), 1};
    const std::size_t frames = format.sample_rate / 50;
    AudioQueueRef queue{};
    AudioSink* sink{};
    AudioFrame position{};
    Clock::time_point origin{};
    std::atomic_bool running{false};
    std::atomic_bool failed{false};

    Clock::duration audio_duration(AudioFrame count) const noexcept {
        return std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<double>(static_cast<double>(count) / rate));
    }

    Clock::time_point capture_origin(const AudioTimeStamp* timestamp, std::size_t count) const noexcept {
        const auto now = Clock::now();
        if (timestamp && (timestamp->mFlags & kAudioTimeStampHostTimeValid)) {
            const auto host_now = AudioGetCurrentHostTime();
            if (timestamp->mHostTime <= host_now) {
                const auto age = AudioConvertHostTimeToNanos(host_now - timestamp->mHostTime);
                const auto host_age = std::chrono::nanoseconds(age);
                if (host_age >= std::chrono::nanoseconds::zero() && host_age <= now.time_since_epoch()) {
                    return now - std::chrono::duration_cast<Clock::duration>(host_age);
                }
            }
        }
        return now - audio_duration(count);
    }

    static void receive(void* data, AudioQueueRef queue, AudioQueueBufferRef buffer,
                        const AudioTimeStamp* timestamp, UInt32,
                        const AudioStreamPacketDescription*) noexcept {
        auto& capture = *static_cast<Capture*>(data);
        if (!capture.running.load(std::memory_order_acquire)) {
            return;
        }
        const auto count = buffer->mAudioDataByteSize / sizeof(float);
        if (count != 0) {
            if (capture.position == 0) {
                capture.origin = capture.capture_origin(timestamp, count);
            }
            capture.sink->push({{static_cast<const float*>(buffer->mAudioData), count},
                                capture.position,
                                capture.origin + capture.audio_duration(capture.position)});
            capture.position += count;
        }
        if (capture.running.load(std::memory_order_acquire) &&
            AudioQueueEnqueueBuffer(queue, buffer, 0, nullptr) != noErr &&
            capture.running.load(std::memory_order_acquire)) {
            capture.failed.store(true, std::memory_order_release);
        }
    }
};

MicrophoneSource::MicrophoneSource() : capture_(std::make_unique<Capture>()) {}

MicrophoneSource::~MicrophoneSource() {
    stop();
}

AudioFormat MicrophoneSource::format() const { return capture_->format; }
std::size_t MicrophoneSource::block_frames() const noexcept { return capture_->frames; }
bool MicrophoneSource::failed() const noexcept { return capture_->failed.load(std::memory_order_acquire); }

void MicrophoneSource::start(AudioSink& sink) {
    auto& capture = *capture_;
    if (capture.queue) {
        throw Error(ErrorCode::usage, "microphone is already started");
    }
    AudioStreamBasicDescription pcm{};
    pcm.mSampleRate = capture.rate;
    pcm.mFormatID = kAudioFormatLinearPCM;
    pcm.mFormatFlags = kAudioFormatFlagsNativeFloatPacked;
    pcm.mBytesPerPacket = sizeof(float);
    pcm.mFramesPerPacket = 1;
    pcm.mBytesPerFrame = sizeof(float);
    pcm.mChannelsPerFrame = 1;
    pcm.mBitsPerChannel = 8 * sizeof(float);
    const auto status = AudioQueueNewInput(&pcm, Capture::receive, &capture, nullptr, nullptr, 0,
                                           &capture.queue);
    if (status != noErr) {
        stop();
        throw Error(ErrorCode::audio, "could not open the macOS microphone");
    }
    const auto bytes = static_cast<UInt32>(capture.frames * sizeof(float));
    for (int i = 0; i < 4; ++i) {
        AudioQueueBufferRef buffer{};
        if (AudioQueueAllocateBuffer(capture.queue, bytes, &buffer) != noErr ||
            AudioQueueEnqueueBuffer(capture.queue, buffer, 0, nullptr) != noErr) {
            stop();
            throw Error(ErrorCode::audio, "could not prepare microphone buffers");
        }
    }
    capture.position = 0;
    capture.sink = &sink;
    capture.failed.store(false, std::memory_order_relaxed);
    capture.running.store(true, std::memory_order_release);
    if (AudioQueueStart(capture.queue, nullptr) != noErr) {
        stop();
        throw Error(ErrorCode::audio, "could not start the microphone. Check macOS microphone permission.");
    }
}

void MicrophoneSource::stop() noexcept {
    auto& capture = *capture_;
    if (capture.queue) {
        capture.running.store(false, std::memory_order_release);
        AudioQueueStop(capture.queue, true);
        AudioQueueDispose(capture.queue, true);
        capture.queue = nullptr;
        capture.sink = nullptr;
    }
}

} // namespace resonance
