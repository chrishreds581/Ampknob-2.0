#pragma once
#include "Params.h"
#include "../DSP/Effects.h"

namespace nk
{
/** A pedal built like the main amp: ten captures on one knob, sorted by gain, morphed and matched, with a parametric model's own controls. */
struct NamPedal
{
    // --- audio thread
    void prepare (double r)
    {
        sr = r; amp.prepare (r); for (auto* s : { &g, &lv, &mx, &wet }) s->prepare (r, 14); line.prepare (4096); lo.reset(); hi.reset(); lastTone = 9; asleep = true;
    }
    void process (float* x, int n, const ParamBank& p, int ped)
    {
        auto P = [&] (int k) { return p (pedParam (ped, k)); };
        const bool on = p.on (pedParam (ped, eOn)); const int lat = juce::jlimit (0, 3500, amp.latencySamples());
        float dry[kMaxChunk], w[kMaxChunk], d2[kMaxChunk];
        for (int i = 0; i < n; ++i) { line.push (x[i]); dry[i] = line.at (lat); }
        wet.snapIfFirst (0);
        if (! on && wet.v < 1.0e-3f) { amp.takeSwaps(); if (! asleep) { amp.rest(); asleep = true; } wet.v = 0; std::copy_n (dry, n, x); return; }
        asleep = false;

        const float gain = db (P (eGain)), level = db (P (eLevel)), mix = P (eMix), tone = P (eTone);
        g.snapIfFirst (gain); lv.snapIfFirst (level); mx.snapIfFirst (mix);
        for (int i = 0; i < n; ++i) x[i] *= g.next (gain);
        MorphSettings m; m.knob = P (eMorph); m.multiCore = false;
        std::array<SlotSettings, kNumSlots> ss;
        for (size_t s = 0; s < kNumSlots; ++s) for (size_t c = 0; c < kMaxCtl; ++c) { const int t = map[s][c].load(); if (t >= 0) ss[s].ctl[c] = p.norm (pedParam (ped, eCtl0 + t)); }
        amp.process (x, w, d2, n, m, ss);
        if (std::abs (tone - lastTone) > .002f) { lastTone = std::abs (lastTone) > 2 ? tone : lastTone + .4f * (tone - lastTone); lo.lowshelf (sr, 320, -8 * lastTone); hi.highshelf (sr, 1700, 8 * lastTone); }
        // Dry signal covers for the pedal until its captures are actually sounding, so switching never leaves a hole.
        const float target = on && loadedCount.load() > 0 && amp.sounding() ? 1.0f : 0.0f;
        for (int i = 0; i < n; ++i) { const float a = wet.next (target) * mx.next (mix), y = hi (lo (w[i])) * lv.next (level); x[i] = dry[i] + a * (y - dry[i]); }
    }

    // --- message thread
    /** One set of knobs for the whole pedal: captures that share a control name share the knob. */
    void rebuildControls()
    {
        controls.clear(); int count = 0;
        for (int s = 0; s < kNumSlots; ++s)
        {
            const auto info = amp.info (s); const bool ok = amp.isLoaded (s); count += ok;
            for (int c = 0; c < kMaxCtl; ++c)
            {
                int t = -1;
                if (ok && c < (int) info.controls.size())
                {
                    const auto& k = info.controls[(size_t) c];
                    for (int q = 0; q < (int) controls.size(); ++q) if (controls[(size_t) q].name.equalsIgnoreCase (k.name)) t = q;
                    if (t < 0 && controls.size() < kMaxCtl) { t = (int) controls.size(); controls.push_back (k); }
                }
                map[(size_t) s][(size_t) c] = t;
            }
        }
        loadedCount = count;
    }

    MorphAmp amp { true };
    std::vector<ModelControl> controls;
    std::array<std::array<std::atomic<int>, kMaxCtl>, kNumSlots> map {};
    std::atomic<int> loadedCount { 0 };
    juce::String note; juce::uint32 noteAt = 0;

private:
    double sr = 48000; Smooth g, lv, mx, wet; DelayLine line; Biquad lo, hi; float lastTone = 9; bool asleep = true;
};
} // namespace nk
