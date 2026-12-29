#pragma once
#include "../DSP/Common.h"
#include <juce_events/juce_events.h>
#include <memory>

namespace nam { class DSP; }

namespace nk
{
constexpr int kNumSlots = 10;
constexpr int kMaxChunk = 256;

constexpr int kMaxCtl = 8;

/** One control that a parametric model declares in its own file. */
struct ModelControl { juce::String name; float min = 0, max = 1, def = 0; juce::StringArray choices; float defaultNorm() const { return max > min ? (def - min) / (max - min) : 0.0f; } };

/** Main amp knobs that can take over a model's own control of the same name. */
enum MainKnob { mkGain, mkBass, mkMiddle, mkTreble, mkPresence, mkResonance, kNumMain };

struct SlotSettings
{
    float levelDb = 0, mix = 1; bool ir = true, mute = false, solo = false, on = true;
    std::array<float, kMaxCtl> ctl {};
};
enum class MorphMode { morph, layer };
struct MorphSettings
{
    float knob = 1; int curve = 1; MorphMode mode = MorphMode::morph;
    bool levelMatch = true, inputMatch = false, keepAllRunning = false, multiCore = true;
    float interfaceDbu = 12;
};

/** What we learn about a capture when it is loaded, by playing a synthetic guitar phrase through it. */
struct CaptureInfo
{
    juce::String name, detail, path, error, architecture, version;
    double modelRate = 48000;
    std::vector<ModelControl> controls;          // empty for ordinary captures
    std::array<int, kNumMain> mainMap { -1, -1, -1, -1, -1, -1 };   // which control each main knob would drive
    bool hasLite = false, knowsInput = false; float inputDbu = 0;
    float matchGain = 1.0f;    // brings the capture to a common loudness
    float drive = 0.0f;        // 0 clean .. 1 fully saturated, for display
    float gainDb = 0.0f;       // how much more it boosts a quiet note than a loud one: the measure used for sorting
    bool hasCab = false;       // a speaker is already baked in
    bool ok = false;
    int engineDelay = 0;
    float phraseLevel = 0.1f;  // loudness of the test phrase itself, so a pedal can be matched to unity
    std::shared_ptr<const std::vector<float>> response, dry;     // band-limited output and input, for time alignment
};

/** The test phrase: palm mutes, open strings and a power chord. */
std::vector<float> guitarPhrase (double sampleRate);

/** One loaded .nam model, resampled to the host rate when needed. */
class NamEngine
{
public:
    NamEngine();
    ~NamEngine();
    static std::unique_ptr<NamEngine> load (const juce::File&, double hostRate, bool lite, CaptureInfo&, bool analyse = true);
    void setControls (const float* norm);         // audio thread, only acts on a change
    int numControls() const;
    void process (const float* in, float* out, int n);
    int latency() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

/** Ten capture slots spread over one gain knob. Empty slots are skipped, neighbours are time-aligned and morphed. */
class WorkerPool;

class MorphAmp : private juce::AsyncUpdater
{
public:
    /** As a pedal it aligns captures to the dry guitar, matches them to unity volume and starts no worker threads. */
    explicit MorphAmp (bool asPedal = false);
    ~MorphAmp() override;

    void prepare (double sr);
    void process (const float* in, float* cabBus, float* directBus, int n, const MorphSettings&, const std::array<SlotSettings, kNumSlots>&);
    float share (int slot) const { return meters[(size_t) slot].load(); }

    // message thread
    void loadAsync (int slot, juce::File, bool userAction);
    /** Loads up to ten captures, sorts them from lowest to highest gain and only then swaps them in, all at once. */
    void loadBatch (const juce::Array<juce::File>&);
    void cancelBatch() { ++batchTicket; batchSize = 0; }
    int batchTotal() const { return batchSize.load(); }          // 0 when no batch is running
    int batchDone() const { return batchCount.load(); }
    std::function<void (const juce::StringArray& failed, int loadedCount)> onBatch;
    static int batchSlot (int index, int count) { return count <= 1 ? 0 : juce::roundToInt ((float) index * (kNumSlots - 1) / (float) (count - 1)); }
    void clear (int slot);
    void setLite (bool);
    void collectGarbage();
    float cpu (int s) const { return slots[(size_t) s].cpu.load(); }
    bool isLoaded (int s) const { return loaded[(size_t) s].load(); }
    bool isLoading (int s) const { return loading[(size_t) s].load() > 0; }
    bool anyLoading() const { for (auto& l : loading) if (l.load() > 0) return true; return false; }
    CaptureInfo info (int s) const { return infos[(size_t) s]; }
    float activity (int s) const { return meters[(size_t) s].load(); }
    bool sounding() const { for (auto& s : slots) if (s.gain > 1.0e-4f) return true; return false; }   // audio thread
    void rest() { for (auto& s : slots) { s.gain = 0; s.warm = 0; s.runningNow = false; } running = 0; for (auto& m : meters) m = 0.0f; }   // audio thread
    void takeSwaps();                     // audio thread: picks up newly loaded captures
    int modelsRunning() const { return running.load(); }
    int latencySamples() const { return latency.load(); }
    double sampleRate() const { return rate; }

    std::function<void (int slot, bool userAction)> onLoaded;
    std::function<void()> onLatency;

private:
    struct Slot
    {
        juce::SpinLock lock;
        std::unique_ptr<NamEngine> active, incoming, trash;
        bool swapWaiting = false;
        DelayLine align;
        std::atomic<int> alignDelay { 0 };
        std::atomic<float> polarity { 1.0f }, match { 1.0f }, inputDbu { -1000.0f }, cpu { 0 };
        std::array<float, kMaxChunk> in {}, out {};
        float gain = 0, route = 1;
        int warm = 0;
        bool runningNow = false;
    };
    struct Done { int slot; int ticket; bool user; std::unique_ptr<NamEngine> eng; CaptureInfo info; };

    struct Batch { int ticket = 0; double rate = 0; bool lite = false; std::vector<Done> items; };
    void finishBatch (Batch&);
    void adopt (Done&);
    void handleAsyncUpdate() override;
    void install (int slot, std::unique_ptr<NamEngine>);
    void realign();
    const bool pedal;

    void runSlot (int);
    friend class WorkerPool;
    double rate = 48000; bool lite = false;
    int chunk = 0; bool keepWarm = false;
    std::array<int, kNumSlots> jobs {};
    std::unique_ptr<WorkerPool> workers;
    std::array<Slot, kNumSlots> slots;
    std::array<CaptureInfo, kNumSlots> infos;
    std::array<std::atomic<bool>, kNumSlots> loaded {};
    std::array<std::atomic<int>, kNumSlots> loading {};
    std::array<int, kNumSlots> tickets {};
    std::array<std::atomic<float>, kNumSlots> meters {};
    std::array<std::array<std::atomic<float>, kNumSlots>, kNumSlots> rho {};
    std::atomic<int> running { 0 }, latency { 0 };
    juce::CriticalSection doneLock;
    std::vector<Done> done;
    std::unique_ptr<Batch> batchReady;
    std::atomic<int> batchSize { 0 }, batchCount { 0 }, batchTicket { 0 };
    juce::ThreadPool pool { 1 };
};
} // namespace nk
