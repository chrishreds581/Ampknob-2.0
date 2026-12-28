#pragma once
#include "Effects.h"

namespace nk
{
/** GRAVEWAKE: twelve reverb engines around a modulated 16-line feedback delay network. */
struct GwParams
{
    int engine = 1;
    float decay = 2.8f, pre = 20, size = .5f, diff = .7f, mod = .3f, low = 1, high = .5f, lc = 90, hc = 8500, width = 1, a = .5f, b = .5f, c = .3f, tone = 0, rate = 1, drive = 0;
    bool freeze = false, infinite = false;
};

struct GwInfo { const char *name, *kind, *a, *b, *c; };
inline const std::array<GwInfo, 12>& gwEngines()
{
    static const std::array<GwInfo, 12> e {{
        { "CRYPT", "Room", "WALLS", "DISTANCE", "SHAPE" },      { "NAVE", "Hall", "EARLY", "DEPTH", "AIR" },
        { "SLAB", "Plate", "SHEEN", "METAL", "TENSION" },       { "COIL", "Spring", "TENSION", "DWELL", "SPRINGS" },
        { "RISE", "Swell", "RISE TIME", "SENS", "MOTION" },     { "BLOOM", "Bloom", "BUILD", "FEED", "BODY" },
        { "MIST", "Cloud", "DRIFT", "HAZE", "BEND" },           { "CHOIR", "Vocal", "VOWEL", "VOICE", "SINGERS" },
        { "HALO", "Shimmer", "HALO", "INTERVAL", "SUB OCT" },   { "TOMB ECHO", "Tape heads", "HEADS", "REVERB", "WOW" },
        { "SEVER", "Gated / reverse", "SHAPE", "DENSITY", "REPEAT" }, { "STONES", "Reflections", "ROOM", "POSITION", "MATERIAL" } }};
    return e;
}

class GravewakeCore
{
public:
    void prepare (double r)
    {
        sr = r;
        for (int i = 0; i < 16; ++i) { ln[i].prepare ((int) (0.24 * sr)); lo[i].setHz (sr, 260); hi[i].setHz (sr, 3600); lfo[i].ph = (float) i / 16; cur[i] = 0; }
        for (int c = 0; c < 2; ++c)
        {
            pre[c].prepare ((int) (1.0 * sr)); tap[c].prepare ((int) (2.6 * sr));
            const double d[4] = { 4.7, 7.3, 11.9, 17.1 }; for (int k = 0; k < 4; ++k) dif[c][k].prepare ((int) (d[k] * (c ? 1.09 : 1) * .001 * sr));
            const double l[4] = { 61, 97, 143, 211 };     for (int k = 0; k < 4; ++k) lng[c][k].prepare ((int) (l[k] * (c ? 1.05 : 1) * .001 * sr * 1.6));
            spr[c].prepare ((int) (0.09 * sr)); for (auto& s : disp[c]) s.fill (0.0f);
            voc[c].prepare ((int) (0.08 * sr)); shf[c].prepare ((int) (0.2 * sr));
        }
        spr[2].prepare ((int) (0.09 * sr)); clear();
    }
    void clear()
    {
        for (int i = 0; i < 16; ++i) { ln[i].clear(); lo[i].reset(); hi[i].reset(); }
        for (int c = 0; c < 2; ++c)
        {
            pre[c].clear(); tap[c].clear(); spr[c].clear(); shf[c].clear(); for (auto& a : dif[c]) a.d.clear(); for (auto& a : lng[c]) a.d.clear();
            for (auto& s : disp[c]) s.fill (0.0f); shLp[c].reset(); olc[c].reset(); ohc[c].reset(); for (auto& f : form[c]) f.reset(); shOut[c] = 0; tfl[c].reset(); bz[c] = 0; sprLp[c].reset(); sprHp[c].reset();
        }
        for (auto& q : disp[2]) q.fill (0.0f); spr[2].clear(); sprLp[2].reset(); sprHp[2].reset();
        for (int c = 0; c < 2; ++c) { voc[c].clear(); tl[c].reset(); th[c].reset(); air[c].reset(); for (auto& f : ring[c]) f.reset(); for (auto& f : wall[c]) f.reset(); rep[c] = 0; }
        env = 0; swell = 0; first = true; energy = 0; holdS = inS = 0; tapFade = 1; tapKey = -1; headT = 0; for (auto& q : sprCur) q = 0;
    }
    void set (const GwParams& n)
    {
        if (first) p = n;
        else
        {   // glide every continuous control so nothing zips or clicks
            const float GwParams::* f[] = { &GwParams::decay, &GwParams::pre, &GwParams::size, &GwParams::diff, &GwParams::mod, &GwParams::low, &GwParams::high, &GwParams::lc, &GwParams::hc, &GwParams::width, &GwParams::a, &GwParams::b, &GwParams::c, &GwParams::tone, &GwParams::rate, &GwParams::drive };
            auto q = n; for (auto m : f) { const float o = p.*m, t = n.*m, d = t - o; const_cast<float&> (q.*m) = std::abs (d) <= 1.0e-3f * std::max (1.0e-1f, std::abs (t)) ? t : o + .22f * d; } p = q;
        }
        const double ms = 0.001 * sr; const int e = p.engine;
        static const float scale[12] = { .42f, 1.0f, .62f, .5f, 1.0f, 1.1f, 1.55f, 1.05f, 1.15f, .8f, .5f, .4f };
        static const float base[16] = { 31.1f, 34.7f, 38.3f, 41.9f, 45.1f, 48.7f, 52.9f, 57.7f, 61.3f, 65.9f, 70.7f, 75.1f, 80.3f, 85.9f, 91.3f, 97.1f };
        const float sc = scale[e] * (0.45f + 1.1f * p.size) * (e == 2 ? 1.2f - .4f * p.c : 1.0f), T = std::max (0.08f, p.decay), hiMul = e == 2 ? std::min (1.6f, p.high * (1.0f + 0.9f * p.a)) : e == 0 ? p.high * (1.35f - .9f * p.a) : e == 1 ? std::min (1.5f, p.high * (1 + .8f * p.c)) : p.high;
        for (int i = 0; i < 16; ++i)
        {
            tgt[i] = std::min ((float) (ln[i].mask - 300), (float) (base[i] * sc * ms));
            const float s = tgt[i] / (float) sr;
            auto g = [&] (float t) { return std::min (0.99985f, std::pow (10.0f, -3 * s / std::max (0.05f, t))); };
            gm[i] = g (T); gl[i] = g (T * p.low); gh[i] = g (T * hiMul);
            lfo[i].set (sr, (0.17f + 0.061f * (float) i) * (e == 6 ? 0.55f : 1.0f) * p.rate);
        }
        modS = (float) ms * p.mod * (e == 6 ? 1.5f + p.a * 2.2f : e == 7 ? 1.4f : 0.62f);
        loopLoss = std::sqrt (std::max (1.0e-5f, 1 - gm[8] * gm[8]));
        const float dg = 0.25f + 0.5f * p.diff;
        for (int c = 0; c < 2; ++c)
        {
            for (auto& a : dif[c]) a.g = dg;
            olc[c].highpass (sr, p.lc); ohc[c].lowpass (sr, p.hc, 0.6); tl[c].lowshelf (sr, 320, -6 * p.tone); th[c].highshelf (sr, 2400, 6 * p.tone); air[c].highshelf (sr, 6500, e == 1 ? 5 * p.c : 0); shLp[c].lowpass (sr, 5200); tfl[c].lowpass (sr, 4200, .6);
            ring[c][0].peak (sr, 430 * (c ? 1.04 : 1), 9, e == 2 ? 9 * p.b : 0); ring[c][1].peak (sr, 1370 * (c ? .97 : 1), 12, e == 2 ? 8 * p.b : 0); ring[c][2].peak (sr, 3150 * (c ? 1.03 : 1), 14, e == 2 ? 7 * p.b : 0);
            for (int o = 0; o < 3; ++o) wall[c][o].lowpass (sr, 16000 * std::pow (1 - .86 * (e == 0 ? p.a : p.c), o + 1.0) + 700, .6);
        }
        for (int c = 0; c < 3; ++c) { sprLp[c].lowpass (sr, 2600 + 2600 * p.high, .8); sprHp[c].highpass (sr, 110); }
        if (e == 7) setVowel (p.a);
        if (tapFade >= 1 && (e == 0 || e == 1 || e >= 10))     // new tap set only when something moved; it then crossfades in
        {
            const float key = (float) e * 1000 + p.size * 7.3f + p.a * 13.1f + p.b * 29.7f + (e == 0 ? p.c * 51.3f : 0) + (e == 10 ? p.decay * 3.7f : 0);
            if (std::abs (key - tapKey) > 1.0e-3f) { set2 ^= 1; if (e == 10) buildShape(); else buildEarly(); tapFade = tapKey < 0 ? 1.0f : 0.0f; tapKey = key; }
        }
        if (first) { for (int i = 0; i < 16; ++i) cur[i] = tgt[i]; preCur = (float) (p.pre * ms); first = false; }
    }

    /** Adds nothing: writes pure wet signal. */
    void process (const float* inL, const float* inR, float* oL, float* oR, int n)
    {
        static const float trim[12] = { 1.15f, .95f, .85f, 1.0f, 1.0f, .85f, 1.0f, 2.1f, .9f, .8f, 1.2f, 1.1f };
        const float ms = (float) (sr * 0.001), preT = p.pre * ms, slew = 1 - std::exp (-1 / (float) (0.15 * sr)), hs = 1 - std::exp (-1 / (float) (0.05 * sr)), tf = 1 / (float) (.045 * sr), out = trim[p.engine];
        if (p.engine == 7) { vph += (float) n / (float) sr * 0.11f; if (vph > 1) vph -= 1; setVowel (clamp01 (p.a + 0.22f * p.mod * std::sin (2 * kPi * vph))); }
        float en = 0;
        for (int i = 0; i < n; ++i)
        {
            preCur += slew * (preT - preCur);
            pre[0].push (inL[i]); pre[1].push (inR[i]);
            float x[2] = { pre[0].read (preCur + 1), pre[1].read (preCur + 1) }, y[2] {};
            holdS += hs * ((p.freeze || p.infinite ? 1.0f : 0.0f) - holdS); inS += hs * ((p.freeze ? 1.0f : 0.0f) - inS);
            const float dg = 1 + 9 * p.drive * p.drive; for (auto& q : x) q = (p.drive > .001f ? std::tanh (q * dg) / std::pow (dg, .72f) : q) * (1 - inS);
            if (tapFade < 1) tapFade = std::min (1.0f, tapFade + tf);
            switch (p.engine)
            {
                case 3:  spring (x, y); break;
                case 9:  heads (x, y, ms); break;
                case 10: gated (x, y); break;
                case 11: { early (x, y); float d[2] = { y[0], y[1] }; for (int c = 0; c < 2; ++c) { dif[c][0].g = dif[c][1].g = 0.45f * p.diff; d[c] = dif[c][1] (dif[c][0] (y[c])); } y[0] = d[0]; y[1] = d[1]; break; }
                default: space (x, y, ms); break;
            }
            if (p.engine == 3 || p.engine >= 10)     // engines without the network borrow it to hold a sound
            {
                float k[2] = { y[0] * .8f * (1 - inS), y[1] * .8f * (1 - inS) }, h[2]; network (k, h);
                for (int c = 0; c < 2; ++c) y[c] = y[c] * (1 - .5f * holdS) + h[c] * holdS;
            }
            for (int c = 0; c < 2; ++c) y[c] = th[c] (tl[c] (y[c]));
            const float m = 0.5f * (y[0] + y[1]), s = 0.5f * (y[0] - y[1]) * p.width;
            oL[i] = ohc[0] (olc[0] (m + s)) * out; oR[i] = ohc[1] (olc[1] (m - s)) * out;
            en = std::max (en, std::abs (oL[i]) + std::abs (oR[i]));
        }
        energy = std::max (en, energy * std::exp (-(float) n / (float) (0.12 * sr)));
    }
    float level() const { return energy; }

private:
    void network (const float* x, float* y)
    {
        float v[16];
        for (int i = 0; i < 16; ++i)
        {
            cur[i] += 0.00006f * (tgt[i] - cur[i]);
            const float s = ln[i].read (cur[i] + modS * (1 + lfo[i].sine()) + 1);
            const float l = lo[i].lp (s), h = hi[i].lp (s), n = gl[i] * l + gm[i] * (h - l) + gh[i] * (s - h);
            const float keep = s * .99997f / (1 + .02f * std::max (0.0f, s * s - .25f));       // held sound neither fades nor builds up without limit
            v[i] = n + holdS * (keep - n);
        }
        y[0] = 0.32f * (v[0] - v[2] + v[4] - v[6] + v[9] - v[11] + v[13] - v[15]);
        y[1] = 0.32f * (v[1] - v[3] + v[5] - v[7] + v[8] - v[10] + v[12] - v[14]);
        for (int h = 1; h < 16; h <<= 1)
            for (int i = 0; i < 16; i += h << 1)
                for (int j = i; j < i + h; ++j) { const float a = v[j], b = v[j + h]; v[j] = a + b; v[j + h] = a - b; }
        for (int i = 0; i < 16; ++i) ln[i].push (v[i] * 0.25f + x[i & 1] * (1 - .65f * holdS) * ((i & 2) ? -0.35f : 0.35f));
    }
    void space (float* x, float* y, float ms)
    {
        const int e = p.engine; float er[2] {};
        if (e == 0 || e == 1) early (x, er);
        if (e == 4)
        {
            const float a = std::max (std::abs (x[0]), std::abs (x[1])), th = 0.05f * std::pow (0.05f, p.b);
            env = std::max (a, env * (1 - 1 / (0.05f * (float) sr)));
            const float rise = (60 + 1900 * p.a * p.a) * ms;
            swell = env > th ? std::min (1.0f, swell + 1 / rise) : std::max (0.0f, swell - 1 / (0.06f * (float) sr));
            x[0] *= swell * swell * 1.5f; x[1] *= swell * swell * 1.5f;
        }
        if (e == 5 || e == 6)
        {
            const float len = e == 5 ? 0.35f + 0.65f * p.a : 0.6f + 0.4f * p.b, fb = e == 5 ? 0.62f * p.b : 0.0f, m = lfo[3].sine() * ms * 1.2f * p.mod;
            for (int c = 0; c < 2; ++c)
            {
                float z = x[c] + fb * bz[1 - c];
                for (int k = 0; k < 4; ++k) { auto& a = lng[c][k]; a.g = e == 5 ? .44f + .26f * p.c : 0.58f; z = a.mod (z, (float) a.len * len * 0.95f + ((k & 1) ? m : -m) - 2 * ms); }
                bz[c] = std::tanh (z); x[c] = e == 6 ? z * (0.3f + 0.7f * p.b) + x[c] * (0.7f - 0.7f * p.b) : z;
            }
        }
        if (e == 6 && p.c > .001f)     // bend: two slow detuned copies, up on one side and down on the other
        {
            const float W = .06f * (float) sr;
            for (int c = 0; c < 2; ++c) { const float rt = std::pow (2.0f, (c ? -1.0f : 1.0f) * p.c * 55 / 1200); float& f = bph[c]; f += (1 - rt) / W; f -= std::floor (f); voc[c].push (x[c]); const float g = f >= .5f ? f - .5f : f + .5f, a = std::sin (kPi * f), b = std::sin (kPi * g); x[c] = x[c] * (1 - .6f * p.c) + .8f * p.c * (a * a * voc[c].read (f * W + 2) + b * b * voc[c].read (g * W + 2)); }
        }
        if (e == 7)     // singers: up to four extra voices, each wandering in pitch by itself
        {
            float in2[2] = { x[0], x[1] }; const float n = p.c * 4; for (int c = 0; c < 2; ++c) voc[c].push (in2[c]);
            for (int k = 0; k < 4; ++k) { const float g = clamp01 (n - (float) k) * .55f; vl[k].set (sr, (.31f + .17f * (float) k) * p.rate); const float m = vl[k].sine(); if (g > 0) x[k & 1] += g * voc[(k >> 1) & 1].read (ms * (13 + 7 * (float) k + (1.2f + 3.4f * p.mod) * m)); }
        }
        for (int c = 0; c < 2; ++c) for (auto& a : dif[c]) x[c] = a (x[c]);
        if (e == 8)
        {
            static const float iv[5] = { 5, 7, 12, 19, 24 };
            const float r = std::pow (2.0f, iv[juce::jlimit (0, 4, (int) (p.b * 4.99f))] / 12), W = 0.085f * (float) sr;
            sph += (1 - r) / W; while (sph < 0) sph += 1; dph += .5f / W; if (dph >= 1) dph -= 1; const float d2 = dph >= .5f ? dph - .5f : dph + .5f; const float s2 = sph >= .5f ? sph - .5f : sph + .5f;
            const float g = 0.85f * p.a * loopLoss;
            for (int c = 0; c < 2; ++c)
            {
                auto w = [] (float t) { const float s = std::sin (kPi * t); return s * s; };
                shf[c].push (shOut[c]);
                const float up = w (sph) * shf[c].read (sph * W + 2) + w (s2) * shf[c].read (s2 * W + 2), dn = p.c > .001f ? w (dph) * shf[c].read (dph * W + 2) + w (d2) * shf[c].read (d2 * W + 2) : 0.0f;
                const float sh = up * (c ? .8f : 1.0f) + dn * p.c * (c ? 1.0f : .7f);
                x[c] += (1 - holdS) * std::tanh (shLp[c] (sh)) * g * 1.5f;
            }
        }
        network (x, y);
        shOut[0] = y[0]; shOut[1] = y[1];
        if (e == 0) { const float d = 0.35f + 0.65f * p.b; for (int c = 0; c < 2; ++c) y[c] = y[c] * d + er[c] * (1.25f - 0.8f * p.b) * (0.4f + p.a); }
        if (e == 1) for (int c = 0; c < 2; ++c) y[c] = y[c] * (0.55f + 0.6f * p.b) + er[c] * p.a * 0.8f;
        if (e == 1) for (int c = 0; c < 2; ++c) y[c] = air[c] (y[c]);
        if (e == 2) for (int c = 0; c < 2; ++c) y[c] = ring[c][2] (ring[c][1] (ring[c][0] (y[c])));
        if (e == 4) { mph += (.13f * p.rate) / (float) sr; if (mph > 1) mph -= 1; const float a = (.25f + .25f * p.c * std::sin (2 * kPi * mph)) * kPi; const float l = y[0], q = y[1]; y[0] = l * std::cos (a) * 1.414f; y[1] = q * std::sin (a) * 1.414f; }
        if (e == 7) for (int c = 0; c < 2; ++c) { const float f = form[c][0] (y[c]) + 0.75f * form[c][1] (y[c]) + 0.45f * form[c][2] (y[c]); y[c] = y[c] * (0.55f - 0.5f * p.b) + f * (0.5f + 1.1f * p.b); }
    }
    void spring (float* x, float* y)
    {
        const float dr = 1 + 7 * p.b * p.b; const float base = (0.030f + 0.022f * (1 - p.a)) * (0.7f + 0.6f * p.size) * (float) sr;
        const float w = lfo[2].sine() * p.mod * 5; float o[3] {};
        static const float ratio[3] = { 1.0f, 1.13f, .87f };
        const float w1 = p.c >= .334f ? 1.0f : 0.0f, w2 = p.c >= .668f ? 1.0f : 0.0f; sg[1] += .0007f * (w1 - sg[1]); sg[2] += .0007f * (w2 - sg[2]);
        for (int c = 0; c < 3; ++c)
        {
            sprCur[c] = sprCur[c] <= 0 ? base * ratio[c] : sprCur[c] + .00012f * (base * ratio[c] - sprCur[c]);     // tension glides like a real tank being bent
            if (c > 0 && sg[c] < 1.0e-3f) continue;
            const float len = sprCur[c], T = std::max (.3f, p.decay), g = std::min (0.97f, std::pow (10.0f, -3 * (len / (float) sr + 0.012f) / T));
            const float mono = .5f * (x[0] + x[1]), in = c == 2 ? mono : c == 0 ? mono + sg[1] * (.25f * x[0] - .25f * x[1]) : 0.75f * x[1] + 0.25f * x[0];
            float v = std::tanh (dr * in) / std::sqrt (dr) + spr[c].read (len + (c == 1 ? w : -w)) * -g;
            v = sprLp[c] (sprHp[c] (v));
            for (int k = 0; k < kDisp; ++k)     // stretched allpasses give the chirp
            {
                auto& z = disp[c][(size_t) k]; const int at = dpos[c]; const float d = z[(size_t) at], u = v + 0.62f * d; z[(size_t) at] = u; v = d - 0.62f * u;
            }
            dpos[c] = (dpos[c] + 1) % kStretch; spr[c].push (v); o[c] = v * 1.5f;
        }
        voc[0].push (o[0]); const float g1 = sg[1], g2 = .7f * sg[2];
        y[0] = o[0] + .35f * g1 * o[1] + g2 * o[2]; y[1] = (1 - g1) * voc[0].at ((int) (.0011 * sr)) + g1 * (o[1] + .35f * o[0]) - g2 * o[2];
    }
    void heads (float* x, float* y, float ms)
    {
        headT = headT <= 0 ? (90 + 480 * p.size) * ms : headT + .00006f * ((90 + 480 * p.size) * ms - headT); const float T = headT, fb = std::min (0.92f, std::pow (10.0f, -3 * T / (float) sr / std::max (.2f, p.decay)));
        for (int h = 0; h < 4; ++h) hg[h] += .001f * (((float) h <= p.a * 3.99f ? 1.0f : 0.0f) - hg[h]);
        flut += 6.3f * p.rate / (float) sr; if (flut > 1) flut -= 1; const float w = (lfo[1].sine() * 2.4f + .35f * std::sin (2 * kPi * flut)) * p.c * ms + lfo[3].sine() * p.mod * ms;
        float r[2] {};
        for (int c = 0; c < 2; ++c)
        {
            for (int h = 1; h <= 4; ++h) if (hg[h - 1] > 1.0e-3f) r[c] += hg[h - 1] * tap[c].read (std::min ((float) tap[c].mask - 8, T * (float) h * 0.94f + w * (float) h)) * (1 - 0.16f * (float) h) * (((h + c) & 1) ? 1.0f : .38f);
            const float l = tap[1 - c].read (T + w);
            tap[c].push (std::tanh (1.1f * (x[c] + (fb + holdS * (.909f - fb)) * tfl[c] (l))));
        }
        float d[2] = { r[0] * (1 - inS), r[1] * (1 - inS) }, z[2];
        for (int c = 0; c < 2; ++c) for (auto& a : dif[c]) d[c] = a (d[c]);
        network (d, z);
        for (int c = 0; c < 2; ++c) y[c] = r[c] * (1 - .55f * p.b) + z[c] * p.b;
    }
    void gated (float* x, float* y)
    {
        const int A = set2, B = set2 ^ 1, N = shN[A], NB = shN[B]; const float f = tapFade;
        for (int c = 0; c < 2; ++c)
        {
            float z = x[c] + .62f * p.c * rep[1 - c]; for (auto& a : dif[c]) z = a (z);
            tap[c].push (z); float s = 0, q = 0;
            for (int k = 0; k < N; ++k) s += tap[c].at (shT[A][c][(size_t) k]) * shG[A][c][(size_t) k];
            if (f < 1) for (int k = 0; k < NB; ++k) q += tap[c].at (shT[B][c][(size_t) k]) * shG[B][c][(size_t) k];
            y[c] = 2.4f * (s * f / std::sqrt ((float) N) + q * (1 - f) / std::sqrt ((float) NB));
        }
        for (int c = 0; c < 2; ++c) rep[c] = std::tanh (y[c]);
    }
    /** Every path is delayed, attenuated and dulled by the walls it met: one, two, or three and more. */
    void early (const float* x, float* y)
    {
        tap[0].push (x[0]); tap[1].push (x[1]); y[0] = y[1] = 0;
        for (int v = 0; v < (tapFade < 1 ? 2 : 1); ++v)
        {
            const int S = v ? set2 ^ 1 : set2; const float f = v ? 1 - tapFade : tapFade;
            for (int c = 0; c < 2; ++c)
            {
                float o[3] {}; const auto& t = er[S][c];
                for (int k = 0; k < t.n; ++k) o[t.ord[(size_t) k]] += tap[(k + c) & 1].at (t.t[(size_t) k]) * t.g[(size_t) k];
                for (int k = 0; k < 3; ++k) grp[c][k] = (v ? grp[c][k] : 0) + o[k] * f;
            }
        }
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 3; ++k) y[c] += wall[c][k] (grp[c][k]);
    }
    /** Image sources of a shoebox room: 256 paths per ear for Stones, 40 for Crypt and Nave. */
    void buildEarly()
    {
        const int e = p.engine; const float s = e == 11 ? 3 + 26 * p.size * (0.4f + p.a) : e == 0 ? 3 + 7 * p.size : 10 + 22 * p.size, sh = e == 0 ? p.c : .35f;
        const float D[3] = { s, s * (0.95f - .5f * sh), s * (0.52f - .26f * sh) }, pos = e == 11 ? .12f + .76f * p.b : .38f; const float absorb = .84f - .3f * (e == 0 ? p.a : e == 11 ? p.c : .3f);
        const float S[3] = { D[0] * .52f, D[1] * .22f, D[2] * .45f }, M[3] = { D[0] * pos, D[1] * .7f, D[2] * .5f }; const int R = e == 11 ? 4 : 2, want = e == 11 ? kPaths : 40;
        for (int c = 0; c < 2; ++c)
        {
            int n = 0;
            for (int a = -R; a <= R; ++a) for (int b = -R; b <= R; ++b) for (int z = -R; z <= R; ++z)
            {
                const int o = std::abs (a) + std::abs (b) + std::abs (z); if (o == 0) continue;
                auto im = [&] (int k, int q) { return (k & 1) ? (float) (k + 1) * D[q] - S[q] : (float) k * D[q] + S[q]; };
                const float dx = im (a, 0) - M[0] - (c ? .11f : -.11f) * 2, dy = im (b, 1) - M[1], dz = im (z, 2) - M[2], d = std::sqrt (dx * dx + dy * dy + dz * dz);
                cand[(size_t) n++] = { d / 343.0f, std::pow (absorb, (float) o) / std::max (1.0f, d) * ((o & 1) ? -1.0f : 1.0f) * (dx * (c ? 1.0f : -1.0f) > 0 ? 1.0f : .72f), o };
            }
            std::sort (cand.begin(), cand.begin() + n, [] (auto& u, auto& v) { return u.t < v.t; }); const int N = std::min (n, want); auto& t = er[set2][c]; t.n = N;
            float q = 0; for (int k = 0; k < N; ++k) q += cand[(size_t) k].g * cand[(size_t) k].g; const float f = 1.0f / std::sqrt (q + 1e-9f);
            for (size_t k = 0; k < (size_t) N; ++k) { t.t[k] = juce::jlimit (1, tap[c].mask - 4, (int) ((cand[k].t - cand[0].t + .001f) * (float) sr)); t.g[k] = cand[k].g * f; t.ord[k] = std::min (cand[k].o, 3) - 1; }
        }
    }
    void buildShape()
    {
        juce::Random r (4711); const int N = shN[set2] = 14 + (int) (34 * p.b); const float T = juce::jlimit (.08f, 2.4f, p.decay * .4f) * (float) sr;
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < 48; ++k)
            {
                const float u = juce::jlimit (0.001f, .999f, ((float) k + .2f + .7f * r.nextFloat()) / (float) N);
                const float gate = 1.0f, rev = std::pow (u, 2.2f) * 1.8f, hump = std::sin (kPi * u) * 1.3f; const float s = p.a * 2;
                shT[set2][c][(size_t) k] = std::min (tap[c].mask - 4, 1 + (int) (u * T));
                shG[set2][c][(size_t) k] = (s < 1 ? gate + s * (hump - gate) : hump + (s - 1) * (rev - hump)) * (r.nextBool() ? 1.0f : -1.0f);
            }
    }
    void setVowel (float v)
    {
        static const float F[5][3] = { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 300, 2250, 3000 }, { 570, 840, 2410 }, { 320, 870, 2240 } };
        const float q = v * 3.999f; const int i = (int) q; const float f = q - (float) i;
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 3; ++k) form[c][k].bandpass (sr, (F[i][k] + f * (F[i + 1][k] - F[i][k])) * (c ? 1.03 : .97), 4.5 + k * 2);
    }

    static constexpr int kDisp = 70, kStretch = 4;
    double sr = 48000; GwParams p;
    DelayLine ln[16], pre[2], tap[2], spr[3], shf[2], voc[2]; OnePole lo[16], hi[16]; Lfo lfo[16]; Allpass dif[2][4], lng[2][4];
    std::array<std::array<float, kStretch>, kDisp> disp[3]; int dpos[3] {}; Lfo vl[4];
    Biquad olc[2], ohc[2], shLp[2], form[2][3], tfl[2], sprLp[3], sprHp[3], tl[2], th[2], air[2], ring[2][3], wall[2][3];
    float cur[16] {}, tgt[16] {}, gm[16] {}, gl[16] {}, gh[16] {}, shOut[2] {}, bz[2] {}, modS = 0, preCur = 0, env = 0, swell = 0, sph = 0, vph = 0, loopLoss = 1, energy = 0;
    static constexpr int kPaths = 256;
    struct Taps { int n = 0; std::array<int, kPaths> t {}; std::array<float, kPaths> g {}; std::array<int, kPaths> ord {}; } er[2][2];
    struct Cand { float t, g; int o; }; std::array<Cand, 729> cand {};
    std::array<int, 48> shT[2][2] {}; std::array<float, 48> shG[2][2] {}; float grp[2][3] {}, rep[2] {}, bph[2] {}, holdS = 0, inS = 0, tapFade = 1, tapKey = -1, dph = 0, mph = 0, flut = 0; int set2 = 0, shN[2] { 14, 14 }; float sprCur[3] {}, sg[3] { 1, 0, 0 }, hg[4] { 1, 0, 0, 0 }, headT = 0; bool first = true;
};

/** Two cores so switching engines, or switching the reverb off, lets the old tail ring out. */
class Gravewake
{
public:
    void prepare (double r) { sr = r; for (auto& c : core) c.prepare (r); in.prepare (r, 15); mixS.prepare (r); old = 0; env = 0; live = 0; tail = 0; lastEngine = -1; }
    void process (float* L, float* R, int n, bool on, const GwParams& p, float mix, float duck, bool persist = true, bool killDry = false)
    {
        if (p.engine != lastEngine)
        {
            if (lastEngine >= 0) { live ^= 1; tail = (int) (sr * 12); }
            core[live].clear(); if (! persist) tail = 0; lastEngine = p.engine; quiet = 0;
        }
        core[live].set (p);
        float a[kMaxN], b[kMaxN], wl[kMaxN], wr[kMaxN];
        for (int i = 0; i < n; ++i) { const float g = in.next (on ? 1.0f : 0.0f); a[i] = L[i] * g; b[i] = R[i] * g; }
        quiet = on || core[live].level() > 1.0e-5f ? 0 : quiet + n;
        if (quiet > sr * 2) { std::fill_n (wl, n, 0.0f); std::fill_n (wr, n, 0.0f); }   // fully decayed and off: no CPU
        else core[live].process (a, b, wl, wr, n);
        if (tail > 0)
        {
            float z[kMaxN] {}, tl[kMaxN], tr[kMaxN]; core[live ^ 1].process (z, z, tl, tr, n); const float g0 = std::min (1.0f, (float) tail / (float) (sr * 2));
            for (int i = 0; i < n; ++i) { wl[i] += tl[i] * g0; wr[i] += tr[i] * g0; }
            tail = core[live ^ 1].level() < 1.0e-5f ? 0 : tail - n;
        }
        const float eA = (float) (1 - std::exp (-1 / (0.004 * sr))), eR = (float) (1 - std::exp (-1 / (0.3 * sr)));
        float pk = 0;
        for (int i = 0; i < n; ++i)
        {
            off += .0006f * ((on || persist ? 1.0f : 0.0f) - off);
            const float d = std::max (std::abs (L[i]), std::abs (R[i])); env += (d > env ? eA : eR) * (d - env);
            const float m = mixS.next (mix), g = 1 - duck * clamp01 (env * 7), dry = killDry ? 0.0f : std::min (1.0f, 2 * (1 - m)), wet = (killDry ? m : std::min (1.0f, 2 * m)) * off;
            const float dd = on || in.v > 0.001f ? 1 + in.v * (dry - 1) : 1.0f;
            wl[i] *= wet * g; wr[i] *= wet * g; pk = std::max (pk, std::abs (wl[i]) + std::abs (wr[i]));
            L[i] = L[i] * dd + wl[i]; R[i] = R[i] * dd + wr[i];
        }
        meter = pk;
    }
    static constexpr int kMaxN = 256;
    std::atomic<float> meter { 0 };
private:
    double sr = 48000; GravewakeCore core[2]; int live = 0, old = 0, tail = 0, lastEngine = -1; double quiet = 0; Smooth in, mixS; float env = 0, off = 1;
};
} // namespace nk
