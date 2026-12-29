#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../NAMEngine/NamSlot.h"

namespace nk
{
using APVTS = juce::AudioProcessorValueTreeState;

/** Every automatable parameter. The enum order is the registration order. */
enum P : int
{
    pPower, pInput, pGate, pGateThr, pGateRel, pLevelMatch, pInMatch, pInterface, pInChannel,
    pMorph, pMode, pCurve,
    pGain, pBass, pMiddle, pTreble, pPresence, pResonance, pMaster, pLimit, pOutput,
    pOS, pQuality, pMulti,
    pCab, pAOn, pALevel, pAPan, pALow, pAHigh, pAAlign, pAPhase, pBOn, pBLevel, pBPan, pBLow, pBHigh, pBAlign, pBPhase, pBlend,
    pLvOn, pLvMode, pLvGain, pLvRed, pLvHf, pLvMix, pLvPos,
    pEqOn, pEqFine, pEq10, pEq31 = pEq10 + 10,
    pDlOn = pEq31 + 31, pDlMode, pDlTime, pDlNote, pDlSync, pDlFb, pDlDiff, pDlMix, pDlLow, pDlHigh, pDlMod, pDlRate, pDlDuck, pDlPing,
    pGwOn, pGwEngine, pGwDecay, pGwPre, pGwSize, pGwDiff, pGwMod, pGwMix, pGwLow, pGwHigh, pGwLc, pGwHc, pGwWidth, pGwA, pGwB, pGwDuck, pGwFreeze, pGwInf, pGwC, pGwTone, pGwRate, pGwDrive, pGwTails, pGwKill,
    pTiOn, pTiFreq, pTiBoost, pOdOn, pOdDrive, pOdTone, pOdLevel, pPhOn, pPhRate, pPhDepth, pPhRes, pChOn, pChRate, pChDepth, pChMix,
    pSlot0, kSlotParams = 14, pPed0 = pSlot0 + kSlotParams * kNumSlots, kPedals = 4, kPedParams = 14, pCount = pPed0 + kPedals * kPedParams
};
enum SlotP { sLevel, sIr, sMute, sSolo, sOn, sMix, sCtl0 };
enum PedP { eOn, eMorph, eGain, eTone, eLevel, eMix, eCtl0 };
constexpr int pedParam (int ped, int k) { return pPed0 + ped * kPedParams + k; }
constexpr int slotParam (int slot, int k) { return pSlot0 + slot * kSlotParams + k; }

inline const juce::StringArray kNotes { "1/1", "1/2D", "1/2", "1/2T", "1/4D", "1/4", "1/4T", "1/8D", "1/8", "1/8T", "1/16D", "1/16", "1/16T" };
inline float noteBeats (int i) { static const float b[] = { 4, 3, 2, 4.0f / 3, 1.5f, 1, 2.0f / 3, .75f, .5f, 1.0f / 3, .375f, .25f, 1.0f / 6 }; return b[juce::jlimit (0, 12, i)]; }

class ParamBank
{
public:
    explicit ParamBank (juce::AudioProcessor& p) : state (p, nullptr, "NAMKNOBPROX", layout())
    {
        for (int i = 0; i < pCount; ++i)
        {
            par[(size_t) i] = state.getParameter (ids()[i]); raw[(size_t) i] = state.getRawParameterValue (ids()[i]);
            jassert (par[(size_t) i] != nullptr);
            over[(size_t) i] = -1.0f;
        }
    }
    static juce::StringArray& ids() { static juce::StringArray s; return s; }

    /** The value in use now: the knob itself, or whatever an assignment is driving it to. */
    float operator() (int i) const
    {
        const float o = over[(size_t) i].load (std::memory_order_relaxed);
        return o < 0 ? raw[(size_t) i]->load (std::memory_order_relaxed) : par[(size_t) i]->convertFrom0to1 (o);
    }
    bool on (int i) const { return (*this) (i) > 0.5f; }
    float norm (int i) const { const float o = over[(size_t) i].load(); return o < 0 ? par[(size_t) i]->convertTo0to1 (raw[(size_t) i]->load()) : o; }
    bool overridden (int i) const { return over[(size_t) i].load() >= 0; }

    APVTS state;
    std::array<juce::RangedAudioParameter*, pCount> par {};
    std::array<std::atomic<float>*, pCount> raw {};
    std::array<std::atomic<float>, pCount> over {};

private:
    static APVTS::ParameterLayout layout()
    {
        APVTS::ParameterLayout L; juce::StringArray id;
        using R = juce::NormalisableRange<float>;
        auto add = [&] (int e, const char* i, const juce::String& n, R r, float d, std::function<juce::String (float, int)> txt)
        {
            jassert (id.size() == e); juce::ignoreUnused (e); id.add (i);
            L.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { i, 1 }, n, r, d, juce::AudioParameterFloatAttributes().withStringFromValueFunction (std::move (txt))));
        };
        auto tog = [&] (int e, const juce::String& i, const juce::String& n, bool d) { jassert (id.size() == e); juce::ignoreUnused (e); id.add (i); L.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { i, 1 }, n, d)); };
        auto cho = [&] (int e, const char* i, const juce::String& n, juce::StringArray c, int d) { jassert (id.size() == e); juce::ignoreUnused (e); id.add (i); L.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { i, 1 }, n, c, d)); };
        auto u = [] (const char* unit, int dec) { return [unit = juce::String (unit), dec] (float v, int) { return juce::String (v, dec) + unit; }; };
        auto pct = [] (float v, int) { return juce::String (juce::roundToInt (v * 100)) + " %"; };
        auto hz = [] (float v, int) { return v >= 1000 ? juce::String (v / 1000, v >= 10000 ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; };
        auto ms = [] (float v, int) { return v >= 1000 ? juce::String (v / 1000, 2) + " s" : juce::String (v, v < 10 ? 2 : 0) + " ms"; };
        auto sk = [] (float a, float b, float mid) { R r (a, b); r.setSkewForCentre (mid); return r; };
        const R ten (0, 10), one (0, 1);

        tog (pPower, "power", "Power", true);
        add (pInput, "input", "Input", R (-24, 24), 0, u (" dB", 1));
        tog (pGate, "gate", "Gate", false);
        add (pGateThr, "gate_thresh", "Gate Threshold", R (-80, -10), -52, u (" dB", 1));
        add (pGateRel, "gate_release", "Gate Release", sk (10, 1000, 120), 90, ms);
        tog (pLevelMatch, "level_match", "Capture Level Match", true);
        tog (pInMatch, "input_match", "Input Level Match", false);
        add (pInterface, "interface_dbu", "Interface Input Level", R (0, 30, 0.1f), 12, u (" dBu", 1));
        cho (pInChannel, "input_channel", "Input Channel", { "Left", "Right", "Left + Right" }, 0);
        add (pMorph, "morph", "NAM VFX Morph", R (1, 10), 1, u ("", 2));
        cho (pMode, "mode", "Profile Mode", { "Morph", "Layer" }, 0);
        cho (pCurve, "curve", "Morph Curve", { "Linear", "Smooth", "Hold", "Switch" }, 1);
        add (pGain, "gain", "Gain", ten, 5, u ("", 1));
        add (pBass, "bass", "Bass", ten, 5, u ("", 1));
        add (pMiddle, "middle", "Middle", ten, 5, u ("", 1));
        add (pTreble, "treble", "Treble", ten, 5, u ("", 1));
        add (pPresence, "presence", "Presence", ten, 5, u ("", 1));
        add (pResonance, "resonance", "Resonance", ten, 5, u ("", 1));
        add (pMaster, "master", "Master", ten, 6, u ("", 1));
        tog (pLimit, "limit", "Limiter", true);
        add (pOutput, "output", "Output", R (-36, 12), 0, u (" dB", 1));
        cho (pOS, "os", "Pedal Oversampling", { "Off", "2x", "4x" }, 1);
        cho (pQuality, "quality", "Model Quality", { "Full", "Lite" }, 0);
        cho (pMulti, "performance", "Engine Mode", { "Efficient", "Multi-core", "Keep all warm" }, 1);
        tog (pCab, "cab", "Cab", true);
        const char* side[] = { "ir_a", "ir_b" };
        for (int s = 0; s < 2; ++s)
        {
            const juce::String n = s ? "IR B " : "IR A "; const int b = s ? pBOn : pAOn; const juce::String i (side[s]);
            tog (b, i + "_on", n + "On", true);
            add (b + 1, (i + "_level").toRawUTF8(), n + "Level", R (-30, 12), 0, u (" dB", 1));
            add (b + 2, (i + "_pan").toRawUTF8(), n + "Pan", R (-1, 1), 0, [] (float v, int) { const int k = juce::roundToInt (v * 100); return k == 0 ? juce::String ("C") : juce::String (std::abs (k)) + (k < 0 ? " L" : " R"); });
            add (b + 3, (i + "_low").toRawUTF8(), n + "Low Cut", sk (20, 500, 100), 20, hz);
            add (b + 4, (i + "_high").toRawUTF8(), n + "High Cut", sk (2000, 20000, 7000), 20000, hz);
            add (b + 5, (i + "_align").toRawUTF8(), n + "Align", R (0, 5), 0, ms);
            tog (b + 6, i + "_phase", n + "Phase Invert", false);
        }
        add (pBlend, "ir_blend", "IR Blend", one, .5f, [] (float v, int) { return "A " + juce::String (juce::roundToInt ((1 - v) * 100)) + " / B " + juce::String (juce::roundToInt (v * 100)); });
        tog (pLvOn, "lev_on", "Leveler On", false);
        cho (pLvMode, "lev_mode", "Leveler Mode", { "Compress", "Limit" }, 0);
        add (pLvGain, "lev_gain", "Leveler Gain", R (0, 24), 3, u (" dB", 1));
        add (pLvRed, "lev_reduction", "Leveler Peak Reduction", one, .4f, pct);
        add (pLvHf, "lev_hf", "Leveler HF Emphasis", one, 0, pct);
        add (pLvMix, "lev_mix", "Leveler Mix", one, 1, pct);
        cho (pLvPos, "lev_pos", "Leveler Position", { "Pre amp", "Post cab", "End" }, 1);
        tog (pEqOn, "eq_on", "EQ On", false);
        cho (pEqFine, "eq_bands", "EQ Bands", { "10", "31" }, 0);
        for (int f = 0; f < 2; ++f)
            for (int k = 0; k < (f ? 31 : 10); ++k)
            {
                const int fr = juce::roundToInt (1000 * std::pow (2.0, f ? (k - 17) / 3.0 : k - 5.0));
                add ((f ? pEq31 : pEq10) + k, (juce::String (f ? "eq31_" : "eq10_") + juce::String (k)).toRawUTF8(), juce::String (f ? "EQ31 " : "EQ10 ") + juce::String (fr) + " Hz", R (-12, 12), 0, u (" dB", 1));
            }
        tog (pDlOn, "dly_on", "Delay On", false);
        cho (pDlMode, "dly_mode", "Delay Mode", { "Digital", "Tape", "Analog", "Mod", "Reverse", "Dual" }, 0);
        add (pDlTime, "dly_time", "Delay Time", sk (20, 2000, 400), 400, ms);
        cho (pDlNote, "dly_note", "Delay Note", kNotes, 7);
        tog (pDlSync, "dly_sync", "Delay Sync", false);
        add (pDlFb, "dly_feedback", "Delay Feedback", R (0, 1.05f), .35f, pct);
        add (pDlDiff, "dly_diffusion", "Delay Diffusion", one, 0, pct);
        add (pDlMix, "dly_mix", "Delay Mix", one, .25f, pct);
        add (pDlLow, "dly_low", "Delay Low Cut", sk (20, 1000, 180), 140, hz);
        add (pDlHigh, "dly_high", "Delay High Cut", sk (1000, 18000, 5500), 6500, hz);
        add (pDlMod, "dly_mod", "Delay Mod", one, .15f, pct);
        add (pDlRate, "dly_rate", "Delay Rate", sk (.05f, 8, 1), .6f, u (" Hz", 2));
        add (pDlDuck, "dly_duck", "Delay Duck", one, 0, pct);
        tog (pDlPing, "dly_pingpong", "Delay Ping-Pong", false);
        tog (pGwOn, "gw_on", "Gravewake On", false);
        cho (pGwEngine, "gw_engine", "Gravewake Engine", { "Crypt", "Nave", "Slab", "Coil", "Rise", "Bloom", "Mist", "Choir", "Halo", "Tomb Echo", "Sever", "Stones" }, 1);
        add (pGwDecay, "gw_decay", "Gravewake Decay", sk (.2f, 30, 3.5f), 2.8f, u (" s", 2));
        add (pGwPre, "gw_predelay", "Gravewake Pre-Delay", sk (0, 500, 70), 20, ms);
        add (pGwSize, "gw_size", "Gravewake Size", one, .5f, pct);
        add (pGwDiff, "gw_diffusion", "Gravewake Diffusion", one, .7f, pct);
        add (pGwMod, "gw_mod", "Gravewake Mod", one, .3f, pct);
        add (pGwMix, "gw_mix", "Gravewake Mix", one, .3f, pct);
        add (pGwLow, "gw_low_decay", "Gravewake Low Decay", sk (.25f, 2, 1), 1, u ("x", 2));
        add (pGwHigh, "gw_high_decay", "Gravewake High Decay", sk (.1f, 1.5f, .5f), .5f, u ("x", 2));
        add (pGwLc, "gw_low_cut", "Gravewake Low Cut", sk (20, 1000, 180), 110, hz);
        add (pGwHc, "gw_high_cut", "Gravewake High Cut", sk (1000, 18000, 6000), 8500, hz);
        add (pGwWidth, "gw_width", "Gravewake Width", R (0, 1.5f), 1, pct);
        add (pGwA, "gw_char_a", "Gravewake Character A", one, .5f, pct);
        add (pGwB, "gw_char_b", "Gravewake Character B", one, .5f, pct);
        add (pGwDuck, "gw_duck", "Gravewake Duck", one, 0, pct);
        tog (pGwFreeze, "gw_freeze", "Gravewake Freeze", false);
        tog (pGwInf, "gw_infinite", "Gravewake Infinite", false);
        add (pGwC, "gw_char_c", "Gravewake Character C", one, .3f, pct);
        add (pGwTone, "gw_tone", "Gravewake Tone", R (-1, 1), 0, pct);
        add (pGwRate, "gw_mod_rate", "Gravewake Mod Rate", sk (.1f, 5, 1), 1, u ("x", 2));
        add (pGwDrive, "gw_drive", "Gravewake Drive", one, 0, pct);
        tog (pGwTails, "gw_tails", "Gravewake Tails", true);
        tog (pGwKill, "gw_kill_dry", "Gravewake Kill Dry", false);
        tog (pTiOn, "tight_on", "Tight On", false);
        add (pTiFreq, "tight_freq", "Tight Frequency", sk (40, 800, 180), 160, hz);
        add (pTiBoost, "tight_boost", "Tight Boost", R (-6, 24), 6, u (" dB", 1));
        tog (pOdOn, "od_on", "Overdrive On", false);
        add (pOdDrive, "od_drive", "Overdrive Drive", one, .2f, pct);
        add (pOdTone, "od_tone", "Overdrive Tone", one, .55f, pct);
        add (pOdLevel, "od_level", "Overdrive Level", R (-24, 18), 0, u (" dB", 1));
        tog (pPhOn, "ph_on", "Phaser On", false);
        add (pPhRate, "ph_rate", "Phaser Rate", sk (.03f, 8, .7f), .4f, u (" Hz", 2));
        add (pPhDepth, "ph_depth", "Phaser Depth", one, .7f, pct);
        add (pPhRes, "ph_res", "Phaser Resonance", one, .3f, pct);
        tog (pChOn, "ch_on", "Chorus On", false);
        add (pChRate, "ch_rate", "Chorus Rate", sk (.05f, 6, .8f), .55f, u (" Hz", 2));
        add (pChDepth, "ch_depth", "Chorus Depth", one, .5f, pct);
        add (pChMix, "ch_mix", "Chorus Mix", one, .5f, pct);
        for (int s = 0; s < kNumSlots; ++s)
        {
            const juce::String i = "slot" + juce::String (s + 1) + "_", n = "Slot " + juce::String (s + 1) + " "; const int b = slotParam (s, 0);
            add (b + sLevel, (i + "level").toRawUTF8(), n + "Level", R (-24, 12), 0, u (" dB", 1));
            tog (b + sIr, i + "ir", n + "Cab IR", true);
            tog (b + sMute, i + "mute", n + "Mute", false);
            tog (b + sSolo, i + "solo", n + "Solo", false);
            tog (b + sOn, i + "on", n + "Active", true);
            add (b + sMix, (i + "mix").toRawUTF8(), n + "Layer Amount", one, 1, pct);
            for (int c = 0; c < kMaxCtl; ++c) add (b + sCtl0 + c, (i + "ctl" + juce::String (c + 1)).toRawUTF8(), n + "Model Control " + juce::String (c + 1), one, .5f, pct);
        }
        for (int s = 0; s < kPedals; ++s)
        {
            const juce::String i = "nampedal" + juce::String (s + 1) + "_", n = "NAM Pedal " + juce::String (s + 1) + " "; const int b = pedParam (s, 0);
            tog (b + eOn, i + "on", n + "On", false);
            add (b + eMorph, (i + "morph").toRawUTF8(), n + "Morph", R (1, 10), 1, u ("", 2));
            add (b + eGain, (i + "gain").toRawUTF8(), n + "Input", R (-24, 24), 0, u (" dB", 1));
            add (b + eTone, (i + "tone").toRawUTF8(), n + "Tone", R (-1, 1), 0, pct);
            add (b + eLevel, (i + "level").toRawUTF8(), n + "Level", R (-24, 24), 0, u (" dB", 1));
            add (b + eMix, (i + "blend").toRawUTF8(), n + "Blend", one, 1, pct);
            for (int c = 0; c < kMaxCtl; ++c) add (b + eCtl0 + c, (i + "ctl" + juce::String (c + 1)).toRawUTF8(), n + "Model Control " + juce::String (c + 1), one, .5f, pct);
        }
        jassert (id.size() == pCount);
        if (ids().isEmpty()) ids() = id;
        return L;
    }
};
} // namespace nk
