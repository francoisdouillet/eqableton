#include "PhaseFIR.h"
#include <juce_dsp/juce_dsp.h>
#include <array>

namespace eq
{
namespace
{
using C = std::complex<double>;
using Mat = std::array<C, 4>;   // [00, 01, 10, 11] = [ll, rl, lr, rr] in out = M * in

Mat bandMatrix (int mode, C h)
{
    const C one (1.0, 0.0), a = (h + one) * 0.5, b = (h - one) * 0.5;
    switch (mode)
    {
        case LeftOnly:  return { h, 0.0, 0.0, one };
        case RightOnly: return { one, 0.0, 0.0, h };
        case MidOnly:   return { a, b, b, a };
        case SideOnly:  return { a, -b, -b, a };
        default:        return { h, 0.0, 0.0, h };
    }
}

Mat mul (const Mat& m, const Mat& t)   // m * t
{
    return { m[0] * t[0] + m[1] * t[2], m[0] * t[1] + m[1] * t[3],
             m[2] * t[0] + m[3] * t[2], m[2] * t[1] + m[3] * t[3] };
}

// Minimum-phase response with the given magnitude (bins 0..N/2), by the real cepstrum:
// c = IFFT(ln|H|); keep c[0], double c[1..N/2-1], keep c[N/2], zero the rest; H = exp(FFT(c)).
// For the analog prototypes (all minimum-phase) this IS their phase across the useful band,
// and unlike the raw analog phase it stays consistent up to Nyquist.
std::vector<C> minimumPhase (const std::vector<double>& mag, int N, juce::dsp::FFT& fft, float invScale)
{
    std::vector<juce::dsp::Complex<float>> a ((size_t) N), b ((size_t) N);
    for (int k = 0; k <= N / 2; ++k)
    {
        const float lm = (float) std::log (std::max (mag[(size_t) k], 1e-9));
        a[(size_t) k] = { lm, 0.0f };
        if (k > 0 && k < N / 2) a[(size_t) (N - k)] = { lm, 0.0f };
    }
    fft.perform (a.data(), b.data(), true);                       // cepstrum (unscaled)
    for (int n = 0; n < N; ++n)
    {
        const float c = b[(size_t) n].real() * invScale;
        const float w = (n == 0 || n == N / 2) ? 1.0f : (n < N / 2 ? 2.0f : 0.0f);
        a[(size_t) n] = { c * w, 0.0f };
    }
    fft.perform (a.data(), b.data(), false);
    std::vector<C> out ((size_t) N / 2 + 1);
    for (int k = 0; k <= N / 2; ++k)
        out[(size_t) k] = std::exp (C (b[(size_t) k].real(), b[(size_t) k].imag()));
    return out;
}

// Inverse FFT of a conjugate-symmetric spectrum given for bins 0..N/2 -> real kernel.
std::vector<float> toKernel (const std::vector<C>& half, int N, juce::dsp::FFT& fft)
{
    std::vector<juce::dsp::Complex<float>> spec ((size_t) N), out ((size_t) N);
    for (int k = 0; k <= N / 2; ++k)
    {
        spec[(size_t) k] = { (float) half[(size_t) k].real(), (float) half[(size_t) k].imag() };
        if (k > 0 && k < N / 2) spec[(size_t) (N - k)] = std::conj (spec[(size_t) k]);
    }
    fft.perform (spec.data(), out.data(), true);
    std::vector<float> h ((size_t) N);
    for (int i = 0; i < N; ++i) h[(size_t) i] = out[(size_t) i].real();
    return h;
}
} // namespace

FirKernels designFir (const std::vector<FirBand>& bands, double sr, int N, bool linear)
{
    constexpr double pi = 3.14159265358979323846;
    const int half = N / 2;
    std::vector<C> ll ((size_t) half + 1), rl ((size_t) half + 1), lr ((size_t) half + 1), rr ((size_t) half + 1);

    int order = 0;
    while ((1 << order) < N) ++order;
    juce::dsp::FFT fft (order);

    // juce's inverse FFT scaling, measured: inverse of a flat spectrum must be a unit impulse
    float scale;
    {
        std::vector<juce::dsp::Complex<float>> a ((size_t) N, { 1.0f, 0.0f }), b ((size_t) N);
        fft.perform (a.data(), b.data(), true);
        scale = 1.0f / b[0].real();
    }

    // Natural mode: each band's minimum-phase response from its analog magnitude
    std::vector<std::vector<C>> natural;
    if (! linear)
        for (const auto& b : bands)
        {
            std::vector<double> mag ((size_t) half + 1);
            const AnalogCurve curve (b.type, b.freq, b.gainDb, b.q, b.slope);
            for (int k = 0; k <= half; ++k)
                mag[(size_t) k] = curve.magnitude (k * sr / N);
            natural.push_back (minimumPhase (mag, N, fft, scale));
        }

    std::vector<AnalogCurve> curves;
    if (linear)
        for (const auto& b : bands) curves.emplace_back (b.type, b.freq, b.gainDb, b.q, b.slope);

    for (int k = 0; k <= half; ++k)
    {
        const double f = k * sr / N;
        Mat t { 1.0, 0.0, 0.0, 1.0 };
        for (size_t i = 0; i < bands.size(); ++i)
        {
            const auto& b = bands[i];
            const C h = linear ? C (curves[i].magnitude (f), 0.0)
                               : natural[i][(size_t) k];
            t = mul (bandMatrix (b.mode, h), t);
        }
        if (k == half)   // Nyquist bin of a real signal must be real
            for (auto& v : t) v = C (v.real(), 0.0);
        if (linear)      // delay of N/2 samples = multiply by e^{-j pi k} = (-1)^k
            for (auto& v : t) v *= (k % 2 == 0 ? 1.0 : -1.0);
        ll[(size_t) k] = t[0]; rl[(size_t) k] = t[1]; lr[(size_t) k] = t[2]; rr[(size_t) k] = t[3];
    }

    FirKernels k;
    k.latency = linear ? half : 0;
    auto finish = [&] (const std::vector<C>& spec)
    {
        auto h = toKernel (spec, N, fft);
        for (int i = 0; i < N; ++i)
        {
            double w;
            if (linear)   // symmetric window around the centre: smooth, keeps the phase linear
                w = 0.5 - 0.5 * std::cos (2.0 * pi * i / N);
            else          // causal response: leave it untouched, fade only the last quarter
                w = i < N * 3 / 4 ? 1.0 : 0.5 + 0.5 * std::cos (pi * (i - N * 3 / 4) / (N / 4.0));
            h[(size_t) i] = (float) (h[(size_t) i] * scale * w);
        }
        return h;
    };
    k.ll = finish (ll); k.rr = finish (rr);
    k.rl = finish (rl); k.lr = finish (lr);

    float crossMax = 0.0f;
    for (int i = 0; i < N; ++i) crossMax = std::max ({ crossMax, std::abs (k.rl[(size_t) i]), std::abs (k.lr[(size_t) i]) });
    k.cross = crossMax > 1e-7f;
    return k;
}
} // namespace eq
