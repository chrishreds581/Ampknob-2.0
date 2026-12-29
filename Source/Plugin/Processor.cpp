#include "Processor.h"
#include "../GUI/Editor.h"

namespace nk
{
Processor::Processor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::mono(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      params (*this)
{
    for (auto& c : cc) c = -1;
    for (auto& v : ccValue) v = -1.0f;
    for (auto& s : mapped) for (auto& m : s) m = -1;
    lastDst.fill (-1);
    amp.onLatency = [this] { setLatencySamples (amp.latencySamples()); };
    amp.onLoaded = [this] (int slot, bool user)
    {
        const auto info = amp.info (slot);
        refreshMaps();
        if (user && info.ok)
        {
            setNorm (slotParam (slot, sIr), info.hasCab ? 0.0f : 1.0f);
            for (int c = 0; c < std::min ((int) info.controls.size(), kMaxCtl); ++c) setNorm (slotParam (slot, sCtl0 + c), info.controls[(size_t) c].defaultNorm());
            if (autoMap)
                for (size_t k = 0; k < kNumMain; ++k)
                    if (info.mainMap[k] >= 0) setNorm (pGain + (int) k, info.controls[(size_t) info.mainMap[k]].defaultNorm());
        }
        if (onChange) onChange();
    };
    amp.onBatch = [this] (const juce::StringArray& failed, int n)
    {
        batchFailed = failed;
        batchNote = n == 0 ? juce::String ("None of those files could be loaded") : juce::String (n) + (n == 1 ? " capture" : " captures") + " loaded, lowest to highest gain" + (failed.isEmpty() ? "" : ". " + juce::String (failed.size()) + " failed");
        if (skipped > 0) batchNote << ". Only the first 10 were used";
        batchNoteAt = juce::Time::getMillisecondCounter();
        if (n > 0)
        {
            refreshMaps();
            for (size_t k = 0; k < kNumMain; ++k)    // a knob left at the old model's setting goes back to neutral
            {
                bool now = false; for (auto& m : mapped) now = now || m[k].load() >= 0;
                if (ownedBefore[k] && ! now) setNorm (pGain + (int) k, params.par[(size_t) pGain + k]->getDefaultValue());
            }
            for (int s = 0; s < kNumSlots; ++s)      // a new set starts from neutral slot settings; IR and model controls were just set per capture
                for (int k : { (int) sLevel, (int) sMute, (int) sSolo, (int) sOn, (int) sMix }) setNorm (slotParam (s, k), params.par[(size_t) slotParam (s, k)]->getDefaultValue());
        }
        if (onChange) onChange();
    };
    startTimerHz (60);
}

Processor::~Processor() { stopTimer(); amp.onLoaded = nullptr; amp.onLatency = nullptr; amp.onBatch = nullptr; }

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), st = juce::AudioChannelSet::stereo();
    return (in == mono || in == st) && (out == st || (out == mono && in == mono));
}

void Processor::prepareToPlay (double r, int block)
{
    sr = r;
    amp.prepare (r); cab.prepare (r); gate.prepare (r); toneCab.prepare (r); toneDirect.prepare (r); pedals.prepare (r); leveler.prepare (r);
    eq.prepare (r); delay.prepare (r); wake.prepare (r); chorus.prepare (r); tuner.prepare (r); limiter.prepare (r);
    for (auto* s : { &inG, &gainG, &masterG, &outG, &powerG, &muteG }) s->prepare (r, 15);
    for (auto& d : dryLine) d.prepare (4096);
    loadMeter.reset (r, block);
    monoIn.assign ((size_t) std::max (block, 256) + 8, 0.0f);
    dry.setSize (2, (int) monoIn.size());
    setLatencySamples (amp.latencySamples());
}

void Processor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&)
{
    const int lat = juce::jlimit (0, 4000, getLatencySamples()), n = b.getNumSamples();
    for (int c = 0; c < std::min (2, b.getNumChannels()); ++c)
    {
        auto* x = b.getWritePointer (c); const bool copy = c == 1 && getTotalNumInputChannels() < 2;
        if (copy) b.copyFrom (1, 0, b, 0, 0, n); else for (int i = 0; i < n; ++i) { dryLine[c].push (x[i]); x[i] = dryLine[c].at (lat); }
    }
}

//==============================================================================
void Processor::updateOverrides()
{
    std::array<bool, pCount> hit {};
    for (auto& r : live)
    {
        const int s = r.src.load(), d = r.dst.load();
        if (s < 0 || d < 0 || s >= pCount || d >= pCount || s == d) continue;
        const float x = std::pow (clamp01 (params.par[(size_t) s]->convertTo0to1 (params.raw[(size_t) s]->load())), r.c.load());
        params.over[(size_t) d] = clamp01 (r.a.load() + (r.b.load() - r.a.load()) * x);
        hit[(size_t) d] = true;
    }
    for (size_t i = 0; i < pCount; ++i) if (! hit[i] && params.over[i].load (std::memory_order_relaxed) >= 0) params.over[i] = -1.0f;
}

void Processor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi)
{
    const juce::ScopedNoDenormals nd;
    const juce::AudioProcessLoadMeasurer::ScopedTimer timing (loadMeter, b.getNumSamples());

    for (const auto m : midi)
        if (const auto msg = m.getMessage(); msg.isController())
        {
            const auto n = (size_t) msg.getControllerNumber();
            const int t = learnTarget.exchange (-1);
            if (t >= 0) { for (auto& c : cc) if (c.load() == t) c = -1; cc[n] = t; }
            if (cc[n].load() >= 0) ccValue[n] = (float) msg.getControllerValue() / 127.0f;   // applied from the timer
        }
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) if (auto t = pos->getBpm()) bpm = juce::jlimit (30.0, 300.0, *t);

    updateOverrides();
    const int total = b.getNumSamples(), inCh = getTotalNumInputChannels(), outCh = getTotalNumOutputChannels();
    if (total == 0 || outCh == 0) return;
    for (int off = 0; off < total;)
    {
        const int n = std::min (256, total - off);
        float in[256], l[256], r[256], d0[256], d1[256];
        const float* a = b.getReadPointer (0, off); const float* c = inCh > 1 ? b.getReadPointer (1, off) : a;
        const int which = (int) params (pInChannel);
        for (int i = 0; i < n; ++i) in[i] = inCh < 2 ? a[i] : which == 0 ? a[i] : which == 1 ? c[i] : 0.5f * (a[i] + c[i]);
        const int lat = juce::jlimit (0, 4000, getLatencySamples());
        for (int i = 0; i < n; ++i) { if (! std::isfinite (in[i])) in[i] = 0; dryLine[0].push (a[i]); dryLine[1].push (c[i]); d0[i] = dryLine[0].at (lat); d1[i] = dryLine[1].at (lat); }
        chunk (in, l, r, n);
        const float pw = params.on (pPower) ? 1.0f : 0.0f; powerG.snapIfFirst (pw);
        float* oL = b.getWritePointer (0, off); float* oR = outCh > 1 ? b.getWritePointer (1, off) : nullptr;
        for (int i = 0; i < n; ++i)
        {
            const float g = powerG.next (pw);
            float x = d0[i] + g * (l[i] - d0[i]), y = d1[i] + g * (r[i] - d1[i]);
            if (! std::isfinite (x) || ! std::isfinite (y)) x = y = 0;
            if (oR) { oL[i] = x; oR[i] = y; } else oL[i] = 0.5f * (x + y);
        }
        off += n;
    }
}

void Processor::chunk (const float* in, float* L, float* R, int n)
{
    auto& p = params;
    // --- input, tuner, gate key
    const float ig = db (p (pInput)); inG.snapIfFirst (ig);
    float x[256], key[256], cabBus[256], dir[256]; float pk = 0;
    tuner.push (in, n);
    for (int i = 0; i < n; ++i) { x[i] = key[i] = in[i] * inG.next (ig); pk = std::max (pk, std::abs (x[i])); }
    inPeak = std::max (pk, inPeak.load() * std::exp (-(float) n / (float) (0.25 * sr)));
    if (pk >= 0.99f) clipHold = 60;

    // --- pedals in front
    FrontPedals::P fp { p.on (pTiOn), p.on (pOdOn), p.on (pPhOn), p (pTiFreq), p (pTiBoost), p (pOdDrive), p (pOdTone), p (pOdLevel), p (pPhRate), p (pPhDepth), p (pPhRes) };
    pedals.process (x, n, fp, (int) p (pOS));

    const int lvPos = (int) p (pLvPos); const bool lv = p.on (pLvOn);
    auto level = [&] (float* a, float* b) { leveler.process (a, b, n, p.on (pLvMode), p (pLvGain), p (pLvRed), p (pLvHf), p (pLvMix)); };
    if (lv && lvPos == 0) level (x, nullptr);
    if (! lv) leveler.gr = 0;

    // --- captures. A main knob that a parametric model owns moves the model, and its own filter steps aside.
    MorphSettings ms; ms.knob = p (pMorph); ms.curve = (int) p (pCurve); ms.mode = p.on (pMode) ? MorphMode::layer : MorphMode::morph;
    ms.levelMatch = p.on (pLevelMatch); ms.inputMatch = p.on (pInMatch); ms.interfaceDbu = p (pInterface);
    ms.multiCore = (int) p (pMulti) >= 1; ms.keepAllRunning = (int) p (pMulti) == 2;
    std::array<SlotSettings, kNumSlots> ss;
    std::array<float, kNumMain> owned {}; float shareSum = 1.0e-6f; const bool am = autoMap;
    for (int s = 0; s < kNumSlots; ++s)
    {
        auto& q = ss[(size_t) s];
        q.levelDb = p (slotParam (s, sLevel)); q.mix = p (slotParam (s, sMix)); q.ir = p.on (slotParam (s, sIr)); q.mute = p.on (slotParam (s, sMute));
        q.solo = p.on (slotParam (s, sSolo)); q.on = p.on (slotParam (s, sOn));
        for (int c = 0; c < kMaxCtl; ++c) q.ctl[(size_t) c] = p.norm (slotParam (s, sCtl0 + c));
        const float sh = amp.share (s); shareSum += sh;
        if (am)
            for (size_t k = 0; k < kNumMain; ++k)
                if (const int m = mapped[(size_t) s][k].load(); m >= 0) { q.ctl[(size_t) m] = p.norm (pGain + (int) k); owned[k] += sh; }
    }
    auto free = [&] (int k) { return 1 - clamp01 (owned[(size_t) k] / shareSum); };
    const float gg = db ((p (pGain) - 5) * 3.6f * free (mkGain)); gainG.snapIfFirst (gg);
    for (int i = 0; i < n; ++i) x[i] *= gainG.next (gg);
    amp.process (x, cabBus, dir, n, ms, ss);

    // --- gate and tone
    const bool gt = p.on (pGate); if (gt) gate.set (p (pGateThr), p (pGateRel));
    if (gt) for (int i = 0; i < n; ++i) { const float g = gate.next (key[i]); cabBus[i] *= g; dir[i] *= g; }
    gateGain = gt ? gate.g : 1.0f;
    const float bs = (p (pBass) - 5) * 2.6f * free (mkBass), md = (p (pMiddle) - 5) * 2.4f * free (mkMiddle), tr = (p (pTreble) - 5) * 2.6f * free (mkTreble),
                pr = (p (pPresence) - 5) * 2.2f * free (mkPresence), rs = (p (pResonance) - 5) * 2.0f * free (mkResonance);
    toneCab.set (bs, md, tr, pr, rs); toneDirect.set (bs, md, tr, pr, rs);
    for (int i = 0; i < n; ++i) { cabBus[i] = toneCab (cabBus[i]); dir[i] = toneDirect (dir[i]); L[i] = R[i] = dir[i]; }

    // --- cab
    const bool cabOn = p.on (pCab);
    DualCab::Side sd[2];
    for (int s = 0; s < 2; ++s) { const int b = s ? pBOn : pAOn; sd[s] = { p.on (b), p.on (b + 6), p (b + 1), p (b + 2), p (b + 3), p (b + 4), p (b + 5) }; }
    if (! cabOn) for (int i = 0; i < n; ++i) { L[i] += cabBus[i]; R[i] += cabBus[i]; }
    cab.process (cabBus, L, R, n, cabOn, sd, p (pBlend));

    const float mv = p (pMaster), mg = mv < 0.02f ? 0.0f : db (40 * std::log10 (mv / 6)); masterG.snapIfFirst (mg);
    for (int i = 0; i < n; ++i) { const float g = masterG.next (mg); L[i] *= g; R[i] *= g; }
    if (lv && lvPos == 1) level (L, R);

    // --- rack
    if (p.on (pEqOn)) { const bool fine = p.on (pEqFine); eq.process (L, R, n, fine, [&] (int k) { return p ((fine ? pEq31 : pEq10) + k); }); }
    chorus.process (L, R, n, p.on (pChOn), p (pChRate), p (pChDepth), p (pChMix));
    StudioDelay::P dp; dp.on = p.on (pDlOn); dp.mode = (int) p (pDlMode); dp.ms = p.on (pDlSync) ? (float) (60000.0 / bpm * noteBeats ((int) p (pDlNote))) : p (pDlTime);
    dp.fb = p (pDlFb); dp.diff = p (pDlDiff); dp.mix = p (pDlMix); dp.lc = p (pDlLow); dp.hc = p (pDlHigh); dp.modDepth = p (pDlMod); dp.rate = p (pDlRate); dp.duck = p (pDlDuck); dp.ping = p.on (pDlPing);
    delay.process (L, R, n, dp);
    GwParams g; g.engine = (int) p (pGwEngine); g.decay = p (pGwDecay); g.pre = p (pGwPre); g.size = p (pGwSize); g.diff = p (pGwDiff); g.mod = p (pGwMod); g.low = p (pGwLow); g.high = p (pGwHigh);
    g.lc = p (pGwLc); g.hc = p (pGwHc); g.width = p (pGwWidth); g.a = p (pGwA); g.b = p (pGwB); g.c = p (pGwC); g.tone = p (pGwTone); g.rate = p (pGwRate); g.drive = p (pGwDrive); g.freeze = p.on (pGwFreeze); g.infinite = p.on (pGwInf);
    wake.process (L, R, n, p.on (pGwOn), g, p (pGwMix), p (pGwDuck), p.on (pGwTails), p.on (pGwKill));
    if (lv && lvPos == 2) level (L, R);

    // --- output
    const float og = db (p (pOutput)), mu = tunerMute ? 0.0f : 1.0f; outG.snapIfFirst (og); muteG.snapIfFirst (mu);
    for (int i = 0; i < n; ++i) { const float v = outG.next (og) * muteG.next (mu); L[i] *= v; R[i] *= v; }
    limiter.process (L, R, n, p.on (pLimit));
    float pl = 0, prr = 0; for (int i = 0; i < n; ++i) { pl = std::max (pl, std::abs (L[i])); prr = std::max (prr, std::abs (R[i])); }
    const float f = std::exp (-(float) n / (float) (0.25 * sr));
    outPeakL = std::max (pl, outPeakL.load() * f); outPeakR = std::max (prr, outPeakR.load() * f);
}

//==============================================================================
void Processor::setNorm (int i, float v) { if (auto* q = params.par[(size_t) i]) { q->beginChangeGesture(); q->setValueNotifyingHost (clamp01 (v)); q->endChangeGesture(); } }

void Processor::timerCallback()
{
    amp.collectGarbage();
    for (size_t c = 0; c < 128; ++c) if (const float v = ccValue[c].exchange (-1.0f); v >= 0) if (const int t = cc[c].load(); t >= 0) params.par[(size_t) t]->setValueNotifyingHost (v);
    amp.setLite ((int) params (pQuality) == 1);
    if (clipHold.load() > 0) --clipHold;
}

void Processor::refreshMaps()
{
    for (int s = 0; s < kNumSlots; ++s)
    {
        const auto i = amp.info (s); const bool ok = amp.isLoaded (s);
        for (size_t k = 0; k < kNumMain; ++k) mapped[(size_t) s][k] = ok ? i.mainMap[k] : -1;
    }
}

int Processor::ccFor (int param) const { for (size_t i = 0; i < 128; ++i) if (cc[i].load() == param) return (int) i; return -1; }
void Processor::clearCc (int param) { for (auto& c : cc) if (c.load() == param) c = -1; }

const std::vector<int>& Processor::sources()
{
    static const std::vector<int> s { pMorph, pGain, pBass, pMiddle, pTreble, pPresence, pResonance, pMaster, pInput, pOutput, pBlend };
    return s;
}

std::vector<std::pair<int, juce::String>> Processor::destinations() const
{
    std::vector<std::pair<int, juce::String>> d;
    auto add = [&] (int i, juce::String n = {}) { d.push_back ({ i, n.isEmpty() ? params.par[(size_t) i]->getName (60) : n }); };
    for (int i : { (int) pMorph, (int) pGain, (int) pBass, (int) pMiddle, (int) pTreble, (int) pPresence, (int) pResonance, (int) pMaster, (int) pGateThr }) add (i);
    for (int i : { (int) pALevel, (int) pAPan, (int) pALow, (int) pAHigh, (int) pAAlign, (int) pBLevel, (int) pBPan, (int) pBLow, (int) pBHigh, (int) pBAlign, (int) pBlend }) add (i);
    for (int s = 0; s < kNumSlots; ++s)
    {
        const auto info = amp.info (s);
        add (slotParam (s, sLevel)); add (slotParam (s, sMix));
        for (int c = 0; c < std::min (kMaxCtl, (int) info.controls.size()); ++c) add (slotParam (s, sCtl0 + c), "Slot " + juce::String (s + 1) + " Model: " + info.controls[(size_t) c].name);
    }
    for (int i : { (int) pDlFb, (int) pDlMix, (int) pDlTime, (int) pGwMix, (int) pGwDecay, (int) pGwA, (int) pGwB, (int) pGwC, (int) pGwTone, (int) pGwFreeze, (int) pGwInf, (int) pOdDrive, (int) pTiBoost, (int) pTiFreq, (int) pLvRed, (int) pChMix }) add (i);
    return d;
}

void Processor::setAssignment (int r, Assignment a)
{
    const auto i = (size_t) r;
    rows[i] = a; live[i].src = -1; live[i].a = a.from; live[i].b = a.to; live[i].c = juce::jlimit (0.2f, 5.0f, a.curve); live[i].dst = a.dest; live[i].src = a.dest >= 0 ? a.source : -1;
}

//==============================================================================
void Processor::loadCapture (int s, const juce::File& f) { amp.loadAsync (s, f, true); if (onChange) onChange(); }

void Processor::loadCaptures (int first, const juce::Array<juce::File>& files)
{
    int s = first;
    for (auto& f : files)
    {
        if (files.size() > 1) { int t = s; while (t < kNumSlots && t > first && (amp.isLoaded (t) || amp.isLoading (t))) ++t; if (t >= kNumSlots) break; s = t; }
        if (s < kNumSlots) loadCapture (s++, f);
    }
}

void Processor::loadAll (const juce::StringArray& paths)
{
    auto isNam = [] (const juce::File& f) { return f.hasFileExtension ("nam;pnam"); };
    juce::Array<juce::File> files;
    for (auto& p : paths)
    {
        const juce::File f (p);
        if (f.isDirectory()) { auto in = f.findChildFiles (juce::File::findFiles, false, "*.nam;*.pnam"); if (in.isEmpty()) in = f.findChildFiles (juce::File::findFiles, true, "*.nam;*.pnam"); in.sort(); files.addArray (in); }
        else if (isNam (f)) files.add (f);
    }
    for (int i = files.size(); --i >= 0;) if (files[i].getFileName().startsWith ("._")) files.remove (i);   // macOS side files on shared drives
    for (size_t k = 0; k < kNumMain; ++k) { ownedBefore[k] = false; for (auto& m : mapped) ownedBefore[k] = ownedBefore[k] || m[k].load() >= 0; }
    skipped = std::max (0, files.size() - kNumSlots);
    if (files.isEmpty()) { batchNote = "No .nam files there"; batchNoteAt = juce::Time::getMillisecondCounter(); }
    else amp.loadBatch (files);
    if (onChange) onChange();
}

void Processor::clearSlot (int s) { amp.clear (s); refreshMaps(); if (onChange) onChange(); }

void Processor::moveSlot (int a, int b)
{
    if (a == b) return;
    const auto pa = amp.info (a).path, pb = amp.info (b).path;
    for (int k = 0; k < kSlotParams; ++k)
    {
        const float va = params.par[(size_t) slotParam (a, k)]->getValue(), vb = params.par[(size_t) slotParam (b, k)]->getValue();
        setNorm (slotParam (a, k), vb); setNorm (slotParam (b, k), va);
    }
    auto put = [&] (int s, const juce::String& p) { if (p.isEmpty()) amp.clear (s); else amp.loadAsync (s, juce::File (p), false); };
    put (a, pb); put (b, pa); refreshMaps(); if (onChange) onChange();
}

void Processor::sortByGain()
{
    struct S { juce::String path; float drive; std::array<float, kSlotParams> v; };
    std::vector<S> l;
    for (int s = 0; s < kNumSlots; ++s)
        if (amp.isLoaded (s))
        {
            const auto i = amp.info (s); S e { i.path, i.gainDb, {} };
            for (int k = 0; k < kSlotParams; ++k) e.v[(size_t) k] = params.par[(size_t) slotParam (s, k)]->getValue();
            l.push_back (e);
        }
    std::stable_sort (l.begin(), l.end(), [] (auto& a, auto& b) { return a.drive < b.drive; });
    for (int s = 0; s < kNumSlots; ++s)
        if (s < (int) l.size()) { for (int k = 0; k < kSlotParams; ++k) setNorm (slotParam (s, k), l[(size_t) s].v[(size_t) k]); amp.loadAsync (s, juce::File (l[(size_t) s].path), false); }
        else { amp.clear (s); for (int k = 0; k < kSlotParams; ++k) setNorm (slotParam (s, k), params.par[(size_t) slotParam (s, k)]->getDefaultValue()); }
    if (onChange) onChange();
}

bool Processor::loadIr (int side, const juce::File& f) { const bool ok = cab.load (side, f); if (onChange) onChange(); return ok; }
void Processor::clearIr (int side) { cab.clear (side); if (onChange) onChange(); }

//==============================================================================
juce::File Processor::library (const juce::String& sub)
{
    auto d = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("NAM KNOB PRO X").getChildFile (sub);
    d.createDirectory(); return d;
}

juce::ValueTree Processor::createState()
{
    auto t = params.state.copyState();
    for (auto* n : { "FILES", "ASSIGN", "MIDI" }) t.removeChild (t.getChildWithName (n), nullptr);
    juce::ValueTree f ("FILES"), a ("ASSIGN"), m ("MIDI");
    for (int s = 0; s < kNumSlots; ++s) if (auto p = amp.info (s).path; p.isNotEmpty()) f.setProperty ("slot" + juce::String (s + 1), p, nullptr);
    f.setProperty ("irA", cab.info[0].path, nullptr); f.setProperty ("irB", cab.info[1].path, nullptr);
    for (auto& r : rows) if (r.source >= 0 && r.dest >= 0)
        a.addChild (juce::ValueTree ("ROW", { { "source", ParamBank::ids()[r.source] }, { "dest", ParamBank::ids()[r.dest] }, { "from", r.from }, { "to", r.to }, { "curve", r.curve } }), -1, nullptr);
    for (int c = 0; c < 128; ++c) if (cc[(size_t) c].load() >= 0) m.addChild (juce::ValueTree ("CC", { { "number", c }, { "param", ParamBank::ids()[cc[(size_t) c].load()] } }), -1, nullptr);
    t.addChild (f, -1, nullptr); t.addChild (a, -1, nullptr); t.addChild (m, -1, nullptr);
    t.setProperty ("version", 1, nullptr); t.setProperty ("presetName", presetName, nullptr); t.setProperty ("view", view, nullptr); t.setProperty ("wakeName", wakeName, nullptr); t.setProperty ("autoMap", autoMap.load(), nullptr); t.setProperty ("tunerRef", tunerRef.load(), nullptr);
    return t;
}

void Processor::applyState (const juce::ValueTree& in, const juce::File& dir)
{
    if (! in.hasType (params.state.state.getType())) return;
    auto t = in.createCopy(); const auto f = t.getChildWithName ("FILES").createCopy(), a = t.getChildWithName ("ASSIGN").createCopy(), m = t.getChildWithName ("MIDI").createCopy();
    for (auto* n : { "FILES", "ASSIGN", "MIDI" }) t.removeChild (t.getChildWithName (n), nullptr);
    // Anything a saved file does not mention goes back to its default, so a preset always sounds the same.
    juce::StringArray seen; for (auto c : t) seen.add (c["id"].toString());
    for (int i = 0; i < pCount; ++i) if (! seen.contains (ParamBank::ids()[i])) t.addChild (juce::ValueTree ("PARAM", { { "id", ParamBank::ids()[i] }, { "value", params.par[(size_t) i]->convertFrom0to1 (params.par[(size_t) i]->getDefaultValue()) } }), -1, nullptr);
    params.state.replaceState (t);
    presetName = t.getProperty ("presetName", "Init"); view = t.getProperty ("view", 1); wakeName = t.getProperty ("wakeName", ""); autoMap = (bool) t.getProperty ("autoMap", true); tunerRef = (float) t.getProperty ("tunerRef", 440.0f);

    auto find = [&] (const juce::String& p, const char* lib)
    {
        if (p.isEmpty()) return juce::File();
        const auto name = p.fromLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf ("\\", false, false);
        if (dir != juce::File()) if (auto c = dir.getChildFile (name); c.existsAsFile()) return c;
        if (juce::File::isAbsolutePath (p)) if (juce::File c (p); c.existsAsFile()) return c;
        const auto hits = library (lib).findChildFiles (juce::File::findFiles, true, name);
        return hits.isEmpty() ? (juce::File::isAbsolutePath (p) ? juce::File (p) : library (lib).getChildFile (name)) : hits[0];
    };
    amp.cancelBatch();
    for (int s = 0; s < kNumSlots; ++s)
    {
        const auto file = find (f["slot" + juce::String (s + 1)].toString(), "Captures");
        if (file == juce::File()) { if (amp.info (s).path.isNotEmpty()) amp.clear (s); }
        else if (! (amp.isLoaded (s) && ! amp.isLoading (s) && amp.info (s).path == file.getFullPathName())) amp.loadAsync (s, file, false);
    }
    for (int s = 0; s < 2; ++s)
    {
        const auto file = find (f[s ? "irB" : "irA"].toString(), "Impulse Responses");
        if (file == juce::File()) { if (cab.info[s].path.isNotEmpty()) cab.clear (s); } else if (cab.info[s].path != file.getFullPathName() || ! cab.info[s].loaded) cab.load (s, file);
    }
    for (int r = 0; r < kRows; ++r)
    {
        Assignment q;
        if (r < a.getNumChildren()) { auto c = a.getChild (r); q = { ParamBank::ids().indexOf (c["source"].toString()), ParamBank::ids().indexOf (c["dest"].toString()), (float) c["from"], (float) c["to"], (float) c.getProperty ("curve", 1.0f) }; }
        setAssignment (r, q);
    }
    for (auto& c : cc) c = -1;
    for (auto c : m) if (const int n = c["number"], i = ParamBank::ids().indexOf (c["param"].toString()); n >= 0 && n < 128 && i >= 0) cc[(size_t) n] = i;
    refreshMaps();
    if (onChange) onChange();
}

void Processor::getStateInformation (juce::MemoryBlock& b) { if (auto x = createState().createXml()) copyXmlToBinary (*x, b); }
void Processor::setStateInformation (const void* d, int n)
{
    auto x = getXmlFromBinary (d, n); if (x == nullptr) return;
    auto t = juce::ValueTree::fromXml (*x);
    if (juce::MessageManager::existsAndIsCurrentThread()) { applyState (t); return; }
    std::pair<Processor*, juce::ValueTree*> c { this, &t };   // some hosts restore from a worker thread
    juce::MessageManager::getInstance()->callFunctionOnMessageThread ([] (void* q) -> void* { auto* x2 = static_cast<std::pair<Processor*, juce::ValueTree*>*> (q); x2->first->applyState (*x2->second); return nullptr; }, &c);
}

bool Processor::savePreset (const juce::File& f)
{
    presetName = f.getFileNameWithoutExtension(); presetFile = f; f.getParentDirectory().createDirectory();
    auto x = createState().createXml(); const bool ok = x != nullptr && x->writeTo (f); if (onChange) onChange(); return ok;
}
bool Processor::loadPreset (const juce::File& f)
{
    auto x = juce::parseXML (f); if (x == nullptr || ! x->hasTagName (params.state.state.getType())) return false;
    const int v = view; applyState (juce::ValueTree::fromXml (*x), f.getParentDirectory()); view = v; presetName = f.getFileNameWithoutExtension(); presetFile = f; if (onChange) onChange(); return true;
}

bool Processor::exportBundle (const juce::File& out, juce::String& err)
{
    auto t = createState(); auto f = t.getChildWithName ("FILES"); juce::ZipFile::Builder z; juce::StringArray used;
    for (int i = 0; i < f.getNumProperties(); ++i)
    {
        const auto key = f.getPropertyName (i); const auto p = f[key].toString(); if (p.isEmpty()) continue;
        const juce::File src (p); if (! src.existsAsFile()) { err = "Missing file: " + src.getFileName(); return false; }
        const auto name = key.toString() + "_" + src.getFileName(); z.addFile (src, 6, name); f.setProperty (key, name, nullptr);
    }
    t.setProperty ("presetName", out.getFileNameWithoutExtension(), nullptr);
    const auto xml = t.createXml()->toString(); z.addEntry (new juce::MemoryInputStream (xml.toRawUTF8(), xml.getNumBytesAsUTF8(), true), 6, "preset.xml", juce::Time::getCurrentTime());
    out.deleteFile(); juce::FileOutputStream os (out); if (! os.openedOk() || ! z.writeToStream (os, nullptr)) { err = "Could not write the file"; return false; }
    return true;
}
bool Processor::importBundle (const juce::File& in, juce::String& err)
{
    juce::ZipFile z (in); const int k = z.getIndexOfFileName ("preset.xml"); if (k < 0) { err = "Not a NAM KNOB PRO X bundle"; return false; }
    const auto name = juce::File::createLegalFileName (in.getFileNameWithoutExtension()); const auto dir = library ("Presets").getChildFile (name); dir.createDirectory();
    for (int i = 0; i < z.getNumEntries(); ++i)
    {
        const auto* e = z.getEntry (i); const auto leaf = juce::File::createLegalFileName (e->filename.fromLastOccurrenceOf ("/", false, false).fromLastOccurrenceOf ("\\", false, false));
        if (leaf.isEmpty() || leaf.startsWith (".") || e->uncompressedSize > 200 * 1024 * 1024) continue;
        std::unique_ptr<juce::InputStream> s (z.createStreamForEntry (i)); const auto dst = dir.getChildFile (i == k ? name + ".nkpx" : leaf);
        dst.deleteFile(); juce::FileOutputStream o (dst); if (s == nullptr || ! o.openedOk()) { err = "Could not unpack " + leaf; return false; } o.writeFromInputStream (*s, -1);
    }
    if (loadPreset (dir.getChildFile (name + ".nkpx"))) return true;
    err = "The preset inside is damaged"; return false;
}

const std::vector<int>& Processor::wakeParams() { static const std::vector<int> v { pGwEngine, pGwDecay, pGwPre, pGwSize, pGwDiff, pGwMod, pGwMix, pGwLow, pGwHigh, pGwLc, pGwHc, pGwWidth, pGwA, pGwB, pGwDuck, pGwC, pGwTone, pGwRate, pGwDrive }; return v; }
Processor::WakeSnap Processor::wakeSnap() const { WakeSnap s; s.name = wakeName; for (int i : wakeParams()) s.v.push_back (params.raw[(size_t) i]->load()); return s; }
void Processor::applyWake (const WakeSnap& s, bool remember)
{
    if (remember) { wakeUndo.push_back (wakeSnap()); if (wakeUndo.size() > 50) wakeUndo.erase (wakeUndo.begin()); wakeRedo.clear(); }
    for (size_t k = 0; k < s.v.size() && k < wakeParams().size(); ++k) { const int i = wakeParams()[k]; setNorm (i, params.par[(size_t) i]->convertTo0to1 (s.v[k])); } wakeName = s.name; if (onChange) onChange();
}
void Processor::wakeStep (bool back) { auto& a = back ? wakeUndo : wakeRedo; auto& b = back ? wakeRedo : wakeUndo; if (a.empty()) return; b.push_back (wakeSnap()); const auto s = a.back(); a.pop_back(); applyWake (s, false); }

void Processor::resetControls()
{
    for (int i = 0; i < pSlot0; ++i) setNorm (i, params.par[(size_t) i]->getDefaultValue());
    for (int s = 0; s < kNumSlots; ++s)
    {
        const auto info = amp.info (s);
        for (int k = 0; k < kSlotParams; ++k)
        {
            float d = params.par[(size_t) slotParam (s, k)]->getDefaultValue();
            if (k == sIr && info.ok) d = info.hasCab ? 0.0f : 1.0f;
            if (k >= sCtl0 && k - sCtl0 < (int) info.controls.size()) d = info.controls[(size_t) (k - sCtl0)].defaultNorm();
            setNorm (slotParam (s, k), d);
        }
    }
    if (onChange) onChange();
}

//==============================================================================
struct Factory { const char* name; std::vector<std::pair<int, float>> v; };
static const std::vector<Factory>& factory()
{
    static const std::vector<Factory> f {
        { "Dry and Direct", {} },
        { "Tight Rhythm", { { pGate, 1 }, { pGateThr, -48 }, { pGateRel, 60 }, { pTiOn, 1 }, { pTiFreq, 170 }, { pTiBoost, 5 }, { pBass, 4.4f }, { pMiddle, 5.4f }, { pPresence, 5.8f }, { pALow, 75 }, { pAHigh, 9500 } } },
        { "Drop Tune Chug", { { pGate, 1 }, { pGateThr, -44 }, { pGateRel, 40 }, { pTiOn, 1 }, { pTiFreq, 240 }, { pTiBoost, 8 }, { pOdOn, 1 }, { pOdDrive, .08f }, { pOdLevel, 4 }, { pOdTone, .6f }, { pResonance, 6.4f }, { pMiddle, 4.6f }, { pALow, 65 }, { pAHigh, 8800 } } },
        { "Scooped Thrash", { { pGate, 1 }, { pGateThr, -50 }, { pTiOn, 1 }, { pTiFreq, 140 }, { pMiddle, 2.8f }, { pBass, 6.2f }, { pTreble, 6.4f }, { pPresence, 6 } } },
        { "Singing Lead", { { pOdOn, 1 }, { pOdDrive, .3f }, { pOdTone, .5f }, { pMiddle, 6.4f }, { pDlOn, 1 }, { pDlMode, 2 }, { pDlTime, 430 }, { pDlFb, .32f }, { pDlMix, .24f }, { pDlDuck, .35f }, { pGwOn, 1 }, { pGwEngine, 2 }, { pGwDecay, 2.4f }, { pGwMix, .18f } } },
        { "Wide Ping-Pong Solo", { { pMiddle, 6 }, { pDlOn, 1 }, { pDlPing, 1 }, { pDlTime, 375 }, { pDlFb, .42f }, { pDlMix, .28f }, { pGwOn, 1 }, { pGwEngine, 1 }, { pGwDecay, 3.2f }, { pGwMix, .2f } } },
        { "Glass Clean", { { pLvOn, 1 }, { pLvRed, .45f }, { pLvGain, 5 }, { pChOn, 1 }, { pChMix, .4f }, { pTreble, 5.8f }, { pGwOn, 1 }, { pGwEngine, 2 }, { pGwDecay, 2 }, { pGwMix, .22f } } },
        { "Surf Tank", { { pBass, 4.6f }, { pTreble, 6 }, { pGwOn, 1 }, { pGwEngine, 3 }, { pGwDecay, 2.6f }, { pGwMix, .38f }, { pGwB, .45f }, { pGwPre, 0 } } },
        { "Halo Ambient", { { pLvOn, 1 }, { pLvRed, .35f }, { pDlOn, 1 }, { pDlMode, 3 }, { pDlTime, 520 }, { pDlFb, .45f }, { pDlDiff, .5f }, { pDlMix, .3f }, { pGwOn, 1 }, { pGwEngine, 8 }, { pGwDecay, 9 }, { pGwMix, .45f }, { pGwA, .6f }, { pGwB, .5f } } },
        { "Slow Mist Swell", { { pGwOn, 1 }, { pGwEngine, 6 }, { pGwDecay, 14 }, { pGwMix, .55f }, { pGwSize, .8f }, { pGwMod, .5f }, { pGwLow, .8f }, { pDlOn, 1 }, { pDlMode, 4 }, { pDlTime, 900 }, { pDlMix, .22f } } },
        { "Tape Graveyard", { { pDlOn, 1 }, { pDlMode, 1 }, { pDlTime, 340 }, { pDlFb, .5f }, { pDlMod, .45f }, { pDlMix, .3f }, { pGwOn, 1 }, { pGwEngine, 9 }, { pGwMix, .3f }, { pGwA, .8f } } },
        { "Severed Gate Room", { { pGwOn, 1 }, { pGwEngine, 10 }, { pGwDecay, .9f }, { pGwMix, .34f }, { pGwA, 0 }, { pGwPre, 0 } } } };
    return f;
}
juce::StringArray Processor::factoryPresets() { juce::StringArray s; for (auto& f : factory()) s.add (f.name); return s; }
void Processor::loadFactory (int i)
{
    if (i < 0 || i >= (int) factory().size()) return;
    // Captures, IRs, slot settings and your knob position stay; everything around them changes.
    for (int k = 0; k < pSlot0; ++k)
    {
        if (k == pMorph || k == pInput || (k >= pLevelMatch && k <= pInChannel) || (k >= pMode && k <= pCurve) || (k >= pOS && k <= pMulti) || k == pPower) continue;
        bool owned = false; if (autoMap && k >= pGain && k <= pResonance) for (auto& s : mapped) owned |= s[(size_t) (k - pGain)].load() >= 0;
        if (! owned) setNorm (k, params.par[(size_t) k]->getDefaultValue());
    }
    for (auto& [k, v] : factory()[(size_t) i].v) setNorm (k, params.par[(size_t) k]->convertTo0to1 (v));
    presetName = factory()[(size_t) i].name; presetFile = juce::File(); if (onChange) onChange();
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
} // namespace nk

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new nk::Processor(); }
