#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace nk
{
constexpr float kPi = 3.14159265358979f;
inline float db (float d) { return std::pow (10.0f, d * 0.05f); }
inline float toDb (float g) { return 20.0f * std::log10 (std::max (g, 1.0e-7f)); }
inline float clamp01 (float x) { return juce::jlimit (0.0f, 1.0f, x); }

/** RBJ biquad, transposed direct form II, usable per sample. */
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }
    inline float operator() (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }

    void norm (double B0, double B1, double B2, double A0, double A1, double A2)
    { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }

    static double w (double f, double sr) { return 2.0 * juce::MathConstants<double>::pi * juce::jlimit (5.0, sr * 0.49, f) / sr; }

    void lowpass (double sr, double f, double q = 0.7071)
    { auto o = w (f, sr), c = std::cos (o), a = std::sin (o) / (2 * q); norm ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + a, -2 * c, 1 - a); }
    void highpass (double sr, double f, double q = 0.7071)
    { auto o = w (f, sr), c = std::cos (o), a = std::sin (o) / (2 * q); norm ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + a, -2 * c, 1 - a); }
    void bandpass (double sr, double f, double q)
    { auto o = w (f, sr), c = std::cos (o), a = std::sin (o) / (2 * q); norm (a, 0, -a, 1 + a, -2 * c, 1 - a); }
    void peak (double sr, double f, double q, double gdb)
    { auto o = w (f, sr), c = std::cos (o), a = std::sin (o) / (2 * q), A = std::pow (10.0, gdb / 40); norm (1 + a * A, -2 * c, 1 - a * A, 1 + a / A, -2 * c, 1 - a / A); }
    void lowshelf (double sr, double f, double gdb)
    {
        auto o = w (f, sr), c = std::cos (o), A = std::pow (10.0, gdb / 40), s = std::sin (o) * 0.7071 * 2 * std::sqrt (A);
        norm (A * ((A + 1) - (A - 1) * c + s), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - s),
              (A + 1) + (A - 1) * c + s, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - s);
    }
    void highshelf (double sr, double f, double gdb)
    {
        auto o = w (f, sr), c = std::cos (o), A = std::pow (10.0, gdb / 40), s = std::sin (o) * 0.7071 * 2 * std::sqrt (A);
        norm (A * ((A + 1) + (A - 1) * c + s), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s),
              (A + 1) - (A - 1) * c + s, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s);
    }
    double magnitudeDb (double f, double sr) const
    {
        std::complex<double> z = std::polar (1.0, -w (f, sr));
        return 20 * std::log10 (std::abs ((b0 + b1 * z + b2 * z * z) / (1.0 + a1 * z + a2 * z * z)) + 1e-12);
    }
};

struct OnePole
{
    float a = 1, z = 0;
    void setHz (double sr, double f) { a = (float) (1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * std::min (f, sr * 0.49) / sr)); }
    void setMs (double sr, double ms) { a = (float) (1.0 - std::exp (-1.0 / (0.001 * ms * sr))); }
    inline float lp (float x) { return z += a * (x - z); }
    inline float hp (float x) { return x - lp (x); }
    void reset (float v = 0) { z = v; }
};

/** Power-of-two circular delay with cubic interpolation. */
struct DelayLine
{
    std::vector<float> buf;
    int mask = 0, wp = 0;

    void prepare (int maxSamples)
    {
        int n = juce::nextPowerOfTwo (maxSamples + 8);
        buf.assign ((size_t) n, 0.0f); mask = n - 1; wp = 0;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    inline void push (float x) { wp = (wp + 1) & mask; buf[(size_t) wp] = x; }
    inline float at (int d) const { return buf[(size_t) ((wp - d) & mask)]; }
    /** d in samples, 0 = the most recently pushed sample; accurate for d >= 1. */
    inline float read (float d) const
    {
        d = juce::jlimit (1.0f, (float) (mask - 4), d);
        const int i = (int) d; const float f = d - (float) i;
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
};

struct Smooth
{
    float v = 0, a = 0.001f; bool first = true;
    void prepare (double sr, double ms = 25) { a = (float) (1.0 - std::exp (-1.0 / (0.001 * ms * sr))); first = true; }
    void snapIfFirst (float t) { if (first) { v = t; first = false; } }
    inline float next (float t) { return v += a * (t - v); }
};

struct Lfo
{
    float ph = 0, inc = 0;
    void set (double sr, float hz) { inc = (float) (hz / sr); }
    inline float sine() { ph += inc; if (ph >= 1) ph -= 1; const float t = ph * 2 - 1; const float y = 4 * t * (1 - std::abs (t)); return y * (0.775f + 0.225f * std::abs (y)); }
};
} // namespace nk
