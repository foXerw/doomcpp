#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace audio {
// PCM has already been resampled to the device rate. A voice consumes
// exactly one source sample per output frame, with no fractional cursor.
class PcmVoice {
    const std::vector<std::int16_t>* samples_ = nullptr;
    std::size_t cursor_ = 0;
    int volume_ = 0;

public:
    bool active() const { return samples_ != nullptr; }

    void start(const std::vector<std::int16_t>& samples, int volume) {
        samples_ = samples.empty() ? nullptr : &samples;
        cursor_ = 0;
        volume_ = std::clamp(volume, 0, 127);
    }

    void mix(std::int16_t* out, std::size_t frames) {
        if (!active()) return;
        const auto count = std::min(frames, samples_->size() - cursor_);
        for (std::size_t i = 0; i < count; ++i) {
            const int sample = (*samples_)[cursor_ + i];
            out[i] = static_cast<std::int16_t>(
                std::clamp(out[i] + sample * volume_ / 127, -32768, 32767));
        }
        cursor_ += count;
        if (cursor_ == samples_->size()) samples_ = nullptr;
    }
};
} // namespace audio
