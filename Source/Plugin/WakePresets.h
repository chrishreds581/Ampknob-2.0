#pragma once
#include "Processor.h"

namespace nk
{
/** Factory reverbs: 26 guitar situations, each worked out for all 12 engines (312 sounds).
    A situation sets length, space, filtering and ducking; every engine then maps it onto its own range and its own three character controls. */
struct WakePreset { juce::String name, category; int engine; Processor::WakeSnap snap; };

inline const std::vector<WakePreset>& wakeFactory()
{
    struct Use { const char *name, *cat; float len, pre, size, diff, mod, mix, low, high, lc, hc, width, duck, a, b, c, tone, rate, drive; };
    static const Use u[] = {
        { "Tight Riff", "Metal rhythm", .16f, 0, .2f, .6f, .05f, .10f, .5f, .5f, 320, 5200, .8f, .35f, .6f, .3f, .2f, -.1f, 1, 0 },
        { "Drop Tune Room", "Metal rhythm", .22f, 8, .32f, .72f, .08f, .12f, .4f, .45f, 420, 4600, 1, .45f, .45f, .35f, .35f, -.15f, .9f, 0 },
        { "Wall Of Amps", "Metal rhythm", .28f, 14, .5f, .8f, .12f, .16f, .55f, .5f, 280, 6000, 1.25f, .3f, .3f, .5f, .5f, 0, .8f, .1f },
        { "Screaming Lead", "Metal lead", .42f, 45, .5f, .75f, .22f, .22f, .6f, .6f, 260, 6500, 1.1f, .35f, .5f, .55f, .3f, .1f, 1, .05f },
        { "Legato Runs", "Metal lead", .38f, 70, .42f, .85f, .3f, .24f, .55f, .5f, 300, 5800, 1.2f, .5f, .35f, .45f, .45f, 0, 1.2f, 0 },
        { "Odd Meter", "Progressive", .34f, 30, .38f, .66f, .18f, .2f, .7f, .65f, 220, 7600, 1.05f, .25f, .55f, .4f, .6f, .1f, 1, 0 },
        { "Polyrhythm Glass", "Progressive", .5f, 55, .46f, .7f, .34f, .28f, .65f, .8f, 200, 9000, 1.3f, .4f, .4f, .65f, .55f, .25f, 1.4f, 0 },
        { "Slow Horizon", "Ambient", .8f, 60, .75f, .9f, .42f, .46f, .85f, .55f, 140, 6800, 1.3f, 0, .6f, .6f, .4f, 0, .6f, 0 },
        { "Night Drift", "Ambient", .74f, 35, .68f, .95f, .5f, .42f, .9f, .4f, 120, 5200, 1.2f, .1f, .75f, .45f, .65f, -.25f, .5f, 0 },
        { "Glass Sky", "Shimmer and air", .72f, 40, .62f, .82f, .36f, .38f, .7f, .85f, 240, 11000, 1.35f, 0, .65f, .52f, .2f, .35f, .8f, 0 },
        { "Low Halo", "Shimmer and air", .66f, 25, .7f, .88f, .3f, .36f, 1.0f, .6f, 130, 7500, 1.15f, .1f, .5f, .3f, .85f, .05f, .7f, 0 },
        { "Chime Clean", "Clean", .36f, 18, .4f, .74f, .24f, .24f, .8f, .75f, 160, 9500, 1.1f, 0, .4f, .4f, .3f, .15f, 1, 0 },
        { "Funk Snap", "Clean", .18f, 4, .22f, .58f, .1f, .16f, .6f, .7f, 260, 8800, .9f, .2f, .7f, .25f, .15f, .2f, 1.1f, 0 },
        { "Crescendo", "Post-rock", .7f, 80, .66f, .84f, .28f, .4f, .85f, .6f, 170, 7800, 1.25f, 0, .45f, .7f, .5f, .1f, .8f, .12f },
        { "Tremolo Pick Sea", "Post-rock", .6f, 28, .58f, .92f, .4f, .38f, .75f, .5f, 210, 6600, 1.35f, .15f, .3f, .6f, .7f, 0, 1.1f, .08f },
        { "Melted Tape", "Shoegaze", .56f, 10, .6f, .96f, .85f, .55f, .8f, .45f, 180, 5600, 1.4f, 0, .55f, .8f, .75f, -.1f, 1.6f, .45f },
        { "Fuzz Cathedral", "Shoegaze", .76f, 22, .82f, .9f, .6f, .52f, .9f, .5f, 200, 6200, 1.4f, 0, .7f, .75f, .6f, 0, 1.2f, .6f },
        { "Open Heavens", "Worship", .68f, 65, .64f, .86f, .32f, .36f, .8f, .7f, 190, 8600, 1.2f, .2f, .5f, .5f, .35f, .2f, .7f, 0 },
        { "Quiet Prayer", "Worship", .58f, 45, .52f, .8f, .26f, .32f, .9f, .5f, 150, 6400, 1.1f, .15f, .6f, .35f, .25f, -.1f, .6f, 0 },
        { "Ruined City", "Cinematic", .85f, 90, .9f, .7f, .2f, .5f, 1.2f, .4f, 90, 5000, 1.4f, 0, .8f, .7f, .5f, -.3f, .4f, .25f },
        { "Signal Lost", "Cinematic", .62f, 120, .56f, .5f, .7f, .48f, .6f, .9f, 340, 7200, 1.5f, 0, .2f, .85f, .9f, .2f, 2.4f, .5f },
        { "Mic In The Corner", "Studio", .2f, 2, .3f, .64f, .06f, .2f, .75f, .6f, 130, 8000, 1, 0, .4f, .6f, .4f, 0, 1, 0 },
        { "Mix Glue", "Studio", .3f, 12, .44f, .78f, .14f, .14f, .7f, .55f, 200, 7000, 1.05f, .1f, .5f, .4f, .3f, 0, .9f, 0 },
        { "Spotlight Solo", "Solo", .48f, 85, .5f, .8f, .2f, .26f, .65f, .6f, 240, 7400, 1.15f, .55f, .4f, .5f, .3f, .1f, .9f, 0 },
        { "Sixties Tank", "Vintage", .4f, 0, .45f, .6f, .16f, .34f, .7f, .55f, 170, 5400, .9f, 0, .5f, .5f, .5f, .05f, 1, .2f },
        { "Endless Descent", "Massive", 1.0f, 40, 1.0f, 1.0f, .55f, .62f, 1.1f, .5f, 100, 6000, 1.5f, 0, .9f, .85f, .55f, -.05f, .45f, .05f } };
    //                       crypt nave slab coil rise bloom mist choir halo tomb sever stones : shortest and longest decay that suits each engine
    static const float lo[] = { .25f, .9f, .6f, .8f, 1.5f, 1.4f, 3.0f, 1.6f, 1.8f, .8f, .3f, .3f }, hi[] = { 3.2f, 16, 9, 6, 18, 20, 30, 18, 24, 10, 4.5f, 2.5f };
    static const char* word[] = { "Crypt", "Nave", "Slab", "Coil", "Rise", "Bloom", "Mist", "Choir", "Halo", "Tomb", "Sever", "Stones" };
    // how far each engine leans away from the situation's own character settings
    static const float la[] = { 0, .1f, .05f, -.1f, -.15f, .02f, .06f, .04f, -.08f, .12f, .03f, .07f }, lb[] = { 0, .03f, -.25f, .05f, .1f, -.05f, .13f, .09f, .07f, -.07f, .15f, .02f }, lm[] = { 0, .01f, -.02f, .04f, .08f, .05f, .02f, .025f, .03f, .015f, .06f, .055f };
    static const std::vector<WakePreset> all = [] { std::vector<WakePreset> o; for (int e = 0; e < 12; ++e) for (auto& q : u)
    {
        auto c = [] (float x) { return clamp01 (x); }; const float dec = lo[e] * std::pow (hi[e] / lo[e], q.len); const float pre = e == 3 ? q.pre * .2f : e == 10 ? q.pre * .5f : q.pre;
        // wakeParams order: engine decay pre size diff mod mix low high lc hc width a b duck c tone rate drive
        o.push_back ({ juce::String (word[e]) + ": " + q.name, q.cat, e, { juce::String (word[e]) + ": " + q.name, { (float) e, dec, pre, q.size, q.diff, q.mod, c (q.mix + lm[e]), juce::jlimit (.25f, 2.0f, q.low), juce::jlimit (.1f, 1.5f, q.high), q.lc, q.hc, q.width, c (q.a + la[e]), c (q.b + lb[e]), q.duck, q.c, q.tone, q.rate, q.drive } } });
    } return o; }();
    return all;
}
} // namespace nk
