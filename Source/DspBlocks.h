// =============================================================================
//  DspBlocks.h
//
//  Small, allocation-free DSP pieces used by sound engine 2:
//    * ToneFilter      zero-delay state variable filter (accurate to Nyquist)
//    * Oversampler4x   polyphase IIR half-band up/down sampling
//    * driveShape / foldShape / ringWave   shared by slices and FX on Dry
//    * OnsetTracker    finds drum hits in the input for hit-aware slicing
//
//  Everything here is audio-thread code: no locks, no allocation.
// =============================================================================
#pragma once

#include <JuceHeader.h>
#include <cmath>
#include <cstdint>
#include "OutputStage.h"

namespace loopsab {

// Raised-cosine 0..1. rise(x) + rise(1 - x) == 1, so a fade out and a fade in
// that run over the same samples always add up to a constant level.
inline float riseCurve (float x) noexcept
{
    x = juce::jlimit (0.0f, 1.0f, x);
    return 0.5f - 0.5f * std::cos (x * juce::MathConstants<float>::pi);
}

// -----------------------------------------------------------------------------
//  ToneFilter
// -----------------------------------------------------------------------------
class ToneFilter
{
public:
    void reset() noexcept { l = {}; r = {}; }

    // Cheap when nothing changed, so it can be called from the sample loop.
    void set (int newMode, float newTone, float newRes, double sampleRate) noexcept
    {
        if (newMode == mode && newTone == tone && newRes == res && sampleRate == sr)
            return;

        mode = newMode; tone = newTone; res = newRes; sr = sampleRate;

        air = 0.0f;
        active = true;
        double cutoff = 1000.0;

        if (mode == kFilterTilt)
        {
            if (tone < 0.499f)
                cutoff = 350.0 * std::pow (60.0, (double) tone * 2.0);      // 350 Hz .. 21 kHz
            else if (tone > 0.501f)
                air = (tone - 0.5f) * 6.0f;
            else
                active = false;
        }
        else
        {
            cutoff = 20.0 * std::pow (1000.0, (double) tone);               // 20 Hz .. 20 kHz
        }

        cutoff = juce::jlimit (20.0, sr * 0.46, cutoff);
        const float g = (float) std::tan (juce::MathConstants<double>::pi * cutoff / sr);
        const float t = juce::jlimit (0.0f, 1.0f, 1.0f - res);
        k  = juce::jmax (0.03f, 1.41421356f * t);                           // 0 = Butterworth
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;

        airCoeff = 1.0f - (float) std::exp (-juce::MathConstants<double>::twoPi
                                            * juce::jmin (8450.0, sr * 0.45) / sr);
    }

    inline void process (float& L, float& R) noexcept
    {
        if (! active) return;
        L = tick (l, L);
        R = tick (r, R);
    }

private:
    struct State { float ic1 = 0.0f, ic2 = 0.0f, air = 0.0f; };

    // Keeps a wide-open resonance from running away. Linear below 1.
    static inline float tame (float x) noexcept
    {
        const float a = std::abs (x);
        if (a <= 1.0f) return x;
        const float y = 1.0f + 3.0f * (a - 1.0f) / (3.0f + (a - 1.0f));
        return x < 0.0f ? -y : y;
    }

    inline float tick (State& s, float x) noexcept
    {
        if (air > 0.0f)
        {
            s.air += airCoeff * (x - s.air);
            return x + (x - s.air) * air;
        }

        const float v3 = x - s.ic2;
        const float v1 = a1 * s.ic1 + a2 * v3;
        const float v2 = s.ic2 + a2 * s.ic1 + a3 * v3;
        s.ic1 = tame (2.0f * v1 - s.ic1);
        s.ic2 = 2.0f * v2 - s.ic2;

        switch (mode)
        {
            case kFilterHP: return x - k * v1 - v2;
            case kFilterBP: return v1 * std::sqrt (k);
            default:        return v2;
        }
    }

    State  l, r;
    int    mode = -1;
    float  tone = -1.0f, res = -1.0f;
    double sr   = 0.0;
    bool   active = false;
    float  air = 0.0f, airCoeff = 0.0f, k = 1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
};

// -----------------------------------------------------------------------------
//  4x oversampling for the waveshapers. Two polyphase all-pass half-band
//  stages each way: about 99 dB rejection, flat to 20 kHz at 44.1 kHz.
// -----------------------------------------------------------------------------
template <int N>
struct HalfBand
{
    float x[N] = {}, y[N] = {};

    static inline const float* coeffs() noexcept
    {
        static constexpr float c8[8] = { 0.0406334609f, 0.1505051290f, 0.3007570560f, 0.4607745050f,
                                         0.6095243149f, 0.7385038411f, 0.8492238104f, 0.9497427837f };
        static constexpr float c4[4] = { 0.0606901310f, 0.2280113759f, 0.4743376600f, 0.7955654776f };
        if constexpr (N == 8) return c8; else return c4;
    }

    // Runs `a` through the even all-pass chain and `b` through the odd one.
    inline void run (float& a, float& b) noexcept
    {
        const float* c = coeffs();
        for (int i = 0; i < N; i += 2)
        {
            const float ya = c[i]     * (a - y[i])     + x[i];
            const float yb = c[i + 1] * (b - y[i + 1]) + x[i + 1];
            x[i] = a;      y[i] = ya;      a = ya;
            x[i + 1] = b;  y[i + 1] = yb;  b = yb;
        }
    }

    inline void  up   (float in, float& o0, float& o1) noexcept { o0 = in; o1 = in; run (o0, o1); }
    inline float down (float i0, float i1) noexcept             { run (i1, i0); return 0.5f * (i0 + i1); }
};

class Oversampler4x
{
public:
    void reset() noexcept { *this = Oversampler4x(); }

    template <typename Fn>
    inline float process (float x, Fn&& shape) noexcept
    {
        float a, b, c, d;
        up1.up (x, a, b);
        up2.up (a, c, d);
        const float p = down2.down (shape (c), shape (d));
        up2.up (b, c, d);
        const float q = down2.down (shape (c), shape (d));
        return down1.down (p, q);
    }

private:
    HalfBand<8> up1, down1;
    HalfBand<4> up2, down2;
};

// -----------------------------------------------------------------------------
//  Waveshapers. `amount` blends inside the shaper, so the dry and wet parts
//  always share the same phase.
// -----------------------------------------------------------------------------
struct DriveShape
{
    float d = 0.0f, g = 1.0f, bias = 0.0f, biasOut = 0.0f;
    int   type = 0;

    void set (float amount, int newType) noexcept
    {
        if (amount == d && newType == type) return;
        d = amount; type = newType;
        g = 1.0f + d * 5.0f;
        bias = 0.2f * d;
        biasOut = std::tanh (bias * g);
    }

    inline float operator() (float x) const noexcept
    {
        float s;
        switch (type)
        {
            default:
            case kDriveTape:  s = std::tanh (x * g); break;
            case kDriveTube:  s = std::tanh ((x + bias) * g) - biasOut; break;
            case kDriveDiode: s = juce::jlimit (-1.0f, 1.0f, x * g); break;
            case kDriveFuzz:  s = x > 0.0f ? std::tanh (x * g * 3.0f)
                                           : juce::jmax (-1.0f, x * g); break;
        }
        return x + d * (s - x);
    }
};

struct FoldShape
{
    float amount = 0.0f, drive = 1.0f;
    int   type = 0;

    void set (float a, int t) noexcept { amount = a; type = t; drive = 1.0f + a * 6.0f; }

    inline float operator() (float x) const noexcept
    {
        const float u = x * drive;
        float s;
        switch (type)
        {
            default:
            case kFoldSine:       s = std::sin (u * juce::MathConstants<float>::halfPi); break;
            case kFoldTriangle:   // passes through zero, so silence stays silent
            {
                const float p = (u + 1.0f) * 0.25f;
                s = 4.0f * std::abs (p - std::floor (p + 0.5f)) - 1.0f;
                break;
            }
            case kFoldAsymmetric: s = std::sin (u * (u < 0.0f ? 0.7f : 1.0f)
                                                * juce::MathConstants<float>::halfPi); break;
        }
        return x + amount * (s - x);
    }
};

// Band-limited ring-mod carrier. phase and inc are 0..1 per cycle.
inline float ringWave (int wave, double phase, double inc) noexcept
{
    auto blep = [inc] (double t) -> double
    {
        if (inc <= 0.0) return 0.0;
        if (t < inc)       { t /= inc;             return t + t - t * t - 1.0; }
        if (t > 1.0 - inc) { t = (t - 1.0) / inc;  return t * t + t + t + 1.0; }
        return 0.0;
    };

    switch (wave)
    {
        default:
        case kRingSine:     return (float) std::sin (phase * juce::MathConstants<double>::twoPi);
        case kRingTriangle: return (float) (4.0 * std::abs (phase - 0.5) - 1.0);
        case kRingSaw:      return (float) (2.0 * phase - 1.0 - blep (phase));
        case kRingSquare:
        {
            double half = phase + 0.5;
            if (half >= 1.0) half -= 1.0;
            return (float) ((phase < 0.5 ? 1.0 : -1.0) + blep (phase) - blep (half));
        }
    }
}

// -----------------------------------------------------------------------------
//  OnsetTracker: remembers where the last hits landed. Two detectors (full
//  band and high band) so a hat over a sustained bass still registers.
//  Positions are counted in samples written to the capture buffer.
// -----------------------------------------------------------------------------
class OnsetTracker
{
public:
    void prepare (double sampleRate) noexcept
    {
        *this = OnsetTracker();
        sr = sampleRate;
        auto coeff = [sampleRate] (double ms) { return (float) (1.0 - std::exp (-1000.0 / (sampleRate * ms))); };
        fastUp = coeff (0.4);  fastDown = coeff (25.0);
        slowUp = coeff (40.0); slowDown = coeff (120.0);
        refractory = (int64_t) (sampleRate * 0.045);
        preRoll    = (int64_t) (sampleRate * 0.0025);
        hpCoeff    = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 4000.0 / sampleRate));
    }

    // Call once for every sample that is written to the capture buffer.
    inline void push (float l, float r) noexcept
    {
        const float m = 0.5f * (l + r);
        lp += hpCoeff * (m - lp);

        const bool hit = full.push (juce::jmax (std::abs (l), std::abs (r)), *this)
                       | high.push (std::abs (m - lp), *this);

        if (hit && now - lastHit >= refractory)
        {
            lastHit = now;
            ring[(size_t) (count % kRing)] = juce::jmax ((int64_t) 0, now - preRoll);
            ++count;
        }
        ++now;
    }

    // Age in samples of the hit nearest to `wanted` samples ago, ignoring hits
    // younger than `minAge` or older than `maxAge`. Returns -1 if there is none.
    int64_t nearestAge (double wanted, double minAge, double maxAge) const noexcept
    {
        int64_t best = -1;
        double  bestDist = 1.0e18;
        const int64_t n = juce::jmin (count, (int64_t) kRing);
        for (int64_t i = 1; i <= n; ++i)
        {
            const int64_t age = now - 1 - ring[(size_t) ((count - i) % kRing)];
            if ((double) age < minAge) continue;
            if ((double) age > maxAge) break;
            const double dist = std::abs ((double) age - wanted);
            if (dist < bestDist) { bestDist = dist; best = age; }
        }
        return best;
    }

    int64_t getCount() const noexcept { return count; }

private:
    struct Band
    {
        float fast = 0.0f, slow = 0.0f;
        inline bool push (float x, const OnsetTracker& t) noexcept
        {
            fast += (x > fast ? t.fastUp : t.fastDown) * (x - fast);
            const bool hit = fast > slow * 1.9f + 0.004f;
            slow += (fast > slow ? t.slowUp : t.slowDown) * (fast - slow);
            if (hit) slow = fast;
            return hit;
        }
    };

    static constexpr int kRing = 256;
    int64_t ring[kRing] = {};
    int64_t count = 0, now = 0, lastHit = -1000000, refractory = 2000, preRoll = 100;
    double  sr = 44100.0;
    float   fastUp = 0.1f, fastDown = 0.001f, slowUp = 0.001f, slowDown = 0.0005f, hpCoeff = 0.4f, lp = 0.0f;
    Band    full, high;
};

} // namespace loopsab
