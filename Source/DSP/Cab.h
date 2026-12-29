#pragma once
#include "Common.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace nk
{
struct IrInfo { juce::String name, path, detail, error; std::vector<float> wave; bool loaded = false; };

/** Two impulse responses with their own level, pan, filters, polarity and time offset. */
class DualCab
{
public:
    struct Side { bool on = true, flip = false; float level = 0, pan = 0, lc = 20, hc = 20000, alignMs = 0; };

    /** A neutral closed-back 4x12 made from filters, so DI captures are playable before any IR is loaded. */
    static juce::AudioBuffer<float> builtIn (double sr)
    {
        const int N = (int) (0.06 * sr); juce::AudioBuffer<float> b (1, N); b.clear(); b.setSample (0, 0, 1);
        std::vector<Biquad> f (11);
        f[0].highpass (sr, 78, 0.9); f[1].peak (sr, 118, 1.4, 4.5); f[2].peak (sr, 410, 0.9, -4.5); f[3].peak (sr, 760, 2.2, -1.5); f[4].peak (sr, 1650, 1.6, 2);
        f[5].peak (sr, 2750, 1.5, 5.5); f[6].peak (sr, 3900, 3.0, 2.5); f[7].lowpass (sr, 4900, 0.95); f[8].lowpass (sr, 5600, 0.8); f[9].lowpass (sr, 8200, 0.7); f[10].peak (sr, 3250, 6, -2.5);
        for (int i = 0; i < N; ++i) { float x = b.getSample (0, i); for (auto& q : f) x = q (x); b.setSample (0, i, x * (float) std::pow (1.0 - (double) i / N, 0.7)); }
        return b;
    }

    void prepare (double r)
    {
        sr = r;
        for (int s = 0; s < 2; ++s)
        {
            conv[s].prepare ({ sr, 256, 1 }); conv[s].reset(); dl[s].prepare ((int) (sr * 0.012)); lc[s].reset(); hc[s].reset(); lc2[s].reset(); hc2[s].reset(); gl[s].prepare (sr); gr[s].prepare (sr); al[s].prepare (sr, 60);
        }
        reload();
    }
    void reload()
    {
        for (int s = 0; s < 2; ++s)
        {
            if (info[s].path.isNotEmpty()) load (s, juce::File (info[s].path));
            else if (s == 0) push (0, builtIn (sr), sr);
        }
    }
    bool load (int s, const juce::File& f)
    {
        IrInfo n; n.path = f.getFullPathName(); n.name = f.getFileNameWithoutExtension();
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr || r->lengthInSamples < 8 || r->sampleRate < 8000) { n.error = f.existsAsFile() ? "Not a WAV or AIFF impulse response" : "File not found"; info[s] = n; if (s == 0) push (0, builtIn (sr), sr); else has[1] = false; return false; }
        const int len = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 0.5));
        juce::AudioBuffer<float> b ((int) std::min (2u, r->numChannels), len); r->read (&b, 0, len, 0, true, true);
        if (b.getNumChannels() == 2) { b.applyGain (0.5f); b.addFrom (0, 0, b, 1, 0, len); }
        juce::AudioBuffer<float> m (1, len); m.copyFrom (0, 0, b, 0, 0, len);
        n.detail = juce::String (r->sampleRate / 1000, 1) + "k  " + juce::String ((int) r->bitsPerSample) + "-bit  " + juce::String ((int) (1000.0 * (double) r->lengthInSamples / r->sampleRate)) + " ms";
        const int show = std::min (len, (int) (r->sampleRate * 0.03)); float pk = 1e-9f; for (int i = 0; i < len; ++i) pk = std::max (pk, std::abs (m.getSample (0, i)));
        for (int k = 0; k < 220; ++k) { float v = 0; for (int i = k * show / 220; i < std::max (k * show / 220 + 1, (k + 1) * show / 220) && i < len; ++i) if (std::abs (m.getSample (0, i)) > std::abs (v)) v = m.getSample (0, i); n.wave.push_back (v / pk); }
        n.loaded = true; info[s] = n; push (s, std::move (m), r->sampleRate); return true;
    }
    void clear (int s) { info[s] = {}; if (s == 0) push (0, builtIn (sr), sr); else has[1] = false; }
    bool active (int s) const { return s == 0 || info[1].loaded; }

    /** Processes the cab bus into stereo and adds it to L/R. */
    void process (const float* in, float* L, float* R, int n, bool on, const Side* sd, float blend)
    {
        const bool two = has[1].load() && sd[1].on, one = sd[0].on;
        for (int s = 0; s < 2; ++s)
        {
            if (s == 1 && ! has[1].load()) continue;
            float t[256]; std::copy_n (in, n, t);
            float* ch[1] = { t }; juce::dsp::AudioBlock<float> blk (ch, 1, (size_t) n);
            conv[s].process (juce::dsp::ProcessContextReplacing<float> (blk));
            lc[s].highpass (sr, sd[s].lc); lc2[s].highpass (sr, sd[s].lc, .6); hc[s].lowpass (sr, sd[s].hc); hc2[s].lowpass (sr, sd[s].hc, .6);
            const bool useL = sd[s].lc > 21, useH = sd[s].hc < 19500;
            const float w = ! on || ! sd[s].on ? 0.0f : (one && two) ? (s == 0 ? std::cos (blend * kPi * .5f) : std::sin (blend * kPi * .5f)) * 1.0f : 1.0f;
            const float g = w * db (sd[s].level) * (sd[s].flip ? -1.0f : 1.0f), pl = std::sqrt (std::min (1.0f, 1 - sd[s].pan)), pr = std::sqrt (std::min (1.0f, 1 + sd[s].pan));
            for (int i = 0; i < n; ++i)
            {
                dl[s].push (t[i]); al[s].snapIfFirst (sd[s].alignMs);
                const float d = al[s].next (sd[s].alignMs) * 0.001f * (float) sr;
                float y = d < 0.01f ? dl[s].at (0) : dl[s].read (std::max (1.0f, d)) ;
                if (useL) y = lc2[s] (lc[s] (y));
                if (useH) y = hc2[s] (hc[s] (y));
                L[i] += y * gl[s].next (g * pl); R[i] += y * gr[s].next (g * pr);
            }
        }
    }
    IrInfo info[2];
    /** The impulse responses as they are played, for measuring loudness. Message thread only. */
    struct Kept { std::vector<float> h; double rate = 48000; };
    Kept kept[2];
    bool hasSide (int s) const { return has[s].load(); }
private:
    /** Scales by energy between 80 Hz and 6 kHz so swapping IRs keeps the volume steady. */
    void push (int s, juce::AudioBuffer<float> b, double rate)
    {
        Biquad h, l; h.highpass (rate, 80); l.lowpass (rate, 5000); double e = 0;
        for (int i = 0; i < b.getNumSamples(); ++i) { const double y = l (h (b.getSample (0, i))); e += y * y; }
        b.applyGain ((float) (std::sqrt (10000.0 / rate) * 0.9 / std::sqrt (e + 1e-12)));
        kept[s].h.assign (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples()); kept[s].rate = rate;
        conv[s].loadImpulseResponse (std::move (b), rate, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
        has[s] = true;
    }
    double sr = 48000; juce::dsp::Convolution conv[2]; DelayLine dl[2]; Biquad lc[2], hc[2], lc2[2], hc2[2]; Smooth gl[2], gr[2], al[2]; std::atomic<bool> has[2] { false, false };
};
} // namespace nk
