#pragma once
#include "Common.h"

namespace nk
{
//==============================================================================
/** Gate keyed from the dry guitar, applied after the amp so hiss is cut without eating the attack. */
struct Gate
{
    void prepare (double r) { sr = r; env = 0; g = 0; open = false; hp.highpass (sr, 70); hp.reset(); hold = 0; }
    void set (float threshDb, float releaseMs)
    {
        on = db (threshDb); off = db (threshDb - 5);
        rel = (float) std::exp (-1.0 / (0.001 * releaseMs * sr)); att = (float) std::exp (-1.0 / (0.0007 * sr));
        dec = (float) std::exp (-1.0 / (0.012 * sr));
    }
    inline float next (float key)
    {
        env = std::max (std::abs (hp (key)), env * dec);
        if (env > on) { open = true; hold = (int) (sr * 0.02); }
        else if (env < off) { if (hold > 0) --hold; else open = false; }
        const float t = open ? 1.0f : 0.0f, c = open ? att : rel;
        return g = t + c * (g - t);
    }
    double sr = 48000; Biquad hp; float env = 0, g = 0, on = 0, off = 0, rel = 0, att = 0, dec = 0; bool open = false; int hold = 0;
};

//==============================================================================
struct ToneStack
{
    void prepare (double r) { sr = r; for (auto& b : f) b.reset(); last.fill (99); }
    void set (float bass, float mid, float treb, float pres, float reso) // all in dB
    {
        const std::array<float, 5> n { bass, mid, treb, pres, reso };
        for (size_t i = 0; i < 5; ++i)
        {
            if (std::abs (n[i] - last[i]) < 0.01f) continue;
            last[i] = std::abs (last[i]) > 90 ? n[i] : last[i] + 0.35f * (n[i] - last[i]);
            switch (i)
            {
                case 0: f[0].lowshelf (sr, 140, last[0]); break;
                case 1: f[1].peak (sr, 620, 0.65, last[1]); break;
                case 2: f[2].highshelf (sr, 2300, last[2]); break;
                case 3: f[3].peak (sr, 4300, 0.8, last[3]); break;
                case 4: f[4].peak (sr, 88, 1.3, last[4]); break;
            }
        }
    }
    inline float operator() (float x) { return f[4] (f[3] (f[2] (f[1] (f[0] (x))))); }
    double sr = 48000; std::array<Biquad, 5> f; std::array<float, 5> last;
};

//==============================================================================
/** Opto-style leveler: fast attack, two-stage release that slows down the longer it has been working. */
struct Leveler
{
    void prepare (double r) { sr = r; for (auto& e : emph) { e.highshelf (sr, 1800, 0); e.reset(); } fast = slow = mem = 0; lastHf = -1; gr = 0; outLevel = -60; mk.prepare (sr); }
    void process (float* L, float* R, int n, bool limit, float gainDb, float reduction, float hf, float mix)
    {
        if (std::abs (hf - lastHf) > 0.001f) { lastHf = hf; for (auto& e : emph) e.highshelf (sr, 1800, hf * 14); }
        const float thresh = 4.0f - reduction * 46.0f, ratio = limit ? 14.0f : 3.2f, slope = 1 - 1 / ratio, knee = limit ? 4.0f : 12.0f;
        const float aF = c (limit ? 2 : 9), rF = c (60), rS = c (900), aM = c (400), rM = c (1800);
        float peak = 0, grMax = 0;
        for (int i = 0; i < n; ++i)
        {
            const float sl = emph[0] (L[i]), srr = R ? emph[1] (R[i]) : sl;
            const float lv = toDb (std::max (std::abs (sl), std::abs (srr)));
            const float over = lv - thresh;
            float want = over <= -knee / 2 ? 0.0f : over < knee / 2 ? slope * (over + knee / 2) * (over + knee / 2) / (2 * knee) : slope * over;
            if (reduction <= 0.001f) want = 0;
            mem += (want > mem ? aM : rM) * (want - mem);
            fast += (want > fast ? aF : rF) * (want - fast);
            slow += (want > slow ? aF * 0.6f : rS) * (want - slow);
            const float w = clamp01 (mem / 8.0f) * 0.75f;
            const float red = std::max (0.0f, fast * (1 - w) + slow * w);
            const float g = db (-red) * mk.next (db (gainDb));
            L[i] += mix * (L[i] * g - L[i]);
            if (R) R[i] += mix * (R[i] * g - R[i]);
            grMax = std::max (grMax, red); peak = std::max (peak, std::abs (L[i]));
        }
        gr = grMax; outLevel = toDb (peak);
    }
    float c (double ms) const { return (float) (1 - std::exp (-1 / (0.001 * ms * sr))); }
    double sr = 48000; Biquad emph[2]; float fast = 0, slow = 0, mem = 0, lastHf = -1; Smooth mk;
    std::atomic<float> gr { 0 }, outLevel { -60 };
};

//==============================================================================
struct GraphicEq
{
    static constexpr int kMax = 31;
    static double freq (bool fine, int i) { return fine ? 1000.0 * std::pow (2.0, (i - 17) / 3.0) : 31.25 * std::pow (2.0, i); }
    static double q (bool fine) { return fine ? 4.3 : 1.41; }
    void prepare (double r) { sr = r; last.fill (99); for (auto& c : f) for (auto& b : c) b.reset(); }
    template <typename Get> void process (float* L, float* R, int n, bool fine, Get&& gain)
    {
        const int N = fine ? 31 : 10;
        if (fine != wasFine) { wasFine = fine; last.fill (99); for (auto& c : f) for (auto& b : c) b.reset(); }
        for (int k = 0; k < N; ++k)
        {
            const auto s = (size_t) k; const float g = gain (k);
            if (std::abs (g - last[s]) > 0.01f)
            {
                last[s] = last[s] > 90 ? g : last[s] + 0.4f * (g - last[s]);
                Biquad b; b.peak (sr, freq (fine, k), q (fine), last[s]);
                for (auto& c : f) { b.z1 = c[s].z1; b.z2 = c[s].z2; c[s] = b; }
            }
            if (std::abs (last[s]) < 0.02f || freq (fine, k) > sr * 0.45) continue;
            for (int i = 0; i < n; ++i) L[i] = f[0][s] (L[i]);
            if (R) for (int i = 0; i < n; ++i) R[i] = f[1][s] (R[i]);
        }
    }
    double sr = 48000; bool wasFine = false; std::array<float, kMax> last; std::array<std::array<Biquad, kMax>, 2> f;
};

//==============================================================================
struct Allpass
{
    DelayLine d; int len = 1; float g = 0.6f;
    void prepare (int maxLen) { d.prepare (maxLen); len = maxLen; }
    inline float operator() (float x) { const float z = d.at (len - 1), v = x - g * z; d.push (v); return z + g * v; }
    inline float mod (float x, float length) { const float z = d.read (length - 1), v = x - g * z; d.push (v); return z + g * v; }
};

struct StudioDelay
{
    enum Mode { digital, tape, analog, mod, reverse, dual };
    struct P { int mode = 0; float ms = 400, fb = .35f, diff = 0, mix = .25f, lc = 120, hc = 6500, modDepth = .2f, rate = .6f, duck = 0; bool ping = false, on = false; };

    void prepare (double r)
    {
        sr = r;
        for (int c = 0; c < 2; ++c)
        {
            line[c].prepare ((int) (4.2 * sr));
            const int l[] = { 113, 337, 727 };
            for (int k = 0; k < 3; ++k) { ap[c][k].prepare ((int) (l[k] * sr / 48000 * (c ? 1.07 : 1))); }
            headA[c] = headB[c] = (float) (0.4 * sr); xf[c] = 1; glide[c] = headA[c]; lp[c].reset(); hp[c].reset(); lp2[c].reset(); fbz[c] = 0;
        }
        inS.prepare (sr); mixS.prepare (sr); env = 0; duckG = 1; lfo.ph = 0; wow.ph = 0.3f; grain = 0;
    }
    void process (float* L, float* R, int n, const P& p)
    {
        const bool isTape = p.mode == tape, isAna = p.mode == analog;
        for (int c = 0; c < 2; ++c)
        {
            lp[c].lowpass (sr, isAna ? std::min (p.hc, 3400.0f) : isTape ? std::min (p.hc, 5200.0f) : p.hc);
            hp[c].highpass (sr, p.lc);
            for (auto& a : ap[c]) a.g = p.diff * 0.68f;
        }
        lfo.set (sr, p.rate); wow.set (sr, 0.43f);
        const float dm = (float) (juce::jlimit (1.0, 4000.0, (double) p.ms) * 0.001 * sr);
        const float target[2] = { dm, p.mode == dual ? dm * 0.75f : dm };
        const float modAmt = (float) (sr * 0.001) * p.modDepth * (p.mode == mod ? 5.0f : isTape ? 1.4f : 0.5f);
        const float gl = (float) (1 - std::exp (-1 / (0.18 * sr))), xi = (float) (1 / (0.03 * sr));
        const float eA = (float) (1 - std::exp (-1 / (0.004 * sr))), eR = (float) (1 - std::exp (-1 / (0.25 * sr)));
        const float fb = std::min (p.fb, 1.05f);
        for (int i = 0; i < n; ++i)
        {
            const float ing = inS.next (p.on ? 1.0f : 0.0f), mix = mixS.next (p.mix);
            const float dry = 0.5f * (L[i] + R[i]);
            const float a = std::abs (dry); env += (a > env ? eA : eR) * (a - env);
            const float dg = 1 - p.duck * clamp01 (env * 7.0f);
            const float m = lfo.sine(), w = wow.sine();
            float wet[2];
            grain += 1 / std::max (64.0f, dm); if (grain >= 1) grain -= 1;
            for (int c = 0; c < 2; ++c)
            {
                const float off = modAmt * (1 + (c ? -m : m) + (isTape ? 0.6f * w : 0.0f));
                if (p.mode == reverse)
                {
                    const float g2 = grain >= 0.5f ? grain - 0.5f : grain + 0.5f;
                    auto win = [] (float x) { const float s = std::sin (kPi * x); return s * s; };
                    wet[c] = win (grain) * line[c].read (2 * grain * dm + 2) + win (g2) * line[c].read (2 * g2 * dm + 2);
                }
                else if (isTape || p.mode == mod)
                {
                    glide[c] += gl * (target[c] - glide[c]); headA[c] = glide[c];
                    wet[c] = line[c].read (glide[c] + off);
                }
                else
                {
                    if (xf[c] >= 1 && std::abs (target[c] - headA[c]) > 1) { headB[c] = headA[c]; headA[c] = target[c]; xf[c] = 0; }
                    glide[c] = headA[c];
                    if (xf[c] < 1) { xf[c] = std::min (1.0f, xf[c] + xi); wet[c] = xf[c] * line[c].read (headA[c] + off) + (1 - xf[c]) * line[c].read (headB[c] + off); }
                    else wet[c] = line[c].read (headA[c] + off);
                }
            }
            for (int c = 0; c < 2; ++c)
            {
                float f = p.ping ? wet[1 - c] : wet[c];
                f = hp[c] (lp[c] (f)) * fb;
                if (isTape) f = std::tanh (1.25f * f) / 1.2f; else if (isAna) f = std::tanh (f + 0.06f) - 0.0599f; else f = f / (1 + std::max (0.0f, std::abs (f) - 1.0f));
                float in = (p.ping ? (c == 0 ? dry * 1.3f : 0.0f) : (c ? R[i] : L[i])) * ing;
                float y = in + f;
                if (p.diff > 0.001f) for (auto& k : ap[c]) y = k (y);
                line[c].push (y);
            }
            L[i] += wet[0] * mix * dg; R[i] += wet[1] * mix * dg;
        }
    }
    double sr = 48000; DelayLine line[2]; Allpass ap[2][3]; Biquad lp[2], hp[2], lp2[2]; Smooth inS, mixS; Lfo lfo, wow;
    float headA[2] {}, headB[2] {}, xf[2] {}, glide[2] {}, fbz[2] {}, env = 0, duckG = 1, grain = 0;
};

//==============================================================================
/** Pedals in front of the amp: tight boost, green-style overdrive, phaser. Drives run oversampled. */
struct FrontPedals
{
    struct P { bool tight = false, od = false, ph = false; float freq = 180, boost = 6, drive = .4f, tone = .5f, level = 0, rate = .5f, depth = .7f, res = .3f; };
    void prepare (double r)
    {
        sr = r;
        for (size_t i = 0; i < 3; ++i)
        {
            os[i] = std::make_unique<juce::dsp::Oversampling<float>> (1, i, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
            os[i]->initProcessing (kChunk); os[i]->reset();
        }
        th.reset(); pre.reset(); lpt.reset(); dcb.setHz (sr, 12); dcb.reset(); std::fill (std::begin (apz), std::end (apz), 0.0f); fbz = 0; mT.prepare (sr, 12); mO.prepare (sr, 12); mP.prepare (sr, 12); bst.prepare (sr);
    }
    void process (float* x, int n, const P& p, int osIndex)
    {
        th.highpass (sr, p.freq, 0.75);
        for (int i = 0; i < n; ++i) { const float m = mT.next (p.tight ? 1.0f : 0.0f), y = th (x[i]) * bst.next (db (p.boost)); x[i] += m * (y - x[i]); }
        if (p.od || mO.v > 1.0e-3f)
        {
            float dry[kChunk]; std::copy_n (x, n, dry);
            pre.highpass (sr, 720, 0.5); const float g = db (6 + p.drive * 38), lv = db (p.level) * 0.62f;
            for (int i = 0; i < n; ++i) x[i] = x[i] * 0.75f + pre (dry[i]) * g;
            auto& o = *os[(size_t) juce::jlimit (0, 2, osIndex)];
            juce::dsp::AudioBlock<float> b (&x, 1, (size_t) n);
            auto up = o.processSamplesUp (juce::dsp::AudioBlock<const float> (b));
            float* u = up.getChannelPointer (0);
            for (size_t i = 0; i < up.getNumSamples(); ++i) { const float s = u[i]; u[i] = s > 0 ? std::tanh (s) : std::tanh (s * 0.88f) * 1.06f; }
            o.processSamplesDown (b);
            lpt.lowpass (sr, 900 * std::pow (8.0, p.tone), 0.6);
            for (int i = 0; i < n; ++i) { const float m = mO.next (p.od ? 1.0f : 0.0f); x[i] = dry[i] + m * (dcb.hp (lpt (x[i])) * lv - dry[i]); }
        }
        if (p.ph || mP.v > 1.0e-3f)
        {
            lfo.set (sr, p.rate);
            for (int i = 0; i < n; ++i)
            {
                const float m = mP.next (p.ph ? 1.0f : 0.0f);
                const float fc = 260.0f * std::pow (14.0f, p.depth * (0.5f + 0.5f * lfo.sine())), t = std::tan (kPi * fc / (float) sr), a = (t - 1) / (t + 1);
                float y = x[i] + fbz * p.res * 0.8f;
                for (auto& z : apz) { const float o2 = a * y + z; z = y - a * o2; y = o2; }
                fbz = std::tanh (y);
                x[i] += m * 0.5f * (y - x[i]);
            }
        }
        else lfo.sine();
    }
    static constexpr int kChunk = 256;
    double sr = 48000; Biquad th, pre, lpt; OnePole dcb; Smooth mT, mO, mP, bst; Lfo lfo; float apz[6] {}, fbz = 0;
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 3> os;
};

struct StereoChorus
{
    void prepare (double r) { sr = r; for (auto& d : line) { d.prepare ((int) (sr * 0.05)); } m.prepare (sr, 20); }
    void process (float* L, float* R, int n, bool on, float rate, float depth, float mix)
    {
        if (! on && m.v < 1.0e-4f && ! m.first) { for (int i = 0; i < n; ++i) { line[0].push (L[i]); line[1].push (R[i]); } return; }
        for (int k = 0; k < 4; ++k) l[k].set (sr, rate * (1 + 0.07f * (float) k));
        for (int i = 0; i < n; ++i)
        {
            const float g = m.next (on ? mix : 0.0f), ms = (float) sr * 0.001f;
            line[0].push (L[i]); line[1].push (R[i]);
            const float a = l[0].sine(), b = l[1].sine(), c = l[2].sine(), d = l[3].sine();
            const float wl = 0.7f * (line[0].read (ms * (9 + 4 * depth * a)) - line[1].read (ms * (14 + 5 * depth * b)));
            const float wr = 0.7f * (line[1].read (ms * (10 + 4 * depth * c)) - line[0].read (ms * (15 + 5 * depth * d)));
            L[i] = L[i] * (1 - 0.35f * g) + wl * g; R[i] = R[i] * (1 - 0.35f * g) + wr * g;
        }
    }
    double sr = 48000; DelayLine line[2]; Lfo l[4] { { 0, 0 }, { .25f, 0 }, { .5f, 0 }, { .8f, 0 } }; Smooth m;
};

//==============================================================================
/** YIN pitch detector fed from the audio thread, evaluated on the UI timer. */
struct Tuner
{
    void prepare (double r) { sr = r; step = std::max (1, (int) std::round (sr / 12000)); lp.lowpass (sr, 1500); lp.reset(); cnt = 0; }
    void push (const float* x, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float y = lp (x[i]);
            if (++cnt >= step) { cnt = 0; const int w = wp.load (std::memory_order_relaxed); ring[(size_t) (w & 8191)] = y; wp.store (w + 1, std::memory_order_release); }
        }
    }
    float detect() // Hz, 0 = nothing playing
    {
        constexpr int W = 1200, M = 620;
        const int w = wp.load (std::memory_order_acquire); std::array<float, W + M> b; double e = 0;
        for (int i = 0; i < W + M; ++i) { b[(size_t) i] = ring[(size_t) ((w - (W + M) + i) & 8191)]; e += b[(size_t) i] * b[(size_t) i]; }
        if (std::sqrt (e / (W + M)) < 0.0012) return 0;
        const double fs = sr / step; std::array<float, M> d; d[0] = 1; double sum = 0;
        for (int t = 1; t < M; ++t)
        {
            double s = 0; for (int i = 0; i < W; ++i) { const double q = b[(size_t) i] - b[(size_t) (i + t)]; s += q * q; }
            sum += s; d[(size_t) t] = (float) (sum > 0 ? s * t / sum : 1);
        }
        for (int t = 14; t < M - 1; ++t)
            if (d[(size_t) t] < 0.13f)
            {
                while (t + 1 < M - 1 && d[(size_t) t + 1] < d[(size_t) t]) ++t;
                auto fine = [&] (int q) { const float a = d[(size_t) q - 1], c = d[(size_t) q], g = d[(size_t) q + 1], den = a - 2 * c + g; return (float) q + (std::abs (den) > 1e-9f ? 0.5f * (a - g) / den : 0.0f); };
                float per = fine (t);   // then measure across as many periods as fit, which sharpens high notes
                for (int k = 2; per * (float) k < M - 3; ++k) { int q = juce::roundToInt (per * (float) k); while (q + 1 < M - 1 && d[(size_t) q + 1] < d[(size_t) q]) ++q; while (q > 2 && d[(size_t) q - 1] < d[(size_t) q]) --q; if (std::abs ((float) q - per * (float) k) > per * 0.1f || q >= M - 2 || d[(size_t) q] > 0.3f) break; per = fine (q) / (float) k; }
                return (float) fs / per;
            }
        return 0;
    }
    double sr = 48000; int step = 4, cnt = 0; Biquad lp; std::array<float, 8192> ring {}; std::atomic<int> wp { 0 };
};

struct PeakLimiter
{
    void prepare (double r) { rel = (float) (1 - std::exp (-1 / (0.09 * r))); g = 1; }
    void process (float* L, float* R, int n, bool on)
    {
        const float ceil = 0.97f; float m = 1;
        for (int i = 0; i < n; ++i)
        {
            const float pk = std::max (std::abs (L[i]), std::abs (R[i]));
            const float t = on && pk > ceil ? ceil / pk : 1.0f;
            g = t < g ? t : g + rel * (t - g);
            L[i] *= g; R[i] *= g; m = std::min (m, g);
        }
        reduction = m;
    }
    float g = 1, rel = 0; std::atomic<float> reduction { 1 };
};
} // namespace nk
