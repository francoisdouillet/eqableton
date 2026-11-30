#pragma once

#include <juce_core/juce_core.h>
#include <cstring>
#include <vector>

namespace eq
{
// Single-producer / single-consumer lock-free sample queue: the audio thread
// pushes mono samples, the GUI thread pulls them for the spectrum analyzer.
// Never blocks and never allocates after construction; when full, new samples are dropped.
struct AnalyzerFifo
{
    static constexpr int capacity = 1 << 15;
    juce::AbstractFifo fifo { capacity };
    std::vector<float> buf = std::vector<float> (capacity, 0.0f);

    void push (const float* d, int n)
    {
        int s1, z1, s2, z2;
        fifo.prepareToWrite (n, s1, z1, s2, z2);
        if (z1 > 0) std::memcpy (buf.data() + s1, d, sizeof (float) * (size_t) z1);
        if (z2 > 0) std::memcpy (buf.data() + s2, d + z1, sizeof (float) * (size_t) z2);
        fifo.finishedWrite (z1 + z2);
    }

    int pull (float* d, int maxN)
    {
        int s1, z1, s2, z2;
        fifo.prepareToRead (maxN, s1, z1, s2, z2);
        if (z1 > 0) std::memcpy (d, buf.data() + s1, sizeof (float) * (size_t) z1);
        if (z2 > 0) std::memcpy (d + z1, buf.data() + s2, sizeof (float) * (size_t) z2);
        fifo.finishedRead (z1 + z2);
        return z1 + z2;
    }
};
} // namespace eq
