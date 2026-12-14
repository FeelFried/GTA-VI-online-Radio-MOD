#include "wheel_feed.hpp"

#include <algorithm>
#include <cstring>

namespace fm {
namespace {

constexpr unsigned kRate = 48000;
constexpr size_t kRing = kRate * 2;           // frames held at most (2 s)
constexpr size_t kMaxQueued = kRate / 2;      // more than half a second queued: the oldest goes (latency)

} // namespace

void WheelFeed::put(int16_t l, int16_t r)
{
    if (ring_.empty()) ring_.assign(kRing * 2, 0);
    if (count_ == kRing) { read_ = (read_ + 1) % kRing; --count_; }
    const size_t w = (read_ + count_) % kRing;
    ring_[w * 2] = l;
    ring_[w * 2 + 1] = r;
    ++count_;
}

void WheelFeed::push(const int16_t* in, size_t frames, unsigned rate)
{
    if (!frames || !rate) return;
    std::lock_guard<std::mutex> lk(mu_);
    if (rate != in_rate_) {
        in_rate_ = rate;
        pos_ = 0.0;
        last_[0] = in[0];
        last_[1] = in[1];
    }
    if (rate == kRate) {
        for (size_t f = 0; f < frames; ++f) put(in[f * 2], in[f * 2 + 1]);
    } else {
        // Linear resampling: output frame at input position pos_, between frame (i-1) and i, where
        // frame -1 is the last one of the previous call.
        const double step = (double)rate / kRate;
        while (pos_ < (double)frames) {
            const size_t i = (size_t)pos_;
            const float t = (float)(pos_ - (double)i);
            const int16_t* a = i == 0 ? last_ : in + (i - 1) * 2;
            const int16_t* b = in + i * 2;
            put((int16_t)(a[0] + (b[0] - a[0]) * t), (int16_t)(a[1] + (b[1] - a[1]) * t));
            pos_ += step;
        }
        pos_ -= (double)frames;
        last_[0] = in[(frames - 1) * 2];
        last_[1] = in[(frames - 1) * 2 + 1];
    }
    while (count_ > kMaxQueued) { read_ = (read_ + 1) % kRing; --count_; }
}

void WheelFeed::flush()
{
    std::lock_guard<std::mutex> lk(mu_);
    read_ = 0;
    count_ = 0;
}

void WheelFeed::read(int16_t* out, size_t samples)
{
    std::lock_guard<std::mutex> lk(mu_);
    const size_t frames = samples / 2;
    const size_t n = std::min(frames, count_);
    for (size_t f = 0; f < n; ++f) {
        out[f * 2] = ring_[read_ * 2];
        out[f * 2 + 1] = ring_[read_ * 2 + 1];
        read_ = (read_ + 1) % kRing;
    }
    count_ -= n;
    std::memset(out + n * 2, 0, (samples - n * 2) * sizeof(int16_t));
}

} // namespace fm
