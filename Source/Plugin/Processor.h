#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Params.h"
#include "../DSP/Cab.h"
#include "../DSP/Effects.h"
#include "../DSP/Gravewake.h"

namespace nk
{
/** One line of the assignment editor: a knob, what it moves, and how. */
struct Assignment { int source = -1, dest = -1; float from = 0, to = 1, curve = 1; };

class Processor : public juce::AudioProcessor, private juce::Timer
{
public:
    Processor();
    ~Processor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "NAM KNOB PRO X"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 10; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return presetName; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // --- captures and IRs (message thread)
    void loadCapture (int slot, const juce::File&);
    void loadCaptures (int firstSlot, const juce::Array<juce::File>&);
    /** The top-bar loader: takes files or folders, fills the slots from lowest to highest gain. */
    void loadAll (const juce::StringArray& paths);
    juce::String batchNote;                    // what the last batch did, for the display
    juce::uint32 batchNoteAt = 0;
    juce::StringArray batchFailed;
    void clearSlot (int slot);
    void moveSlot (int from, int to);          // swaps the two slots with all their settings
    void sortByGain();
    bool loadIr (int side, const juce::File&);
    void clearIr (int side);
    MorphAmp amp;
    DualCab cab;

    // --- assignments and MIDI
    static constexpr int kRows = 16;
    std::array<Assignment, kRows> getAssignments() const { return rows; }
    void setAssignment (int row, Assignment);
    static const std::vector<int>& sources();
    std::vector<std::pair<int, juce::String>> destinations() const;
    std::atomic<bool> autoMap { true };
    std::atomic<int> learnTarget { -1 };
    int ccFor (int param) const;
    void clearCc (int param);

    // --- presets
    static juce::File library (const juce::String& sub);
    juce::String presetName { "Init" };
    juce::File presetFile;
    juce::ValueTree createState();
    void applyState (const juce::ValueTree&, const juce::File& searchDir = {});
    bool savePreset (const juce::File&);
    bool loadPreset (const juce::File&);
    bool exportBundle (const juce::File&, juce::String& error);
    bool importBundle (const juce::File&, juce::String& error);
    void resetControls();
    static juce::StringArray factoryPresets();
    void loadFactory (int);
    // --- Gravewake's own presets
    struct WakeSnap { juce::String name; std::vector<float> v; };
    static const std::vector<int>& wakeParams();
    WakeSnap wakeSnap() const;
    void applyWake (const WakeSnap&, bool remember = true);
    void wakeStep (bool back);
    std::vector<WakeSnap> wakeUndo, wakeRedo; juce::String wakeName;
    int view = 1;                              // 0 head only, 1 rack, 2 pedals
    float uiScale = 0;
    std::function<void()> onChange;

    ParamBank params;
    Tuner tuner;
    std::atomic<bool> tunerMute { false };
    std::atomic<float> tunerRef { 440 };
    std::atomic<float> inPeak { 0 }, outPeakL { 0 }, outPeakR { 0 }, gateGain { 1 };
    std::atomic<int> clipHold { 0 };
    Leveler leveler; Gravewake wake; PeakLimiter limiter;
    juce::AudioProcessLoadMeasurer loadMeter;

private:
    void timerCallback() override;
    void chunk (const float* in, float* L, float* R, int n);
    void updateOverrides();
    void refreshMaps();
    void setNorm (int param, float norm);

    std::array<Assignment, kRows> rows;
    struct ARow { std::atomic<int> src { -1 }, dst { -1 }; std::atomic<float> a { 0 }, b { 1 }, c { 1 }; };
    std::array<ARow, kRows> live;
    std::array<int, kRows> lastDst;
    std::array<std::array<std::atomic<int>, kNumMain>, kNumSlots> mapped {};
    std::array<std::atomic<int>, 128> cc {};
    std::array<std::atomic<float>, 128> ccValue {};

    double sr = 48000, bpm = 120;
    Gate gate; ToneStack toneCab, toneDirect; FrontPedals pedals; GraphicEq eq; StudioDelay delay; StereoChorus chorus;
    int skipped = 0;
    std::array<bool, kNumMain> ownedBefore {};   // main knobs that a parametric capture was driving when a batch began
    Smooth inG, gainG, masterG, outG, powerG, muteG;
    std::vector<float> monoIn; juce::AudioBuffer<float> dry;
    DelayLine dryLine[2];
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
} // namespace nk
