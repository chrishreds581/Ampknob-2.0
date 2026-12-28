#pragma once
#include "../Plugin/Processor.h"

namespace nk
{
struct Fonts;
class Content;
class Look : public juce::LookAndFeel_V4 { public: Look(); juce::Font getPopupMenuFont() override; juce::Font getTextButtonFont (juce::TextButton&, int) override; juce::Font getLabelFont (juce::Label&) override; juce::Font getComboBoxFont (juce::ComboBox&) override; };

class Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor (Processor&);
    ~Editor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    void timerCallback() override;
    void relayout (bool resizeWindow);
    void refreshNow();                    // one UI tick, used by the screenshot test
    void openPanel (int which, int slot = 0);

private:
    Processor& proc;
    juce::SharedResourcePointer<Fonts> fonts;
    Look look;
    std::unique_ptr<Content> content;
    juce::TooltipWindow tips { this, 700 };
    bool ready = false;
};
} // namespace nk
