#include "NamSlot.h"
#include <NAM/get_dsp.h>
#include <NAM/parametric_control.h>
#include <NAM/slimmable.h>
#include <NAM/wavenet/hyper_a2.h>
#include <mutex>
#include <thread>
#include <cstring>
// Two names the resampler expects from its original host framework.
namespace iplug { constexpr double PI = 3.14159265358979323846; }
constexpr int DEFAULT_BLOCK_SIZE = 256;
#include <ResamplingContainer/ResamplingContainer.h>

// Model types register themselves when their object file is linked in. Inside a plugin those files sit in a static
// library, where an unreferenced file is silently left out, so each one is called by name here.
namespace nk_link { int keepLinear(); int keepLSTM(); int keepConvNet(); int keepContainer(); int keepSequential(); int keepConcatLSTM(); int keepHyperWaveNet(); int keepWaveNet(); int keepConcatWaveNet(); }
static int modelTypesLinked() { return nk_link::keepLinear() + nk_link::keepLSTM() + nk_link::keepConvNet() + nk_link::keepContainer() + nk_link::keepSequential() + nk_link::keepConcatLSTM() + nk_link::keepHyperWaveNet() + nk_link::keepWaveNet() + nk_link::keepConcatWaveNet(); }

namespace nk
{
struct NamEngine::Impl
{
    std::unique_ptr<nam::DSP> model;
    std::unique_ptr<dsp::ResamplingContainer<float, 1, 12>> rs;

    int delay = 0;
    nam::IParametricControl* par = nullptr;
    std::vector<float> values, lastNorm;
    std::vector<ModelControl> controls;

    void run (float** i, float** o, int n) { model->process (i, o, n); }
};

NamEngine::NamEngine() : impl (std::make_unique<Impl>()) {}
NamEngine::~NamEngine() = default;
int NamEngine::latency() const { return impl->delay; }

void NamEngine::process (const float* in, float* out, int n)
{
    float* i = const_cast<float*> (in);
    if (impl->rs)
        impl->rs->ProcessBlock (&i, &out, n, [p = impl.get()] (float** a, float** b, int k) { p->run (a, b, k); });
    else
        impl->run (&i, &out, n);
}

int NamEngine::numControls() const { return (int) std::min<size_t> (kMaxCtl, impl->controls.size()); }

void NamEngine::setControls (const float* norm)
{
    auto& m = *impl;
    if (m.par == nullptr) return;
    bool changed = false;
    for (size_t i = 0; i < m.lastNorm.size(); ++i)
        if (std::abs (norm[i] - m.lastNorm[i]) > 1.0e-5f)
        {
            m.lastNorm[i] = norm[i]; changed = true;
            const auto& c = m.controls[i];
            const float v = c.min + clamp01 (norm[i]) * (c.max - c.min);
            m.values[i] = c.choices.isEmpty() ? v : std::round (v);
        }
    if (changed) m.par->SetParams (std::span<const float> (m.values));
}

static void mapMainKnobs (CaptureInfo& info)
{
    static const juce::StringArray words[kNumMain] = { { "gain", "drive", "preamp", "distortion", "pre" }, { "bass", "low", "lows" }, { "middle", "mid", "mids" },
                                                       { "treble", "high", "highs", "tone" }, { "presence" }, { "resonance", "depth", "reso" } };
    std::array<bool, kMaxCtl> used {};
    for (size_t k = 0; k < kNumMain; ++k)
        for (auto& w : words[k])
            for (size_t i = 0; i < std::min<size_t> (kMaxCtl, info.controls.size()) && info.mainMap[k] < 0; ++i)
                if (! used[i] && info.controls[i].choices.isEmpty() && juce::StringArray::fromTokens (info.controls[i].name.toLowerCase(), " _-0123456789", "").contains (w))
                { info.mainMap[k] = (int) i; used[i] = true; }
}

/** Palm mutes, open strings and a power chord: 1.2 s, plus a gap so gated noise does not skew the reading. */
std::vector<float> guitarPhrase (double sr)
{
    const int N = (int) (1.2 * sr);
    std::vector<float> x ((size_t) N, 0.0f);
    struct Note { double t, f, len, a; };
    const Note notes[] = { { 0.00, 82.41, 0.09, .30 }, { 0.15, 82.41, 0.09, .30 }, { 0.30, 110.0, 0.5, .22 }, { 0.30, 164.81, 0.5, .18 },
                           { 0.60, 196.0, 0.4, .22 }, { 0.80, 329.63, 0.4, .20 }, { 0.95, 73.42, 0.3, .30 } };
    for (auto& nt : notes)
        for (int h = 1; h < 60; ++h)
        {
            const double f = nt.f * h * std::sqrt (1 + 0.00008 * h * h);
            if (f > 11000) break;
            const double amp = nt.a * std::abs (std::sin (h * 0.42)) / std::pow (h, 1.15);
            for (int i = (int) (nt.t * sr); i < N; ++i)
            {
                const double t = i / sr - nt.t;
                const double env = (1 - std::exp (-t * 900)) * std::exp (-t / nt.len * (1 + 0.05 * h));
                if (env < 1e-5 && t > 0.05) break;
                x[(size_t) i] += (float) (amp * env * std::sin (2 * juce::MathConstants<double>::pi * f * t));
            }
        }
    return x;
}

static double bandRms (const std::vector<float>& x, double sr, double lo, double hi)
{
    Biquad a, b, c, d; a.highpass (sr, lo); b.highpass (sr, lo); c.lowpass (sr, hi); d.lowpass (sr, hi);
    double s = 0;
    for (auto v : x) { const double y = d (c (b (a (v)))); s += y * y; }
    return std::sqrt (s / (double) std::max<size_t> (1, x.size())) + 1e-9;
}

std::unique_ptr<NamEngine> NamEngine::load (const juce::File& file, double hostRate, bool lite, CaptureInfo& info, bool analyse)
{
    info = {};
    info.path = file.getFullPathName();
    info.name = file.getFileNameWithoutExtension();
    try
    {
        if (! file.existsAsFile()) throw std::runtime_error ("File not found");
        if (modelTypesLinked() != 9) throw std::runtime_error ("Engine is incomplete");
        nam::dspData data;
        auto e = std::make_unique<NamEngine>();
        nam::DspLoadOptions opt; opt.prewarm = false;
       #if JUCE_INTEL
        if (! (juce::SystemStats::hasAVX2() && juce::SystemStats::hasFMA3())) throw std::runtime_error ("Captures need a processor with AVX2 (2013 or newer)");
       #endif
        // Dual-size parametric files hold a Lite and a Full network: pick one before building anything.
        nlohmann::json j; bool dual = false;
        { const auto t = file.loadFileAsString(); j = nlohmann::json::parse (t.toRawUTF8()); dual = j.is_object() && j.contains ("architecture") && (j["architecture"] == "HyperA2" || j["architecture"] == "ParametricSlimmableContainer"); }
        juce::String family;
        if (dual) { family = j["architecture"].get<std::string>(); info.hasLite = true; e->impl->model = nam::get_dsp (nam::wavenet::SelectHyperA2Branch (j, lite), data, opt); }
        else e->impl->model = nam::get_dsp (std::filesystem::path (file.getFullPathName().toWideCharPointer()), data, opt);
        auto* m = e->impl->model.get();
        if (m == nullptr) throw std::runtime_error ("Not a NAM model");
        if (m->NumInputChannels() != 1 || m->NumOutputChannels() != 1) throw std::runtime_error ("Only mono captures are supported");
        info.architecture = family.isNotEmpty() ? family : juce::String (data.architecture); info.version = data.version;
        if (auto* sl = dynamic_cast<nam::SlimmableModel*> (m); sl != nullptr && ! sl->GetSlimmableSizeBreakpoints().empty())
        { info.hasLite = true; sl->SetSlimmableSize (lite ? 0.0 : 1.0); }
        if (m->HasInputLevel()) { info.knowsInput = true; info.inputDbu = (float) m->GetInputLevel(); }
        if (auto* pc = dynamic_cast<nam::IParametricControl*> (m))
        {
            for (auto& s : pc->GetParamSpecs())
            {
                ModelControl k; k.name = juce::String::fromUTF8 (s.name.c_str()); k.min = s.min; k.max = s.max; k.def = s.defaultValue;
                if (s.type == "switch") for (auto& e2 : s.enum_names) k.choices.add (juce::String::fromUTF8 (e2.c_str()));
                info.controls.push_back (k); e->impl->values.push_back (s.defaultValue);
                if (e->impl->lastNorm.size() < kMaxCtl) e->impl->lastNorm.push_back (k.defaultNorm());
            }
            e->impl->par = pc; e->impl->controls = info.controls;
            mapMainKnobs (info);
        }
        double mr = m->GetExpectedSampleRate();
        if (mr <= 0) mr = 48000;
        info.modelRate = mr;

        m->SetPrewarmOnReset (true);
        const bool resample = std::abs (mr - hostRate) > 0.5;
        m->Reset (mr, resample ? (int) std::ceil (kMaxChunk * std::max (1.0, mr / hostRate)) + 4096 : kMaxChunk);
        if (resample)
        {
            static std::mutex tables;   // the resampler fills a shared table on first use
            const std::lock_guard<std::mutex> hold (tables);
            e->impl->rs = std::make_unique<dsp::ResamplingContainer<float, 1, 12>> (mr);
            e->impl->rs->Reset (hostRate, kMaxChunk);
            // Measure the true delay of the round trip with an impulse, then start again with clean buffers.
            std::vector<float> probe (4096, 0.0f), back (4096, 0.0f); probe[1024] = 1;
            for (int i = 0; i < 4096; i += kMaxChunk) { float *a = probe.data() + i, *b = back.data() + i; e->impl->rs->ProcessBlock (&a, &b, kMaxChunk, [] (float** x, float** y, int k) { std::memcpy (y[0], x[0], sizeof (float) * (size_t) k); }); }
            e->impl->delay = (int) (std::max_element (back.begin(), back.end(), [] (float a, float b) { return std::abs (a) < std::abs (b); }) - back.begin()) - 1024;
            e->impl->rs = std::make_unique<dsp::ResamplingContainer<float, 1, 12>> (mr);
            e->impl->rs->Reset (hostRate, kMaxChunk);
        }

        info.engineDelay = e->impl->delay;
        if (! analyse) { info.ok = true; return e; }

        auto run = [&] (const std::vector<float>& in)
        {
            std::vector<float> out (in.size(), 0.0f);
            for (size_t i = 0; i < in.size(); i += kMaxChunk)
                e->process (in.data() + i, out.data() + i, (int) std::min<size_t> (kMaxChunk, in.size() - i));
            return out;
        };

        auto phrase = guitarPhrase (hostRate);
        const auto hush = run (std::vector<float> ((size_t) (hostRate * 0.3), 0.0f));
        const std::vector<float> rest (hush.begin() + (long) hush.size() / 2, hush.end());
        double offset = 0; for (auto v : rest) offset += v; offset /= (double) std::max<size_t> (1, rest.size());
        auto out = run (phrase);
        for (auto v : out) if (! std::isfinite (v)) throw std::runtime_error ("Model output is not valid");

        // Gain: a clean amp turns a softer note into an equally softer note; the more gain, the less it drops. The phrase is
        // played 20, 40 and 60 dB down, so light crunch and total saturation both still show a difference. Any steady offset
        // and hiss of the capture are taken out first, or they would pass for sustain.
        auto level = [&] (std::vector<float> x) { for (auto& v : x) v -= (float) offset; return bandRms (x, hostRate, 90, 5000); };
        const double loud = level (out), hiss = level (rest);
        double kept = 0;
        for (int k = 1; k <= 3; ++k)
        {
            std::vector<float> soft (phrase.begin(), phrase.begin() + (long) (phrase.size() * 3 / 4));
            const float g = db (-20.0f * (float) k); for (auto& v : soft) v *= g;
            const std::vector<float> ref (out.begin(), out.begin() + (long) soft.size());
            const double q = level (run (soft)), clean = std::sqrt (std::max (q * q * 0.0025, q * q - hiss * hiss));
            kept += 20.0 * k - 20 * std::log10 (level (ref) / clean);
        }
        info.gainDb = (float) (kept / 3);
        info.drive = clamp01 (info.gainDb / 32.0f);
        info.matchGain = (float) juce::jlimit (0.03, 30.0, 0.125 / loud);

        // A guitar speaker falls off a cliff above 5-6 kHz. A DI does not.
        const double tilt = 20 * std::log10 (bandRms (out, hostRate, 7500, 14000) / bandRms (out, hostRate, 1200, 4000));
        info.hasCab = tilt < -27.0;

        juce::String gear;
        if (data.metadata.is_object())
        {
            auto str = [&] (const char* k) { return data.metadata.contains (k) && data.metadata[k].is_string() ? juce::String::fromUTF8 (data.metadata[k].get<std::string>().c_str()) : juce::String(); };
            gear = str ("gear_type").toLowerCase();
        }
        const auto nm = " " + info.name.toLowerCase().replaceCharacters ("_-.[]()", "       ") + " ";
        if (gear.contains ("cab")) info.hasCab = true;
        else if (nm.contains (" di ") || nm.contains (" nocab ") || nm.contains (" no cab ")) info.hasCab = false;
        else if (nm.contains (" 412 ") || nm.contains (" 4x12 ") || nm.contains (" 212 ") || nm.contains (" 2x12 ") || nm.contains (" 112 ") || nm.contains (" cab ")) info.hasCab = true;

        juce::String arch (data.architecture == "SlimmableContainer" ? "A2" : info.architecture.toStdString());
        info.detail = arch + "  " + juce::String (mr / 1000.0, std::fmod (mr, 1000.0) > 1 ? 1 : 0) + "k";
        Biquad lo, hi; lo.highpass (hostRate, 90); hi.lowpass (hostRate, 2500);
std::vector<float> wet (out.size()), dry (out.size());
        for (size_t i = 0; i < out.size(); ++i) wet[i] = hi (lo (out[i]));
        lo.reset(); hi.reset(); for (size_t i = 0; i < out.size(); ++i) dry[i] = hi (lo (phrase[i]));
        info.phraseLevel = (float) bandRms (phrase, hostRate, 90, 5000);
        info.response = std::make_shared<const std::vector<float>> (std::move (wet)); info.dry = std::make_shared<const std::vector<float>> (std::move (dry));

        std::vector<float> silence ((size_t) (hostRate * 0.3), 0.0f);
        run (silence);
        info.ok = true;
        return e;
    }
    catch (const nlohmann::json::exception&) { info.error = "This file is damaged or is not a NAM capture"; }
    catch (const std::exception& ex)
    {
        const juce::String w (ex.what());
        info.error = w.contains ("No config parser registered") ? "Unsupported model type: " + w.fromLastOccurrenceOf (":", false, false).trim() : w;
    }
    catch (...) { info.error = "Could not read this file"; }
    return nullptr;
}

//==============================================================================
/** Realtime helpers that share out the captures of one audio block. The audio thread works too, so nothing waits on an idle core. */
class WorkerPool
{
    struct W : juce::Thread
    {
        W (WorkerPool& p) : juce::Thread ("NAM worker"), pool (p) {}
        void run() override
        {
            const juce::ScopedNoDenormals nd;
            while (! threadShouldExit()) { if (go.wait (500)) { pool.work(); } }
        }
        WorkerPool& pool; juce::WaitableEvent go;
    };
public:
    explicit WorkerPool (MorphAmp& a) : amp (a) {}
    ~WorkerPool() { stop(); }
    void start()
    {
        if (! threads.isEmpty()) return;
        const int n = juce::jlimit (0, 3, juce::SystemStats::getNumPhysicalCpus() - 1);
        for (int i = 0; i < n; ++i) { auto* w = threads.add (new W (*this)); if (! w->startRealtimeThread (juce::Thread::RealtimeOptions().withPriority (8))) w->startThread (juce::Thread::Priority::highest); }
    }
    void stop() { for (auto* t : threads) { t->signalThreadShouldExit(); t->go.signal(); } for (auto* t : threads) t->stopThread (3000); threads.clear(); }
    void run (int count)
    {
        total.store (0); left.store (count); next.store (0); total.store (count);
        for (int i = 0; i < std::min (count - 1, threads.size()); ++i) threads[i]->go.signal();
        work();
        while (left.load (std::memory_order_acquire) > 0) std::this_thread::yield();
        total.store (0);
        while (inside.load() > 0) std::this_thread::yield();   // nobody may still be looking at this block's list
    }
    void work()
    {
        ++inside;
        for (int t = total.load(); t > 0;)
        {
            const int k = next.fetch_add (1);
            if (k >= t) break;
            amp.runSlot (amp.jobs[(size_t) k]);
            left.fetch_sub (1, std::memory_order_release);
        }
        --inside;
    }
private:
    MorphAmp& amp; juce::OwnedArray<W> threads; std::atomic<int> next { 0 }, left { 0 }, total { 0 }, inside { 0 };
};

MorphAmp::MorphAmp (bool asPedal) : pedal (asPedal) { workers = std::make_unique<WorkerPool> (*this); for (auto& s : slots) s.align.prepare (1024); }
MorphAmp::~MorphAmp() { workers.reset(); pool.removeAllJobs (true, 20000); cancelPendingUpdate(); }

void MorphAmp::prepare (double sr)
{
    const bool changed = std::abs (sr - rate) > 0.5;
    rate = sr;
    if (! pedal) workers->start();
    for (auto& s : slots) { s.align.clear(); s.gain = 0; s.warm = 0; s.runningNow = false; }
    if (changed)
        for (int i = 0; i < kNumSlots; ++i)
            if (infos[(size_t) i].path.isNotEmpty())
                loadAsync (i, juce::File (infos[(size_t) i].path), false);
}

void MorphAmp::loadAsync (int slot, juce::File f, bool user)
{
    const auto s = (size_t) slot;
    const int ticket = ++tickets[s];
    infos[s].path = f.getFullPathName();
    infos[s].name = f.getFileNameWithoutExtension();
    ++loading[s];
    pool.addJob ([this, slot, f, user, ticket, sr = rate, lt = lite]
    {
        Done d { slot, ticket, user, nullptr, {} };
        d.eng = NamEngine::load (f, sr, lt, d.info);
        { const juce::ScopedLock sl (doneLock); done.push_back (std::move (d)); }
        triggerAsyncUpdate();
    });
}

void MorphAmp::install (int slot, std::unique_ptr<NamEngine> e)
{
    auto& s = slots[(size_t) slot];
    std::unique_ptr<NamEngine> a, b;
    const juce::SpinLock::ScopedLockType sl (s.lock);
    a = std::move (s.incoming); b = std::move (s.trash);
    s.incoming = std::move (e);
    s.swapWaiting = true;
}

void MorphAmp::clear (int slot)
{
    const auto s = (size_t) slot;
    ++tickets[s];
    infos[s] = {};
    loaded[s] = false;
    install (slot, nullptr);
    realign();
}

void MorphAmp::handleAsyncUpdate()
{
    std::vector<Done> ready;
    { const juce::ScopedLock sl (doneLock); ready.swap (done); }
    for (auto& d : ready)
    {
        const auto s = (size_t) d.slot;
        --loading[s];
        if (d.ticket != tickets[s]) continue;
        adopt (d);
        realign();
        if (onLoaded) onLoaded (d.slot, d.user);
    }
    std::unique_ptr<Batch> b;
    { const juce::ScopedLock sl (doneLock); b = std::move (batchReady); }
    if (b != nullptr && b->ticket == batchTicket.load()) finishBatch (*b);
}

void MorphAmp::adopt (Done& d)
{
    const auto s = (size_t) d.slot;
    infos[s] = std::move (d.info);
    const bool ok = d.eng != nullptr;
    slots[s].match = infos[s].matchGain * (pedal ? infos[s].phraseLevel / 0.125f : 1.0f);
    slots[s].inputDbu = infos[s].knowsInput ? infos[s].inputDbu : -1000.0f;
    install (d.slot, std::move (d.eng));
    loaded[s] = ok;
}

void MorphAmp::loadBatch (const juce::Array<juce::File>& files)
{
    const int n = std::min (kNumSlots, files.size());
    if (n == 0) return;
    const int ticket = ++batchTicket;
    batchCount = 0; batchSize = n;
    juce::Array<juce::File> list; for (int i = 0; i < n; ++i) list.add (files[i]);
    pool.addJob ([this, list, ticket, sr = rate, lt = lite]
    {
        auto b = std::make_unique<Batch>(); b->ticket = ticket; b->rate = sr; b->lite = lt;
        for (auto& f : list)
        {
            if (ticket != batchTicket.load()) return;            // a newer batch or a preset took over
            Done d { 0, 0, true, nullptr, {} };
            d.eng = NamEngine::load (f, sr, lt, d.info);
            b->items.push_back (std::move (d));
            ++batchCount;
        }
        { const juce::ScopedLock sl (doneLock); batchReady = std::move (b); }
        triggerAsyncUpdate();
    });
}

void MorphAmp::finishBatch (Batch& b)
{
    batchSize = 0;
    juce::StringArray failed;
    std::vector<Done*> good;
    for (auto& d : b.items) if (d.eng != nullptr) good.push_back (&d); else failed.add (d.info.name + ": " + d.info.error);
    if (! good.empty())
    {
        std::stable_sort (good.begin(), good.end(), [] (Done* x, Done* y) { return x->info.gainDb < y->info.gainDb; });
        const int n = (int) good.size();
        std::array<bool, kNumSlots> used {};
        for (int i = 0; i < n; ++i) { good[(size_t) i]->slot = batchSlot (i, n); used[(size_t) good[(size_t) i]->slot] = true; }
        for (size_t s = 0; s < kNumSlots; ++s) { ++tickets[s]; if (! used[s]) { infos[s] = {}; loaded[s] = false; install ((int) s, nullptr); } }
        for (auto* d : good) adopt (*d);
        realign();
        for (auto* d : good) if (onLoaded) onLoaded (d->slot, true);
        if (std::abs (b.rate - rate) > 0.5 || b.lite != lite)    // the host changed its rate while we were loading
            for (auto* d : good) loadAsync (d->slot, juce::File (infos[(size_t) d->slot].path), false);
    }
    if (onBatch) onBatch (failed, (int) good.size());
}

void MorphAmp::setLite (bool l)
{
    if (l == lite) return;
    lite = l;
    for (int i = 0; i < kNumSlots; ++i)
        if (isLoaded (i) && infos[(size_t) i].hasLite) loadAsync (i, juce::File (infos[(size_t) i].path), false);
}

void MorphAmp::collectGarbage()
{
    for (auto& s : slots)
    {
        std::unique_ptr<NamEngine> t;
        const juce::SpinLock::ScopedLockType sl (s.lock);
        t = std::move (s.trash);
    }
}

/** Finds the lag and polarity of every capture against the first one, so blending never comb-filters. */
void MorphAmp::realign()
{
    int ref = -1;
    for (int i = 0; i < kNumSlots && ref < 0; ++i) if (loaded[(size_t) i] && infos[(size_t) i].response != nullptr) ref = i;
    if (ref < 0) { latency = 0; if (onLatency) onLatency(); return; }

    // An amp lines its captures up with each other. A pedal lines them up with the dry guitar, so blending is safe too.
    const auto& R = pedal ? *infos[(size_t) ref].dry : *infos[(size_t) ref].response;
    constexpr int L = 160;
    std::array<int, kNumSlots> lag {};
    std::array<float, kNumSlots> pol; pol.fill (1.0f);
    int maxLag = 0, minLag = 0;
    for (int i = 0; i < kNumSlots; ++i)
    {
        if (! loaded[(size_t) i] || (i == ref && ! pedal)) continue;
        const auto& X = *infos[(size_t) i].response;
        const int mid = pedal ? infos[(size_t) i].engineDelay : 0, N = (int) std::min (R.size(), X.size()) - L - mid;
        double best = 0;
        for (int l = mid - L; l <= mid + L; ++l)
        {
            double c = 0;
            for (int k = L; k < N; k += 2) c += (double) R[(size_t) k] * X[(size_t) (k + l)];
            const double pen = 1.0 - 0.0006 * std::abs (l - mid);
            if (std::abs (c) * pen > std::abs (best)) { best = c * pen; lag[(size_t) i] = l; pol[(size_t) i] = c < 0 ? -1.0f : 1.0f; }
        }
        maxLag = std::max (maxLag, lag[(size_t) i]); minLag = std::min (minLag, lag[(size_t) i]);
    }
    for (int i = 0; i < kNumSlots; ++i)
    {
        if (! loaded[(size_t) i]) continue;
        slots[(size_t) i].alignDelay = maxLag - lag[(size_t) i];
        slots[(size_t) i].polarity = pol[(size_t) i];
    }
    for (int i = 0; i < kNumSlots; ++i)
        for (int j = i + 1; j < kNumSlots; ++j)
        {
            float r = 0;
            if (loaded[(size_t) i] && loaded[(size_t) j])
            {
                const auto &A = *infos[(size_t) i].response, &B = *infos[(size_t) j].response;
                double ab = 0, aa = 1e-12, bb = 1e-12;
                for (int k = -minLag; k < (int) std::min (A.size(), B.size()) - maxLag; k += 2)
                {
                    const double a = A[(size_t) (k + lag[(size_t) i])], b = B[(size_t) (k + lag[(size_t) j])];
                    ab += a * b; aa += a * a; bb += b * b;
                }
                r = (float) juce::jlimit (0.0, 1.0, ab * pol[(size_t) i] * pol[(size_t) j] / std::sqrt (aa * bb));
            }
            rho[(size_t) i][(size_t) j] = r;
        }
    latency = maxLag + (pedal ? 0 : infos[(size_t) ref].engineDelay);
    if (onLatency) onLatency();
}

void MorphAmp::runSlot (int i)
{
    auto& s = slots[(size_t) i];
    const auto t0 = juce::Time::getHighResolutionTicks();
    s.active->process (s.in.data(), s.out.data(), chunk);
    const double used = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * rate / chunk;
    s.cpu = s.cpu.load() + 0.02f * ((float) used - s.cpu.load());
}

void MorphAmp::takeSwaps()
{
    for (auto& s : slots)
    {
        const juce::SpinLock::ScopedTryLockType tl (s.lock);
        if (tl.isLocked() && s.swapWaiting && s.trash == nullptr)
        {
            s.trash = std::move (s.active);
            s.active = std::move (s.incoming);
            s.swapWaiting = false;
            s.warm = 0; s.gain = 0; s.runningNow = false;
        }
    }
}

void MorphAmp::process (const float* in, float* cabBus, float* directBus, int n, const MorphSettings& m, const std::array<SlotSettings, kNumSlots>& set)
{
    juce::FloatVectorOperations::clear (cabBus, n);
    juce::FloatVectorOperations::clear (directBus, n);

    takeSwaps();

    bool anySolo = false, any = false;
    for (int i = 0; i < kNumSlots; ++i) { const auto k = (size_t) i; anySolo |= slots[k].active && set[k].on && set[k].solo; any |= slots[k].active != nullptr; }
    if (! any)
    {
        juce::FloatVectorOperations::copy (cabBus, in, n);   // nothing loaded: clean signal into the cab
        running = 0;
        for (auto& x : meters) x = 0.0f;
        return;
    }
    auto usable = [&] (size_t k) { return slots[k].active && set[k].on && (! anySolo || set[k].solo); };

    // Which captures does this setting need, and how much of each?
    std::array<float, kNumSlots> want {};
    if (m.mode == MorphMode::layer)
    {
        float sum = 0;
        for (size_t k = 0; k < kNumSlots; ++k) if (usable (k)) { want[k] = set[k].mix; sum += set[k].mix; }
        if (sum > 1) for (auto& w : want) w /= sum;
    }
    else
    {
        int lo = -1, hi = -1;
        const float pos = m.knob - 1.0f;
        for (int i = 0; i < kNumSlots; ++i)
            if (usable ((size_t) i)) { if ((float) i <= pos + 1.0e-4f) lo = i; else if (hi < 0) hi = i; }
        if (lo < 0 || hi < 0) { if (std::max (lo, hi) >= 0) want[(size_t) std::max (lo, hi)] = 1.0f; }
        else
        {
            float f = clamp01 ((pos - (float) lo) / (float) (hi - lo));
            auto ease = [] (float x) { x = clamp01 (x); return x * x * (3 - 2 * x); };
            if (m.curve == 1) f = ease (f); else if (m.curve == 2) f = ease ((f - 0.3f) * 2.5f); else if (m.curve == 3) f = f >= 0.5f ? 1.0f : 0.0f;
            const float a = 1 - f, c = 1.0f / std::sqrt (std::max (0.25f, a * a + f * f + 2 * rho[(size_t) lo][(size_t) hi].load() * a * f));
            want[(size_t) lo] = f > 0.9999f ? 0.0f : a * c;
            want[(size_t) hi] = f < 1.0e-4f ? 0.0f : f * c;
        }
    }

    // New captures run silently until their memory is full, then everything crossfades.
    const int warmNeeded = (int) (rate * 0.045);
    bool ready = true;
    for (size_t k = 0; k < kNumSlots; ++k)
        if (want[k] > 0 && slots[k].warm < warmNeeded) ready = false;

    int count = 0;
    chunk = n;
    for (int i = 0; i < kNumSlots; ++i)
    {
        const auto k = (size_t) i; auto& s = slots[k];
        meters[k] = want[k];
        if (! (s.active && (want[k] > 0 || s.gain > 1.0e-4f || (m.keepAllRunning && set[k].on)))) { s.warm = 0; s.gain = 0; s.runningNow = false; s.cpu = 0; continue; }
        if (! s.runningNow) { s.runningNow = true; s.align.clear(); s.route = set[k].ir ? 1.0f : 0.0f; }
        const float id = s.inputDbu.load(), trim = m.inputMatch && id > -999 ? db (juce::jlimit (-24.0f, 24.0f, m.interfaceDbu - id)) : 1.0f;
        for (int j = 0; j < n; ++j) s.in[(size_t) j] = in[j] * trim;
        s.active->setControls (set[k].ctl.data());
        jobs[(size_t) count++] = i;
    }
    if (count >= 3 && m.multiCore) workers->run (count);
    else for (int j = 0; j < count; ++j) runSlot (jobs[(size_t) j]);

    const float slew = 1.0f - std::exp (-(float) n / (float) (rate * 0.012));
    for (int q = 0; q < count; ++q)
    {
        const auto k = (size_t) jobs[(size_t) q]; auto& s = slots[k];
        s.warm = std::min (s.warm + n, 1 << 28);
        const float level = set[k].mute ? 0.0f : db (set[k].levelDb) * (m.levelMatch ? s.match.load() : 1.0f);
        const float target = ready ? want[k] * level : s.gain;
        const float g0 = s.gain, g1 = s.gain + slew * (target - s.gain);
        s.gain = (target == 0.0f && g1 < 1.0e-4f) ? 0.0f : g1;
        const float r0 = s.route; s.route += slew * ((set[k].ir ? 1.0f : 0.0f) - s.route);
        const int d = juce::jlimit (0, 1000, s.alignDelay.load());
        const float p = s.polarity.load(), dg = (g1 - g0) / (float) n, dr = (s.route - r0) / (float) n;
        for (int j = 0; j < n; ++j)
        {
            s.align.push (s.out[(size_t) j]);
            const float y = s.align.at (d) * p * (g0 + dg * (float) j), r = r0 + dr * (float) j;
            cabBus[j] += y * r;
            directBus[j] += y * (1 - r);
        }
    }
    running = count;
}
} // namespace nk
