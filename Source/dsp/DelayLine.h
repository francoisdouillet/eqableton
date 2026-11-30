#pragma once

#include <vector>
#include <algorithm>

namespace eq
{
// Fixed-capacity stereo delay (allocated in prepare, never on the audio thread).
// Used in linear-phase mode to keep the dry signal (bypass) and the sidechain aligned
// with the delayed, filtered signal.
class DelayLine
{
public:
    void prepare (int maxDelay, int maxBlock)
    {
        size = maxDelay + maxBlock + 1;
        for (auto& b : buf) b.assign ((size_t) size, 0.0f);
        pos = 0;
    }

    void clear() { for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f); }

    // Delays n samples of each channel in place by `delay` samples (delay 0 = untouched).
    void process (float* const* ch, int numCh, int n, int delay)
    {
        if (delay <= 0 || size == 0) return;
        delay = std::min (delay, size - n - 1);
        for (int i = 0; i < n; ++i)
        {
            const int w = (pos + i) % size, r = (pos + i - delay + size) % size;
            for (int c = 0; c < std::min (numCh, 2); ++c)
            {
                buf[(size_t) c][(size_t) w] = ch[c][i];
                ch[c][i] = buf[(size_t) c][(size_t) r];
            }
        }
        pos = (pos + n) % size;
    }

private:
    std::vector<float> buf[2];
    int size = 0, pos = 0;
};
} // namespace eq
