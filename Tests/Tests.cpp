// Test runner. NkTests [--shots DIR] : with --shots it renders the interface to PNG files instead.
#include "../Source/GUI/Editor.h"
#include "../Source/Plugin/WakePresets.h"
#include <NAM/get_dsp.h>
#include <NAM/parametric_control.h>
#include <iostream>
#include <set>
#include <new>

static thread_local bool gWatch = false;
static thread_local int gAllocs = 0;
void* operator new (std::size_t n) { if (gWatch) ++gAllocs; if (auto* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { if (gWatch && p) ++gAllocs; std::free (p); }
void operator delete (void* p, std::size_t) noexcept { if (gWatch && p) ++gAllocs; std::free (p); }

using namespace nk;
static int fails = 0, passes = 0;
static void check (bool ok, const juce::String& what, const juce::String& note = {}) { (ok ? passes : fails)++; std::cout << (ok ? "  pass  " : "  FAIL  ") << what << (note.isEmpty() ? "" : "   [" + note + "]") << std::endl; }
static void group (const char* s) { std::cout << "\n" << s << std::endl; }
static juce::File fx (const juce::String& n) { return juce::File (NK_FIXTURES).getChildFile (n); }
static juce::File tmp() { static auto d = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("nktests"); d.createDirectory(); return d; }
static void pump (Processor& p) { for (int i = 0; i < 6000; ++i) { juce::MessageManager::getInstance()->runDispatchLoopUntil (5); if (! p.anyLoading() && i > 4) break; } }
static void set (Processor& p, int i, float v) { p.params.par[(size_t) i]->setValueNotifyingHost (p.params.par[(size_t) i]->convertTo0to1 (v)); }
using Buf = juce::AudioBuffer<float>;
static Buf render (Processor& p, const std::vector<float>& in, int block = 256, std::function<void (int)> each = {})
{
    Buf out (2, (int) in.size()); juce::MidiBuffer m; Buf b (2, block);
    for (int i = 0; i < (int) in.size(); i += block) { const int n = std::min (block, (int) in.size() - i); if (each) each (i); Buf s (b.getArrayOfWritePointers(), 2, n); s.clear(); s.copyFrom (0, 0, in.data() + i, n); gWatch = true; p.processBlock (s, m); gWatch = false; for (int c = 0; c < 2; ++c) out.copyFrom (c, i, s, c, 0, n); }
    return out;
}
static std::vector<float> sine (double sr, double f, double sec, float a = .2f) { std::vector<float> x ((size_t) (sr * sec)); for (size_t i = 0; i < x.size(); ++i) x[i] = a * (float) std::sin (2 * juce::MathConstants<double>::pi * f * (double) i / sr); return x; }
static float rms (const Buf& b, int ch, int from, int n) { return b.getRMSLevel (ch, from, n); }
static juce::File linear (const juce::String& name, std::vector<float> w, double rate = 48000)
{
    nlohmann::json j { { "version", "0.5.4" }, { "architecture", "Linear" }, { "metadata", nlohmann::json::object() }, { "config", { { "receptive_field", w.size() }, { "bias", false } } }, { "weights", w }, { "sample_rate", rate } };
    auto f = tmp().getChildFile (name + ".nam"); f.replaceWithText (j.dump()); return f;
}
static void neutral (Processor& p) { set (p, pLevelMatch, 0); set (p, pLimit, 0); set (p, pCab, 0); }

//==============================================================================
static void reference()
{
    group ("Neural engine against published PyTorch reference audio");
    for (auto name : { "hyperwavenet", "concat_wavenet" })
    {
        auto g = nlohmann::json::parse (fx (juce::String (name) + "_golden.json").loadFileAsString().toStdString()); auto m = nam::get_dsp (std::filesystem::path (fx (juce::String (name) + ".nam").getFullPathName().toStdString()));
        auto* pc = dynamic_cast<nam::IParametricControl*> (m.get()); check (pc != nullptr, juce::String (name) + " exposes its own parameters", pc ? juce::String ((int) pc->GetParamSpecs().size()) + " controls, first is " + pc->GetParamSpecs()[0].name : juce::String()); if (! pc) continue;
        auto in = g["input"].get<std::vector<float>>(); float worst = 0; int n = 0; std::vector<std::vector<float>> outs;
        for (auto& [key, s] : g["settings"].items())
        {
            auto p = s["params"].get<std::vector<float>>(); auto ref = s["output"].get<std::vector<float>>(); pc->SetParams (p); m->Reset (48000, (int) in.size()); std::vector<float> o (in.size()); float *a = in.data(), *b = o.data(); m->process (&a, &b, (int) in.size());
            for (size_t i = 0; i < o.size(); ++i) worst = std::max (worst, std::abs (o[i] - ref[i])); outs.push_back (o); ++n;
        }
        check (worst < 1.0e-5f && n > 1, juce::String (name) + " matches PyTorch at " + juce::String (n) + " knob settings", "largest difference " + juce::String (worst, 9)); float d = 0; for (size_t i = 0; i < outs[0].size(); ++i) d = std::max (d, std::abs (outs[0][i] - outs[1][i])); check (d > 1.0e-4f, juce::String (name) + " output really changes with its knobs");
    }
    // ConcatLSTM: the same weights run as an ordinary LSTM whose extra inputs are fed the encoded knob values.
    const int H = 6, C = 1 + 1; juce::Random r (7); std::vector<float> w; const int nw = 4 * H * (C + H) + 4 * H + 2 * H + H + 1; for (int i = 0; i < nw; ++i) w.push_back (r.nextFloat() * .8f - .4f);
    nlohmann::json par = nlohmann::json::array ({ { { "name", "Gain" }, { "min", 0.0 }, { "max", 10.0 }, { "default", 5.0 }, { "type", "continuous" } } });
    nlohmann::json cj { { "version", "1.0.0" }, { "architecture", "ConcatLSTM" }, { "metadata", nlohmann::json::object() }, { "config", { { "hidden_size", H }, { "num_layers", 1 }, { "train_burn_in", 4096 }, { "train_truncate", 512 }, { "params", par } } }, { "weights", w }, { "sample_rate", 48000 } };
    auto cm = nam::get_dsp (cj); auto* pc = dynamic_cast<nam::IParametricControl*> (cm.get()); const float gain = 8; pc->SetParams (std::array<float, 1> { gain }); cm->SetPrewarmOnReset (false); cm->Reset (48000, 512);
    std::vector<float> x (512), y (512); for (auto& v : x) v = r.nextFloat() - .5f; float *a = x.data(), *b = y.data(); cm->process (&a, &b, 512);
    // written out by hand from the equations
    std::vector<double> h ((size_t) H), c ((size_t) H); const int I = C + H; const float *W = w.data(), *B = W + 4 * H * I, *h0 = B + 4 * H, *c0 = h0 + H, *hw = c0 + H; for (int i = 0; i < H; ++i) { h[(size_t) i] = h0[i]; c[(size_t) i] = c0[i]; }
    auto sg = [] (double q) { return 1 / (1 + std::exp (-q)); }; double worst[2] = { 0, 0 };
    for (int enc = 0; enc < 2; ++enc) { auto hh = h, cc = c; const double knob = enc ? gain / 10.0 : (gain - 5.0) / 5.0; for (int t = 0; t < 512; ++t) { std::vector<double> z ((size_t) (4 * H)); for (int i = 0; i < 4 * H; ++i) { double s = B[i] + W[i * I] * x[(size_t) t] + W[i * I + 1] * knob; for (int k = 0; k < H; ++k) s += W[i * I + C + k] * hh[(size_t) k]; z[(size_t) i] = s; } double o = hw[H]; for (int i = 0; i < H; ++i) { const auto u = (size_t) i; cc[u] = sg (z[(size_t) (H + i)]) * cc[u] + sg (z[u]) * std::tanh (z[(size_t) (2 * H + i)]); hh[u] = sg (z[(size_t) (3 * H + i)]) * std::tanh (cc[u]); o += hw[i] * hh[u]; } worst[enc] = std::max (worst[enc], std::abs (o - y[(size_t) t])); } }
    check (std::min (worst[0], worst[1]) < 2.0e-3, "ConcatLSTM matches the LSTM equations worked out independently", "largest difference " + juce::String (std::min (worst[0], worst[1]), 7));
}

static void loading()
{
    group ("Loading captures"); Processor p; p.prepareToPlay (48000, 256);
    const char* f[] = { "A2.nam", "wavenet_a1_standard.nam", "lstm.nam", "wavenet.nam", "hyper_a2_full.nam", "hyperwavenet.nam", "concat_wavenet.nam", "baked_lead.nam", "baked_nominal.nam", "A2.nam" };
    for (int i = 0; i < 10; ++i) p.loadCapture (i, fx (f[i])); pump (p);
    for (int i = 0; i < 10; ++i) { auto n = p.amp.info (i); check (p.amp.isLoaded (i), "slot " + juce::String (i + 1) + ": " + f[i], n.ok ? n.architecture + " " + n.version + ", " + juce::String (n.modelRate / 1000) + " kHz, " + juce::String ((int) n.controls.size()) + " controls, drive " + juce::String (n.drive, 2) + (n.hasCab ? ", cab" : ", direct") : n.error); }
    { auto n = p.amp.info (4); check (n.controls.size() == 2 && n.controls[0].name == "Gain" && n.mainMap[mkGain] == 0, "a parametric Gain control is linked to the main GAIN knob"); }
    auto x = sine (48000, 110, .6); set (p, pLimit, 0);
    for (int i = 0; i < 10; ++i) { set (p, pMorph, (float) i + 1); auto o = render (p, x); check (std::isfinite (o.getMagnitude (0, o.getNumSamples())) && rms (o, 0, 20000, 8000) > 1e-4f, "slot " + juce::String (i + 1) + " makes sound", juce::String (toDb (rms (o, 0, 20000, 8000)), 1) + " dB"); }
    set (p, pMode, 1); set (p, pMulti, 0); render (p, x); auto a = render (p, x); check (p.amp.modelsRunning() == 10, "all ten captures run together in Layer mode"); set (p, pMulti, 1); auto b = render (p, x); check (std::abs (rms (a, 0, 20000, 8000) / rms (b, 0, 20000, 8000) - 1) < .02f, "multi-core gives the same result as one core", juce::String (rms (a, 0, 20000, 8000), 5) + " / " + juce::String (rms (b, 0, 20000, 8000), 5));
    auto bad = tmp().getChildFile ("bad.nam"); bad.replaceWithText ("{ not json"); p.loadCapture (0, bad); pump (p); check (! p.amp.isLoaded (0) && p.amp.info (0).error.isNotEmpty(), "a damaged file is refused with a message", p.amp.info (0).error);
    bad.replaceWithText ("{\"version\":\"0.5.4\",\"architecture\":\"MysteryNet\",\"config\":{},\"weights\":[],\"sample_rate\":48000}"); p.loadCapture (0, bad); pump (p); check (! p.amp.isLoaded (0) && p.amp.info (0).error.isNotEmpty(), "an unknown architecture is named, not played", p.amp.info (0).error);
}

/** The same amp with a known amount of gain in front and an unrelated output level behind it. */
static juce::File boosted (const juce::File& dir, const juce::String& name, const char* base, float gainDb, float outDb)
{
    auto lin = [] (float g) { return nlohmann::json { { "version", "0.5.4" }, { "architecture", "Linear" }, { "metadata", nlohmann::json::object() }, { "config", { { "receptive_field", 1 }, { "bias", false } } }, { "weights", { g } }, { "sample_rate", 48000 } }; };
    auto amp = nlohmann::json::parse (fx (base).loadFileAsString().toStdString()); nlohmann::json j { { "version", "0.7.0" }, { "architecture", "Sequential" }, { "metadata", nlohmann::json::object() }, { "config", { { "models", { lin (db (gainDb)), amp, lin (db (outDb)) } } } }, { "weights", nlohmann::json::array() }, { "sample_rate", 48000 } };
    dir.createDirectory(); auto f = dir.getChildFile (name + ".nam"); f.replaceWithText (j.dump()); return f;
}
static void batch()
{
    group ("Load 10 NAMs, sorted by gain"); const int order[] = { 6, 2, 9, 0, 4, 7, 1, 8, 3, 5 }; const float trim[] = { 9, -12, 3, -6, 12, 0, -9, 6, -3, -15 };
    for (auto base : { "wavenet_a1_standard.nam", "A2.nam", "baked_lead.nam" })
    {
        auto dir = tmp().getChildFile (juce::String ("set_") + base); juce::StringArray l; for (int k = 0; k < 10; ++k) l.add (boosted (dir, juce::String::charToString ((juce::juce_wchar) ('a' + k)) + " step " + juce::String (order[k]), base, (juce::String (base).startsWith ("wavenet_a1") ? -45.0f : -30.0f) + 5 * (float) order[k], trim[k])   // never hotter than a captured amp could have seen
           .getFullPathName());
        Processor p; p.prepareToPlay (48000, 256); p.loadAll (l); pump (p); juce::String got, db2; bool ok = true; for (int s = 0; s < 10; ++s) { const auto i = p.amp.info (s); ok &= p.amp.isLoaded (s) && i.name.endsWith ("step " + juce::String (s)); got << i.name.getLastCharacter() << " "; db2 << juce::String (i.gainDb, 1) << " "; } check (ok, juce::String ("ten shuffled captures land low to high: ") + base, "order " + got + "  gain dB " + db2);
        if (juce::String (base) != "A2.nam") continue;
        auto x = sine (48000, 110, .4); set (p, pLimit, 0); for (int s : { 0, 9 }) { set (p, pMorph, (float) s + 1); render (p, x); check (rms (render (p, x), 0, 9600, 9600) > 1e-3f, "slot " + juce::String (s + 1) + " plays after a batch load"); }
        { p.loadCapture (4, fx ("hyper_a2_full.nam")); pump (p); const float was = p.params (pGain); p.loadAll (l); pump (p); check (was < 3 && std::abs (p.params (pGain) - 5) < .01f, "GAIN goes back to neutral when a parametric capture is replaced", juce::String (was, 1) + " to " + juce::String (p.params (pGain), 1)); }
        set (p, slotParam (3, sMute), 1); juce::StringArray four; for (int k = 0; k < 4; ++k) four.add (l[k]); four.add (tmp().getChildFile ("missing one.nam").getFullPathName()); p.loadAll (four); check (p.amp.isLoaded (5), "the old set keeps playing while the new one is measured"); pump (p);
        juce::String at; for (int s = 0; s < 10; ++s) if (p.amp.isLoaded (s)) at << (s + 1) << " "; check (at == "1 4 7 10 " && p.amp.info (0).name.endsWith ("0") && p.amp.info (9).name.endsWith ("9"), "four captures spread across the whole knob", "slots " + at); check (p.batchNote.contains ("1 failed"), "a bad file is reported, the rest still load", p.batchNote); check (! p.params.on (slotParam (3, sMute)), "slot settings from the old set are cleared");
        p.loadAll ({ dir.getFullPathName() }); pump (p); check (p.amp.isLoaded (4) && p.amp.info (4).name.endsWith ("4"), "a dropped folder works"); juce::MemoryBlock st; p.getStateInformation (st); p.loadAll (four); p.setStateInformation (st.getData(), (int) st.getSize()); pump (p); juce::MessageManager::getInstance()->runDispatchLoopUntil (1500); check (p.amp.isLoaded (4) && p.amp.info (4).name.endsWith ("4"), "opening a session cancels a batch in progress");
    }
}

static double kLoud (const Buf& b, double sr, int from) { double s = 0; for (int c = 0; c < 2; ++c) { Biquad h, k; h.highpass (sr, 38, .5); k.highshelf (sr, 1500, 4); for (int i = 0; i < b.getNumSamples(); ++i) { const double y = k (h (b.getSample (c, i))); if (i >= from) s += y * y; } } return 10 * std::log10 (s + 1e-15); }
static void volumes()
{
    group ("MATCH VOLUMES"); auto dir = tmp().getChildFile ("vol"); Processor p; p.prepareToPlay (48000, 256); set (p, pLimit, 0);
    const char* base[] = { "A2.nam", "wavenet_a1_standard.nam", "A2.nam", "wavenet_a1_standard.nam", "A2.nam", "hyper_a2_full.nam" }; const float g[] = { -28, -38, -10, -20, 6, 0 }, o[] = { 12, -20, -6, 9, 3, 0 };
    for (int i = 0; i < 6; ++i) p.loadCapture (i, i == 5 ? fx (base[i]) : boosted (dir, "v" + juce::String (i), base[i], g[i], o[i])); pump (p); for (int i = 0; i < 6; ++i) { set (p, slotParam (i, sLevel), (float) ((i * 7) % 13) - 6); set (p, slotParam (i, sIr), i % 2 ? 0.0f : 1.0f); } set (p, pBass, 7); set (p, pTreble, 3.5f); set (p, pGain, 6.5f); set (p, pAHigh, 7000);
    const auto ph = guitarPhrase (48000); std::vector<float> x (24000, 0.0f); x.insert (x.end(), ph.begin(), ph.end()); auto spread = [&] (juce::String& t) { double lo = 1e9, hi = -1e9; t = {}; for (int i = 0; i < 6; ++i) { set (p, pMorph, (float) i + 1); render (p, std::vector<float> (24000)); const double l = kLoud (render (p, x), 48000, 24000); lo = std::min (lo, l); hi = std::max (hi, l); t << juce::String (l, 1) << " "; } return hi - lo; };
    juce::Thread::sleep (300); juce::String a, b; const double before = spread (a); p.matchVolumes(); pump (p); const double after = spread (b); check (after < .7, "six very different captures end up equally loud, through cab, tone and gain", "spread " + juce::String (before, 1) + " dB before, " + juce::String (after, 2) + " dB after (" + b.trim() + ")"); if (after >= .7) { juce::String q; for (int i = 0; i < 6; ++i) q << juce::String (p.params (slotParam (i, sLevel)), 1) << (p.params.on (slotParam (i, sIr)) ? "ir " : " "); std::cout << "        levels " << q << std::endl; }
    check (p.batchNote.contains ("6 captures"), "it says what it did", p.batchNote); Processor e; e.prepareToPlay (48000, 256); e.matchVolumes(); check (e.batchNote.contains ("Load captures first"), "with nothing loaded it says so");
}

static void namPedals()
{
    group ("NAM pedals"); auto dir = tmp().getChildFile ("ped"); const int order[] = { 6, 2, 9, 0, 4, 7, 1, 8, 3, 5 }; Processor p; p.prepareToPlay (48000, 256); neutral (p); const auto x = sine (48000, 220, .5); const auto bare = render (p, x);
    juce::StringArray l; for (int k = 0; k < 10; ++k) l.add (boosted (dir, juce::String::charToString ((juce::juce_wchar) ('a' + k)) + " step " + juce::String (order[k]), "A2.nam", -30.0f + 5 * (float) order[k], (float) (order[k] * 3 % 11) - 5).getFullPathName());
    for (int q = 0; q < kPedals; ++q) p.loadPedal (q, l); pump (p); bool ok = true; for (int q = 0; q < kPedals; ++q) for (int s = 0; s < 10; ++s) ok &= p.peds[(size_t) q].amp.isLoaded (s) && p.peds[(size_t) q].amp.info (s).name.endsWith ("step " + juce::String (s)); check (ok, "all four pedals hold ten captures, lowest to highest gain"); check (p.params.on (pedParam (0, eOn)), "a pedal switches on when you load it");
    for (int q = 1; q < 4; ++q) set (p, pedParam (q, eOn), 0); render (p, x); render (p, x); check (p.peds[0].amp.modelsRunning() == 1 && p.peds[1].amp.modelsRunning() == 0, "a pedal that is off uses no CPU");
    const auto ph = guitarPhrase (48000); const double in = kLoud (render (p, ph), 48000, 0); juce::ignoreUnused (in); float lo = 1e9f, hi = 0; for (float m : { 1.f, 4.f, 7.f, 10.f }) { set (p, pedParam (0, eMorph), m); render (p, ph); const float v = render (p, ph).getRMSLevel (0, 0, (int) ph.size()); lo = std::min (lo, v); hi = std::max (hi, v); } double e = 0; for (auto v : ph) e += v * v; const float dry = (float) std::sqrt (e / (double) ph.size()); check (toDb (hi / lo) < 4 && std::abs (toDb (hi / dry)) < 6, "every capture sits near unity volume", juce::String (toDb (lo / dry), 1) + " to " + juce::String (toDb (hi / dry), 1) + " dB against the dry guitar");
    set (p, pedParam (0, eMorph), 1); render (p, x); auto clean = render (p, x); set (p, pedParam (0, eMorph), 10); render (p, x); auto dirty = render (p, x); auto h3 = [] (const Buf& b) { auto bin = [&] (double f) { std::complex<double> s; for (int i = 9600; i < 19200; ++i) s += (double) b.getSample (0, i) * std::polar (1.0, -2 * juce::MathConstants<double>::pi * f * i / 48000); return std::abs (s); }; return (bin (660) + bin (440)) / bin (220); }; check (h3 (dirty) > h3 (clean) * 1.5, "turning MORPH up adds drive", "harmonics " + juce::String (h3 (clean), 3) + " to " + juce::String (h3 (dirty), 3));
    float st = 0, base = 0; for (int i = 9601; i < 20000; ++i) base = std::max (base, std::abs (dirty.getSample (0, i) - dirty.getSample (0, i - 1))); auto o = render (p, x, 64, [&] (int i) { if (i % 4800 == 0) set (p, pedParam (0, eOn), (i / 4800) & 1 ? 1.0f : 0.0f); }); for (int i = 1; i < o.getNumSamples(); ++i) st = std::max (st, std::abs (o.getSample (0, i) - o.getSample (0, i - 1))); float quiet = 9; for (int i = 480; i + 480 < o.getNumSamples(); i += 240) quiet = std::min (quiet, rms (o, 0, i, 480)); check (st < base * 1.6f && quiet > .03f, "stomping on and off has no click and no gap", "largest step " + juce::String (st, 4) + ", steady " + juce::String (base, 4) + ", lowest level " + juce::String (quiet, 3));
    // a pedal that is only a delayed, inverted wire must blend with the dry signal without cancelling
    { Processor w; w.prepareToPlay (48000, 256); neutral (w); std::vector<float> h (64); h[23] = -.4f; w.loadPedalSlot (0, 0, linear ("late", h)); pump (w); set (w, pedParam (0, eMix), .5f); render (w, x); auto y = render (w, x); check (std::abs (toDb (rms (y, 0, 9600, 9600) / (.2f / std::sqrt (2.0f)))) < .5f, "BLEND lines the pedal up with the dry guitar", juce::String (toDb (rms (y, 0, 9600, 9600) / (.2f / std::sqrt (2.0f))), 2) + " dB"); set (w, pedParam (0, eMix), 1); std::vector<float> imp (4800); imp[1000] = .5f; render (w, std::vector<float> (4800)); auto z = render (w, imp); int pk = 0; for (int i = 0; i < 4800; ++i) if (std::abs (z.getSample (0, i)) > std::abs (z.getSample (0, pk))) pk = i; check (pk - 1000 == w.getLatencySamples() && pk == 1023, "and reports its delay to the DAW", juce::String (w.getLatencySamples()) + " samples"); set (w, pedParam (0, eOn), 0); render (w, std::vector<float> (9600)); z = render (w, imp); pk = 0; for (int i = 0; i < 4800; ++i) if (std::abs (z.getSample (0, i)) > std::abs (z.getSample (0, pk))) pk = i; check (pk == 1023, "timing stays the same with the pedal off"); }
    { Processor w; w.prepareToPlay (48000, 256); neutral (w); w.loadPedal (2, { fx ("hyper_a2_full.nam").getFullPathName(), fx ("hyperwavenet.nam").getFullPathName() }); pump (w); auto& c = w.peds[2].controls; juce::StringArray n; for (auto& k : c) n.add (k.name); int gi = n.indexOf ("Gain", true); check (gi >= 0 && n.size() == (int) std::set<juce::String> (n.begin(), n.end()).size(), "parametric captures share one set of knobs", n.joinIntoString (", ")); if (gi >= 0) { set (w, pedParam (2, eCtl0 + gi), 0); render (w, x); render (w, x); auto a = render (w, x); set (w, pedParam (2, eCtl0 + gi), 1); render (w, x); render (w, x); auto b = render (w, x); float d = 0; for (int i = 9600; i < 19200; ++i) d = std::max (d, std::abs (a.getSample (0, i) - b.getSample (0, i))); check (d > 1e-3f, "the pedal's Gain knob moves the model itself", "change " + juce::String (d, 4)); }
      set (w, pedParam (2, eTone), .5f); set (w, pedParam (2, eCtl0), .77f); juce::MemoryBlock m; w.getStateInformation (m); Processor v; v.prepareToPlay (48000, 256); v.setStateInformation (m.getData(), (int) m.getSize()); pump (v); check (v.peds[2].amp.isLoaded (0) && v.peds[2].amp.isLoaded (9) && std::abs (v.params (pedParam (2, eCtl0)) - .77f) < .001f && std::abs (v.params (pedParam (2, eTone)) - .5f) < .001f, "a saved session brings back pedal captures and knobs"); juce::String er; auto z = tmp().getChildFile ("pedalsong.nkpbundle"); check (w.exportBundle (z, er), "pedal captures travel in exported presets", er); Processor u; u.prepareToPlay (48000, 256); u.importBundle (z, er); pump (u); check (u.peds[2].amp.isLoaded (9) && u.peds[2].amp.info (9).path != w.peds[2].amp.info (9).path, "and load from the bundle"); Processor::library ("Presets").getChildFile ("pedalsong").deleteRecursively(); }
}

static void parametric()
{
    group ("Parametric control in the running plugin"); Processor p; p.prepareToPlay (48000, 256); neutral (p); p.loadCapture (0, fx ("hyper_a2_full.nam")); pump (p); check (p.amp.isLoaded (0), "dual-size HyperA2 loads"); check (std::abs (p.params (pGain) - 2.0f) < .02f, "main GAIN takes the model's default", juce::String (p.params (pGain), 2));
    auto x = sine (48000, 220, 1.0); set (p, pGain, 0); render (p, x); auto a = render (p, x); set (p, pGain, 10); render (p, x); auto b = render (p, x); float d = 0; for (int i = 20000; i < 40000; ++i) d = std::max (d, std::abs (a.getSample (0, i) - b.getSample (0, i))); check (d > 1e-3f, "main GAIN moves the model's own Gain", "change " + juce::String (d, 4)); check (std::abs (p.params.norm (slotParam (0, sCtl0)) - .2f) < .01f, "the stored slot control keeps its default while GAIN drives it");
    float mx = 0, base = 0; auto o = render (p, x, 64, [&] (int i) { set (p, pGain, 5 + 5 * (float) std::sin (i * .0009)); }); for (int i = 9601; i < o.getNumSamples(); ++i) mx = std::max (mx, std::abs (o.getSample (0, i) - o.getSample (0, i - 1))); for (int i = 20001; i < 40000; ++i) base = std::max ({ base, std::abs (a.getSample (0, i) - a.getSample (0, i - 1)), std::abs (b.getSample (0, i) - b.getSample (0, i - 1)) }); check (mx < base * 1.6f + 1e-4f, "sweeping a model control makes no clicks", "largest step " + juce::String (mx, 5) + ", steady " + juce::String (base, 5));
}

static void morphing()
{
    group ("Morphing"); Processor p; p.prepareToPlay (48000, 256); neutral (p); std::vector<float> d1 (64), d2 (64); d1[3] = .5f; d2[31] = -.5f;   // the same sound, 28 samples late and upside down
    p.loadCapture (0, linear ("a", d1)); p.loadCapture (9, linear ("b", d2)); pump (p); auto x = sine (48000, 700, .5); set (p, pCurve, 0); float lo = 9, hi = 0;
    for (float k : { 1.0f, 3.0f, 5.5f, 8.0f, 10.0f }) { set (p, pMorph, k); render (p, x); auto o = render (p, x); const float r = rms (o, 0, 8000, 9600); lo = std::min (lo, r); hi = std::max (hi, r); } check (lo > 0 && hi / lo < 1.03f, "late, inverted capture is aligned: level holds across the whole sweep", "spread " + juce::String (toDb (hi / lo), 2) + " dB");
    set (p, pMorph, 1); render (p, x); float st = 0; auto o = render (p, x, 32, [&] (int i) { set (p, pMorph, 1 + 9 * (float) (.5 - .5 * std::cos (i * .0012))); }); for (int i = 4000; i < o.getNumSamples(); ++i) st = std::max (st, std::abs (o.getSample (0, i) - o.getSample (0, i - 1))); const float steady = .1f * 2 * kPi * 700 / 48000; check (st < steady * 1.25f, "sweeping the big knob makes no clicks", "largest step " + juce::String (st, 5) + ", steady " + juce::String (steady, 5));
    st = 0; o = render (p, x, 64, [&] (int i) { if (i % 6400 == 0) set (p, pMorph, (i / 6400) & 1 ? 10.0f : 1.0f); }); for (int i = 4000; i < o.getNumSamples(); ++i) st = std::max (st, std::abs (o.getSample (0, i) - o.getSample (0, i - 1))); check (st < steady * 1.6f, "jumping between slots makes no clicks", "largest step " + juce::String (st, 5));
    set (p, pMorph, 5.5f); render (p, x); check (p.amp.modelsRunning() == 2, "only the two neighbours run"); set (p, slotParam (9, sOn), 0); render (p, x); check (p.amp.modelsRunning() == 1, "a slot switched off uses no CPU"); set (p, slotParam (9, sOn), 1); set (p, slotParam (0, sSolo), 1); render (p, x); check (p.amp.share (0) > .99f && p.amp.share (9) < .01f, "solo"); set (p, slotParam (0, sSolo), 0); set (p, slotParam (0, sMute), 1); set (p, pMorph, 1); render (p, x); o = render (p, x); check (rms (o, 0, 8000, 9600) < 1e-4f, "mute");
}

static void rates()
{
    group ("Sample rates"); std::vector<float> id (8); id[0] = 1; const auto f = linear ("unity", id); const auto irf = tmp().getChildFile ("ir.wav"); { juce::WavAudioFormat w; irf.deleteFile(); std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (new juce::FileOutputStream (irf), 48000, 1, 24, {}, 0)); auto b = DualCab::builtIn (48000); wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); } float refIr = 0;
    for (double sr : { 44100., 48000., 88200., 96000., 176400., 192000. })
    {
        Processor p; p.prepareToPlay (sr, 256); neutral (p); p.loadCapture (0, f); pump (p); auto x = sine (sr, 1000, .5); render (p, x); auto o = render (p, x); const float g = rms (o, 0, (int) (sr * .2), (int) (sr * .2)) / (.2f / std::sqrt (2.0f)); auto hf = sine (sr, 12000, .5); render (p, hf); auto oh = render (p, hf); const float gh = rms (oh, 0, (int) (sr * .2), (int) (sr * .2)) / (.2f / std::sqrt (2.0f));
        // an impulse must come out exactly where the reported latency says
        std::vector<float> imp ((size_t) (sr * .1)); imp[1000] = .5f; render (p, std::vector<float> ((size_t) (sr * .1))); auto oi = render (p, imp); int pk = 0; for (int i = 0; i < oi.getNumSamples(); ++i) if (std::abs (oi.getSample (0, i)) > std::abs (oi.getSample (0, pk))) pk = i;
        check (std::abs (g - 1) < .01f && std::abs (toDb (gh)) < .5f && std::abs (pk - 1000 - p.getLatencySamples()) <= (int) std::ceil (sr / 48000), juce::String (sr / 1000, 1) + " kHz: a 48 kHz capture stays level and on time", "peak off by " + juce::String (pk - 1000 - p.getLatencySamples()) + ", 1k " + juce::String (toDb (g), 3) + " dB, 12k " + juce::String (toDb (gh), 2) + " dB, latency " + juce::String (p.getLatencySamples()));
        set (p, pCab, 1); p.loadIr (0, irf); for (int i = 0; i < 20; ++i) { juce::Thread::sleep (10); render (p, std::vector<float> (2048)); } render (p, x); o = render (p, x); const float r = rms (o, 0, (int) (sr * .2), (int) (sr * .2)); if (refIr == 0) refIr = r; check (std::abs (toDb (r / refIr)) < .4f, juce::String (sr / 1000, 1) + " kHz: cab IR keeps its level", juce::String (toDb (r), 2) + " dB");
    }
}

static void cabs()
{
    group ("Dual cab"); Processor p; p.prepareToPlay (48000, 256); set (p, pLimit, 0); auto w = [] (const juce::String& n, const char* ext) { auto f = tmp().getChildFile (n + ext); f.deleteFile(); std::unique_ptr<juce::AudioFormat> a; if (juce::String (ext) == ".wav") a = std::make_unique<juce::WavAudioFormat>(); else a = std::make_unique<juce::AiffAudioFormat>(); std::unique_ptr<juce::AudioFormatWriter> wr (a->createWriterFor (new juce::FileOutputStream (f), 48000, 1, 24, {}, 0)); auto b = DualCab::builtIn (48000); wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); wr.reset(); return f; };
    check (p.loadIr (0, w ("one", ".wav")), "WAV loads"); check (p.loadIr (1, w ("two", ".aiff")), "AIFF loads"); auto x = sine (48000, 500, .4); auto settle = [&] { for (int i = 0; i < 25; ++i) { juce::Thread::sleep (8); render (p, std::vector<float> (2048)); } render (p, x); return render (p, x); }; set (p, pBlend, .5f); auto o = settle(); const float both = rms (o, 0, 8000, 8000);
    set (p, pBPhase, 1); o = settle(); check (rms (o, 0, 8000, 8000) < both * .01f, "two equal IRs cancel when one is inverted", juce::String (toDb (rms (o, 0, 8000, 8000) / both), 1) + " dB"); set (p, pBPhase, 0); set (p, pAPan, -1); set (p, pBPan, 1); set (p, pBlend, 0); o = settle(); check (rms (o, 1, 8000, 8000) < rms (o, 0, 8000, 8000) * .01f, "pan and blend");
    set (p, pBlend, .5f); set (p, pAPan, 0); set (p, pBPan, 0); set (p, pBAlign, 1.0f); o = settle(); check (rms (o, 0, 8000, 8000) < both * .05f, "a 1 ms offset at 500 Hz lands exactly half a cycle late", juce::String (toDb (rms (o, 0, 8000, 8000) / both), 1) + " dB");
}

static void state()
{
    group ("Presets, sessions, assignments, MIDI"); Processor p; p.prepareToPlay (48000, 256); p.loadCapture (2, fx ("lstm.nam")); p.loadCapture (5, fx ("hyper_a2_full.nam")); pump (p); set (p, pMorph, 4.3f); set (p, pBass, 7); set (p, pDlOn, 1); set (p, slotParam (5, sCtl0 + 1), 1); set (p, slotParam (2, sLevel), -3); p.setAssignment (0, { pMorph, pTreble, 1.0f, 0.2f, 1 }); p.setAssignment (1, { pMorph, slotParam (2, sLevel), 0.0f, 1.0f, 2 });
    juce::MemoryBlock mb; p.getStateInformation (mb); Processor q; q.prepareToPlay (48000, 256); q.setStateInformation (mb.getData(), (int) mb.getSize()); pump (q); auto x = sine (48000, 150, .5); render (p, x); render (q, x); bool same = q.amp.isLoaded (2) && q.amp.isLoaded (5); for (int i = 0; i < pCount; ++i) same &= std::abs (p.params.raw[(size_t) i]->load() - q.params.raw[(size_t) i]->load()) < 1e-4f; check (same, "a reopened session has every capture and every control");
    p.prepareToPlay (48000, 256); q.prepareToPlay (48000, 256); auto a = render (p, x), b = render (q, x); float d = 0; for (int i = 12000; i < 24000; ++i) d = std::max (d, std::abs (a.getSample (0, i) - b.getSample (0, i))); check (d < .02f, "and it sounds the same", "largest difference " + juce::String (d, 6));
    check (p.params.overridden (pTreble) && std::abs (p.params.norm (pTreble) - (1 - .8f * (3.3f / 9))) < .01f, "a reversed-range assignment drives its target", juce::String (p.params.norm (pTreble), 3));
    juce::String e; auto z = tmp().getChildFile ("song.nkpbundle"); check (p.exportBundle (z, e), "export with files", juce::String (z.getSize() / 1024) + " KB " + e); Processor r; r.prepareToPlay (48000, 256); check (r.importBundle (z, e), "import on another machine", e); pump (r); check (r.amp.isLoaded (2) && r.amp.info (2).path != p.amp.info (2).path && std::abs (r.params (pBass) - 7) < .01f, "the imported preset uses its own copies of the captures"); Processor::library ("Presets").getChildFile ("song").deleteRecursively();
    p.learnTarget = pMaster; juce::MidiBuffer m; m.addEvent (juce::MidiMessage::controllerEvent (1, 21, 64), 0); Buf s (2, 64); s.clear(); p.processBlock (s, m); m.clear(); m.addEvent (juce::MidiMessage::controllerEvent (1, 21, 127), 0); p.processBlock (s, m); for (int i = 0; i < 100 && std::abs (p.params (pMaster) - 10) > .01f; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20); check (p.ccFor (pMaster) == 21 && std::abs (p.params (pMaster) - 10) < .01f, "MIDI learn");
    for (int i = 0; i < Processor::factoryPresets().size(); ++i) { p.loadFactory (i); auto o = render (p, x); if (! std::isfinite (o.getMagnitude (0, o.getNumSamples())) || o.getMagnitude (0, o.getNumSamples()) > 1.5f) check (false, "factory preset " + Processor::factoryPresets()[i]); } check (true, "factory presets all run");
}

static void safety()
{
    group ("Audio-thread safety and extremes"); Processor p; p.prepareToPlay (48000, 256); p.loadCapture (0, fx ("A2.nam")); p.loadCapture (4, fx ("hyper_a2_full.nam")); p.loadCapture (9, fx ("wavenet_a1_standard.nam")); p.loadPedal (0, { fx ("A2.nam").getFullPathName(), fx ("lstm.nam").getFullPathName() }); p.loadPedal (3, { fx ("hyper_a2_full.nam").getFullPathName() }); pump (p); juce::Random r (99); std::vector<float> x (48000 * 2); for (auto& v : x) v = (r.nextFloat() - .5f) * .8f;
    for (int i : { (int) pDlOn, (int) pGwOn, (int) pEqOn, (int) pLvOn, (int) pTiOn, (int) pOdOn, (int) pPhOn, (int) pChOn, (int) pGate }) set (p, i, 1); render (p, x); gAllocs = 0; render (p, x, 256, [&] (int i) { p.params.raw[pMorph]->store (1 + 9 * (float) std::abs (std::sin (i * .00005))); p.params.raw[pGain]->store (5 + 4 * (float) std::sin (i * .0003)); p.params.raw[pGwEngine]->store ((float) ((i / 8000) % 12)); p.params.raw[(size_t) pedParam (0, eMorph)]->store (1 + 9 * (float) std::abs (std::sin (i * .00004))); p.params.raw[(size_t) pedParam (3, eOn)]->store ((i / 9000) & 1 ? 1.0f : 0.0f); }); check (gAllocs == 0, "no memory allocation while playing, morphing and switching reverbs", juce::String (gAllocs) + " allocations");
    float mx = 0; bool ok = true; std::vector<float> y (x.begin(), x.begin() + 24000); set (p, pLimit, 1);
    for (int k = 0; k < 40; ++k) { for (int i = 1; i < pCount; ++i) if (i != pOutput && i != pLimit && r.nextFloat() < .5f) p.params.par[(size_t) i]->setValueNotifyingHost (r.nextFloat()); auto o = render (p, y, 1 + r.nextInt (900)); const float m = std::max (o.getMagnitude (0, 0, o.getNumSamples()), o.getMagnitude (1, 0, o.getNumSamples())); ok &= std::isfinite (m); mx = std::max (mx, m); } check (ok && mx <= .98f, "40 random control settings at random block sizes stay finite and under the limiter", "peak " + juce::String (mx, 3));
    x[500] = std::numeric_limits<float>::quiet_NaN(); auto o = render (p, x); check (std::isfinite (o.getMagnitude (0, o.getNumSamples())), "a corrupt input sample does not get stuck in the reverb");
}

static void effects()
{
    group ("Gravewake"); const double sr = 48000; for (int e = 0; e < 12; ++e)
    {
        Gravewake g; g.prepare (sr); GwParams q; q.engine = e; q.decay = 3; q.pre = 0; q.mod = .3f; q.high = 1; q.low = 1; q.lc = 20; q.hc = 18000; const int N = (int) (sr * 6); std::vector<float> L ((size_t) N), R ((size_t) N); juce::Random r (5); for (int i = 0; i < 4800; ++i) L[(size_t) i] = R[(size_t) i] = .25f * (r.nextFloat() - .5f); auto dry = L; for (int i = 0; i < N; i += 256) g.process (L.data() + i, R.data() + i, std::min (256, N - i), true, q, 1.0f, 0);
        auto lv = [&] (double t, double w) { double s = 0; const int a = (int) (t * sr), n = (int) (w * sr); for (int i = a; i < a + n; ++i) s += L[(size_t) i] * L[(size_t) i] + R[(size_t) i] * R[(size_t) i]; return 10 * std::log10 (s / n + 1e-18); }; const double slope = (lv (2.0, .4) - lv (3.6, .4)) / 1.6, rt = 60 / std::max (.1, slope); double pk = 0; for (auto v : L) pk = std::max (pk, (double) std::abs (v)); double lr = 0, ll = 1e-12, rr = 1e-12; for (int i = 4800; i < 40000; ++i) { lr += L[(size_t) i] * R[(size_t) i]; ll += L[(size_t) i] * L[(size_t) i]; rr += R[(size_t) i] * R[(size_t) i]; } const bool net = e != 3 && e != 9 && e != 10 && e != 11 && e != 8 && e != 5; double ex = 0; for (int i = 0; i < 14400; ++i) ex += L[(size_t) i] * L[(size_t) i];
        check (std::isfinite (pk) && pk > .01 && pk < 2.5 && std::abs (lr / std::sqrt (ll * rr)) < .75 && (! net || std::abs (rt - 3) < (e == 6 ? 1.0 : .6)) && (net || e >= 10 || rt < 9), juce::String (gwEngines()[(size_t) e].name) + (net ? ": 3 s decay is right" : ": sounds, dies away, stays in range"), "RT60 " + juce::String (rt, 2) + " s, peak " + juce::String (pk, 2) + ", level " + juce::String (10 * std::log10 (ex / 14400), 1) + " dB, L/R match " + juce::String (lr / std::sqrt (ll * rr), 2));
        q.decay = 30; q.a = q.b = 1; q.mod = 1; q.low = 2; q.high = 1.5f; q.size = 1; for (int k = 0; k < 6; ++k) { for (int i = 0; i < N; ++i) L[(size_t) i] = R[(size_t) i] = .3f * (r.nextFloat() - .5f); for (int i = 0; i < N; i += 256) g.process (L.data() + i, R.data() + i, std::min (256, N - i), true, q, 1.0f, 0); } pk = 0; for (auto v : L) pk = std::max (pk, (double) std::abs (v)); if (! (pk < 25)) check (false, juce::String (gwEngines()[(size_t) e].name) + " runs away at maximum settings", juce::String (pk, 1));
    }
    { Gravewake g; g.prepare (sr); GwParams q; q.engine = 1; std::vector<float> L (4800, .1f), R (4800, .1f), z (4800), z2 (4800); for (int i = 0; i < 4800; i += 240) g.process (L.data() + i, R.data() + i, 240, true, q, .5f, 0); q.freeze = true; double e[2] {}; for (int k = 0; k < 120; ++k) { std::fill (z.begin(), z.end(), 0.0f); std::fill (z2.begin(), z2.end(), 0.0f); for (int i = 0; i < 4800; i += 240) g.process (z.data() + i, z2.data() + i, 240, true, q, .5f, 0); double s = 0; for (auto v : z) s += v * v; if (k == 10) e[0] = s; if (k == 119) e[1] = s; } check (e[1] > e[0] * .3 && e[1] < e[0] * 3, "Freeze holds for 11 seconds", juce::String (10 * std::log10 (e[1] / e[0]), 1) + " dB"); }
    for (int inf = 0; inf < 2; ++inf) for (int e = 0; e < 12; ++e)
    {
        Gravewake g; g.prepare (sr); GwParams q; q.engine = e; q.decay = 2; juce::Random r (3); std::vector<float> L (4800), R (4800); double at[3] {}; const int N = 200;
        for (int k = 0; k < N; ++k) { for (size_t i = 0; i < 4800; ++i) { const float t = (float) (k * 4800 + (int) i) / 48000; L[i] = R[i] = k < 10 || inf ? .2f * std::sin (2 * kPi * 196 * t) * (float) std::exp (-std::fmod (t, .5f) * 6) + .02f * (r.nextFloat() - .5f) : 0; } q.freeze = ! inf && k >= 8; q.infinite = inf && k >= 8; for (int i = 0; i < 4800; i += 240) g.process (L.data() + i, R.data() + i, 240, true, q, 1, 0); double s = 0; for (auto v : L) s += v * v; if (k >= 20 && k < 50) at[0] += s / 30; if (k >= N - 30) at[1] += s / 30; at[2] = std::max (at[2], s); }
        const double ch = 10 * std::log10 (at[1] / (at[0] + 1e-12) + 1e-12); const bool ok = at[0] > 1e-4 && (inf ? ch > -4 && at[1] < 4800 * 1.0 : ch > -8 && ch < 4); check (ok, juce::String (inf ? "Infinite keeps building safely: " : "Freeze holds 18 s: ") + gwEngines()[(size_t) e].name, juce::String (ch, 1) + " dB");
    }
    for (int e = 0; e < 12; ++e)   // moving every control during a steady note must not click
    {
        Gravewake g; g.prepare (sr); GwParams q; q.engine = e; std::vector<float> L (96000), R; for (size_t i = 0; i < L.size(); ++i) L[i] = .2f * std::sin (2 * kPi * 220 * (float) i / 48000); R = L; float st = 0, mv = 0, h1 = 0, h2 = 0; for (int i = 0; i < 96000; i += 240) { if (i >= 48000) { const float s = .5f + .5f * std::sin ((float) i * .0002f); q.size = s; q.a = 1 - s; q.b = s; q.c = 1 - s; q.decay = 1 + 6 * s; q.tone = s; q.lc = 90 + 300 * s; } g.process (L.data() + i, R.data() + i, 240, true, q, 1, 0); for (int k = i; k < i + 240; ++k) { const float d = std::abs (L[(size_t) k] - 2 * h1 + h2); h2 = h1; h1 = L[(size_t) k]; if (k > 24000) (k < 48000 ? st : mv) = std::max (k < 48000 ? st : mv, d); } }
        check (mv < std::max (st * 9, .02f), juce::String ("moving every control stays smooth: ") + gwEngines()[(size_t) e].name, "roughness " + juce::String (mv, 5) + ", steady " + juce::String (st, 5));
    }
    { auto& f = wakeFactory(); juce::StringArray names; bool uniq = true, ok = true; int close = 0; for (auto& a : f) names.addIfNotAlreadyThere (a.name); uniq = names.size() == (int) f.size(); for (size_t i = 0; i < f.size(); ++i) for (size_t k = i + 1; k < f.size(); ++k) { int d = 0; for (size_t z = 0; z < f[i].snap.v.size(); ++z) d += std::abs (f[i].snap.v[z] - f[k].snap.v[z]) > 1e-3f; close += d < 3; } Gravewake g; g.prepare (sr); juce::Random r (8); double qt = 1e9, ld = 0; juce::String who; for (auto& a : f) { auto& v = a.snap.v; GwParams q; q.engine = (int) v[0]; q.decay = v[1]; q.pre = v[2]; q.size = v[3]; q.diff = v[4]; q.mod = v[5]; q.low = v[7]; q.high = v[8]; q.lc = v[9]; q.hc = v[10]; q.width = v[11]; q.a = v[12]; q.b = v[13]; q.c = v[15]; q.tone = v[16]; q.rate = v[17]; q.drive = v[18]; std::vector<float> L (12000), R (12000); for (size_t i = 0; i < 12000; ++i) L[i] = R[i] = i < 6000 ? .3f * (r.nextFloat() - .5f) : 0; for (int i = 0; i < 12000; i += 240) g.process (L.data() + i, R.data() + i, 240, true, q, 1, 0); double s = 0; for (auto x : L) { ok &= std::isfinite (x); s = std::max (s, (double) std::abs (x)); } qt = std::min (qt, s); if (s > ld) { ld = s; who = a.name; } } check (f.size() >= 300 && uniq && close == 0, "factory reverbs are all different", juce::String ((int) f.size()) + " presets, " + juce::String (close) + " near-duplicates"); check (ok && qt > .003 && ld < 2, "every factory reverb makes a sane sound", "peaks " + juce::String (qt, 3) + " to " + juce::String (ld, 2) + " (" + who + ")"); }
    { double t0 = 0; juce::String s; for (int e = 0; e < 12; ++e) { GravewakeCore g; g.prepare (sr); GwParams q; q.engine = e; q.c = 1; g.set (q); std::vector<float> z (256, .01f), a (256), b (256); const auto t = juce::Time::getMillisecondCounterHiRes(); for (int k = 0; k < 940; ++k) { g.set (q); g.process (z.data(), z.data(), a.data(), b.data(), 256); } const double pc = (juce::Time::getMillisecondCounterHiRes() - t) / 50.1; t0 = std::max (t0, pc); s << gwEngines()[(size_t) e].name << " " << juce::String (pc, 1) << "%  "; } check (t0 < 25, "CPU per engine", s); }
    group ("Tuner, EQ, delay"); float worst = 0; for (float f : { 36.71f, 46.25f, 61.74f, 82.41f, 110.0f, 146.83f, 196.0f, 246.94f, 329.63f, 659.3f }) { Tuner t; t.prepare (sr); std::vector<float> x ((size_t) (sr * .6)); for (size_t i = 0; i < x.size(); ++i) for (int h = 1; h < 8; ++h) x[i] += .1f / (float) h * (float) std::sin (2 * juce::MathConstants<double>::pi * f * h * (double) i / sr + h); t.push (x.data(), (int) x.size()); const float d = t.detect(); worst = std::max (worst, d > 0 ? std::abs (1200 * std::log2 (d / f)) : 999.0f); } check (worst < 1.5f, "tuner reads D1 to E5", "worst error " + juce::String (worst, 2) + " cents");
    { GraphicEq q; q.prepare (sr); auto x = sine (sr, 1000, .5); std::vector<float> y (x); for (int i = 0; i < 24000; i += 240) q.process (x.data() + i, y.data() + i, 240, false, [] (int k) { return k == 5 ? 6.0f : 0.0f; }); double s = 0; for (int i = 12000; i < 24000; ++i) s += x[(size_t) i] * x[(size_t) i]; check (std::abs (10 * std::log10 (s / 12000 / .02) - 6) < .15, "+6 dB at 1 kHz is +6 dB", juce::String (10 * std::log10 (s / 12000 / .02), 2)); }
    { StudioDelay d; d.prepare (sr); StudioDelay::P q; q.on = true; q.ms = 250; q.mix = 1; q.modDepth = 0; q.lc = 20; q.hc = 18000; std::vector<float> l (48000), r (48000); for (int i = 0; i < 9600; i += 240) d.process (l.data() + i, r.data() + i, 240, q); std::fill (l.begin(), l.end(), 0.f); r = l; l[0] = r[0] = 1; for (int i = 0; i < 48000; i += 240) d.process (l.data() + i, r.data() + i, 240, q); int pk = 100; for (int i = 100; i < 20000; ++i) if (std::abs (l[(size_t) i]) > std::abs (l[(size_t) pk])) pk = i; check (std::abs (pk - 12000) < 4, "250 ms delay lands at 250 ms", juce::String (pk / 48.0, 2) + " ms"); }
}

static void speed()
{
    group ("Speed on this machine (one block at a time, 48 kHz, 128 samples)"); auto run = [] (const char* n, std::function<void (Processor&)> f) { Processor p; p.prepareToPlay (48000, 128); f (p); pump (p); juce::Random r (1); std::vector<float> x (48000 * 3); for (auto& v : x) v = .2f * (r.nextFloat() - .5f); render (p, x, 128); const auto t = juce::Time::getMillisecondCounterHiRes(); render (p, x, 128); const double pc = (juce::Time::getMillisecondCounterHiRes() - t) / 30; check (pc < 90, n, juce::String (pc, 1) + "% of real time"); };
    run ("one standard WaveNet capture", [] (Processor& p) { p.loadCapture (0, fx ("wavenet_a1_standard.nam")); }); run ("one A2 capture", [] (Processor& p) { p.loadCapture (0, fx ("A2.nam")); }); run ("morph between two A2 captures", [] (Processor& p) { p.loadCapture (0, fx ("A2.nam")); p.loadCapture (9, fx ("A2.nam")); set (p, pMorph, 5.5f); }); run ("one parametric HyperA2", [] (Processor& p) { p.loadCapture (0, fx ("hyper_a2_full.nam")); });
    run ("whole rack and all pedals, no capture", [] (Processor& p) { for (int i : { (int) pDlOn, (int) pGwOn, (int) pEqOn, (int) pLvOn, (int) pTiOn, (int) pOdOn, (int) pPhOn, (int) pChOn, (int) pGate }) set (p, i, 1); });
}

static void shots (const juce::File& dir)
{
    dir.createDirectory(); Processor p; p.prepareToPlay (48000, 256); p.uiScale = 1;
    auto named = [&] (const char* src, const juce::String& n) { auto f = tmp().getChildFile (n + ".nam"); fx (src).copyFileTo (f); return f; };
    p.loadCapture (0, named ("lstm.nam", "Example Clean DI")); p.loadCapture (3, named ("wavenet_a1_standard.nam", "Example Crunch 412")); p.loadCapture (6, named ("hyper_a2_full.nam", "Example Parametric Amp")); p.loadCapture (9, named ("A2.nam", "Example High Gain DI")); pump (p);
    { juce::WavAudioFormat w; auto f = tmp().getChildFile ("Example V30 Cap Edge.wav"); f.deleteFile(); std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (new juce::FileOutputStream (f), 48000, 1, 24, {}, 0)); auto b = DualCab::builtIn (48000); wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); wr.reset(); p.loadIr (0, f); }
    set (p, pMorph, 5.9f); for (int i : { (int) pGate, (int) pLvOn, (int) pEqOn, (int) pDlOn, (int) pGwOn, (int) pTiOn, (int) pOdOn }) set (p, i, 1); set (p, pEq10 + 1, 3); set (p, pEq10 + 3, -4); set (p, pEq10 + 7, 3.5f); set (p, pEq10 + 9, -3); set (p, pGwMix, .4f);
    auto x = sine (48000, 82.6, 1.2, .25f); render (p, x); int at = 0; const auto lng = sine (48000, 82.6, 12, .25f); std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor()); auto* e = dynamic_cast<Editor*> (base.get());
    auto snap = [&] (const juce::String& n, float sc) { for (int i = 0; i < 30; ++i) { render (p, std::vector<float> (lng.begin() + at, lng.begin() + at + 1600)); at += 1600; e->refreshNow(); } auto img = e->createComponentSnapshot (e->getLocalBounds(), true, sc); auto f = dir.getChildFile (n + ".png"); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (img, o); };
    snap ("1-rack", 2); { juce::StringArray l; const char* nm[] = { "Clean DI", "Edge", "Breakup", "Crunch", "Crunch Hot", "Rhythm", "Rhythm Tight", "Lead", "Lead Hot", "Max Gain" }; for (int k = 0; k < 10; ++k) l.insert (k & 1 ? 0 : -1, boosted (tmp().getChildFile ("shot"), juce::String ("Example ") + nm[k], "A2.nam", -30.0f + 5 * (float) k, 0).getFullPathName()); p.loadAll (l); while (p.amp.batchDone() < 4) juce::MessageManager::getInstance()->runDispatchLoopUntil (3); snap ("8-loading", 1.5f); pump (p); snap ("9-loaded", 1.5f); } { juce::StringArray l; const char* nm[] = { "Drive 1", "Drive 3", "Drive 5", "Drive 7", "Drive 8", "Drive 10" }; for (int k = 0; k < 6; ++k) l.add (boosted (tmp().getChildFile ("shotp"), juce::String ("Example Screamer ") + nm[k], "A2.nam", -30.0f + 7 * (float) k, 0).getFullPathName()); p.loadPedal (0, l); auto f = tmp().getChildFile ("Example Parametric Fuzz.nam"); fx ("hyper_a2_full.nam").copyFileTo (f); p.loadPedal (1, { f.getFullPathName() }); auto h = tmp().getChildFile ("Example Parametric Boost.nam"); fx ("hyperwavenet.nam").copyFileTo (h); p.loadPedal (2, { h.getFullPathName() }); pump (p); set (p, pedParam (2, eOn), 0); set (p, pedParam (0, eMorph), 4); for (auto& q : p.peds) q.noteAt = 0; } p.view = 2; e->relayout (true); snap ("2-pedals", 1.5f); p.view = 0; e->relayout (true); e->openPanel (0, 6); snap ("3-model-controls", 1.5f); p.setAssignment (0, { pMorph, slotParam (9, sLevel), .5f, .8f, 1 }); p.setAssignment (1, { pMorph, pGwMix, .1f, .45f, 2 }); p.setAssignment (2, { pPresence, pAHigh, .3f, 1, 1 }); e->openPanel (1); snap ("4-assign", 1.5f); e->openPanel (2); snap ("5-presets", 1.5f); e->openPanel (3); snap ("6-setup", 1.5f); p.view = 1; e->relayout (true); for (auto& f : wakeFactory()) if (f.name == "Halo: Glass Sky") p.applyWake (f.snap); e->openPanel (4); { auto bad = tmp().getChildFile ("Example Unsupported Capture With Long Name.nam"); bad.replaceWithText ("{\"version\":\"0.5.4\",\"architecture\":\"MysteryNet\",\"config\":{},\"weights\":[],\"sample_rate\":48000}"); p.loadCapture (1, bad); p.loadCapture (4, tmp().getChildFile ("Example Missing.nam")); pump (p); } snap ("7-gravewake-presets", 1.5f);
}

/** Opens the finished VST3 the way a DAW does, restores a session into it and compares its sound with the engine in this program. */
static void hosted (const juce::File& vst3)
{
    group ("The finished VST3, opened like a DAW opens it"); juce::VST3PluginFormat fmt; juce::OwnedArray<juce::PluginDescription> found; fmt.findAllTypesForFile (found, vst3.getFullPathName()); check (! found.isEmpty(), "the plugin is recognised", vst3.getFileName()); if (found.isEmpty()) return;
    for (auto name : { "wavenet_a1_standard.nam", "A2.nam", "lstm.nam", "wavenet.nam", "baked_lead.nam", "hyperwavenet.nam", "concat_wavenet.nam", "hyper_a2_full.nam" })
    {
        Processor p; p.prepareToPlay (48000, 256); neutral (p); p.loadCapture (0, fx (name)); pump (p); juce::MemoryBlock raw, wrapped; p.getStateInformation (raw); juce::XmlElement x ("VST3PluginState"); x.createNewChildElement ("IComponent")->addTextElement (raw.toBase64Encoding()); juce::AudioProcessor::copyXmlToBinary (x, wrapped);
        juce::String e; auto h = fmt.createInstanceFromDescription (*found[0], 48000, 256, e); if (h == nullptr) { check (false, name, e); continue; } h->enableAllBuses(); h->prepareToPlay (48000, 256); h->setStateInformation (wrapped.getData(), (int) wrapped.getSize());
        const auto in = sine (48000, 220, .5); auto ref = render (p, in); ref = render (p, in); const float want = rms (ref, 0, 9600, 9600); const int ch = std::max (2, std::max (h->getTotalNumInputChannels(), h->getTotalNumOutputChannels())); float got = 0, diff = 9;
        for (int tries = 0; tries < 60 && diff > .02f; ++tries)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100); Buf b (ch, 256); juce::MidiBuffer m; Buf o (1, (int) in.size()); o.clear();
            for (int i = 0; i + 256 <= (int) in.size(); i += 256) { b.clear(); for (int c = 0; c < ch; ++c) b.copyFrom (c, 0, in.data() + i, 256); h->processBlock (b, m); o.copyFrom (0, i, b, 0, 0, 256); }
            got = rms (o, 0, 9600, 9600); float d = 0; for (int i = 9600; i < 19200; ++i) d = std::max (d, std::abs (o.getSample (0, i) - ref.getSample (0, i))); diff = d / std::max (1e-6f, want);
        }
        check (diff <= .02f, juce::String (name) + " loads and sounds the same in the finished plugin", "difference " + juce::String (100 * diff, 2) + "% of level"); h->releaseResources();
    }
}

int main (int c, char** v)
{
    juce::ScopedJuceInitialiser_GUI gui; juce::ScopedNoDenormals nd;
    if (c > 1 && juce::String (v[1]) == "--batch") { batch(); volumes(); namPedals(); return fails; }
    if (c > 2 && juce::String (v[1]) == "--shots") { shots (juce::File::getCurrentWorkingDirectory().getChildFile (v[2])); return 0; }
    if (c > 2 && juce::String (v[1]) == "--host") { hosted (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (v[2]))); std::cout << "\n" << passes << " passed, " << fails << " failed" << std::endl; return fails ? 1 : 0; }
    reference(); loading(); batch(); volumes(); namPedals(); parametric(); morphing(); rates(); cabs(); state(); safety(); effects(); speed();
    std::cout << "\n" << passes << " passed, " << fails << " failed" << std::endl; tmp().deleteRecursively(); return fails ? 1 : 0;
}
