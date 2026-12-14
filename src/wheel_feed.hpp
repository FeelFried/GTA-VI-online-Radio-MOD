#pragma once
// The sound of one of our places on the radio wheel: its radio engine pushes what it decodes, at the
// stream's own rate; the game's audio update pulls it at 48 kHz for that station's endless track (see
// wheel_stations.cpp). Nobody listening: the oldest sound is dropped, so it always plays "live".

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

namespace fm {

class WheelFeed {
public:
    // Any rate, interleaved stereo 16-bit (radio engine's worker thread).
    void push(const int16_t* stereo, size_t frames, unsigned rate);
    // Drop what is queued (a new station: its sound starts at once).
    void flush();
    // `samples` interleaved stereo samples at 48 kHz (frames * 2); silence where nothing is queued.
    void read(int16_t* out, size_t samples);

private:
    void put(int16_t l, int16_t r);
    std::mutex mu_;
    std::vector<int16_t> ring_;
    size_t read_ = 0, count_ = 0;   // frames
    unsigned in_rate_ = 0;
    double pos_ = 0.0;              // position between the last two input frames
    int16_t last_[2] = {0, 0};      // the input frame before the current call's first
};

} // namespace fm
