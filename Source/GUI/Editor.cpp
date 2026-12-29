#include "Editor.h"
#include "Widgets.h"
#include "../Plugin/WakePresets.h"

namespace nk
{
constexpr float W = 1240, HEAD = 640, RACK = 512;
constexpr int kLev = 104, kEq = 120, kDly = 120, kGw = 168;
static const char* kAudioGlob = "*.wav;*.aif;*.aiff";
static bool isNam (const juce::String& f) { return f.endsWithIgnoreCase (".nam") || f.endsWithIgnoreCase (".pnam"); }
static bool isIr (const juce::String& f) { return f.endsWithIgnoreCase (".wav") || f.endsWithIgnoreCase (".aif") || f.endsWithIgnoreCase (".aiff"); }

Look::Look()
{
    setColour (juce::PopupMenu::backgroundColourId, col::char1); setColour (juce::PopupMenu::textColourId, col::pale); setColour (juce::PopupMenu::headerTextColourId, col::amber);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::amber); setColour (juce::PopupMenu::highlightedTextColourId, col::char0);
    setColour (juce::TextEditor::backgroundColourId, col::char0); setColour (juce::TextEditor::textColourId, col::pale); setColour (juce::TextEditor::outlineColourId, col::char2); setColour (juce::TextEditor::focusedOutlineColourId, col::amber); setColour (juce::TextEditor::highlightColourId, col::amber.withAlpha (.4f)); setColour (juce::CaretComponent::caretColourId, col::amber);
    setColour (juce::ListBox::backgroundColourId, col::char0); setColour (juce::ScrollBar::thumbColourId, col::char2.brighter (.4f)); setColour (juce::TooltipWindow::backgroundColourId, col::char1); setColour (juce::TooltipWindow::textColourId, col::pale); setColour (juce::TooltipWindow::outlineColourId, col::char2);
    setColour (juce::ResizableWindow::backgroundColourId, col::char1); setColour (juce::ComboBox::backgroundColourId, col::char0); setColour (juce::ComboBox::textColourId, col::pale); setColour (juce::ComboBox::outlineColourId, col::char2); setColour (juce::ComboBox::arrowColourId, col::amber);
    setColour (juce::AlertWindow::backgroundColourId, col::char1); setColour (juce::AlertWindow::textColourId, col::pale); setColour (juce::AlertWindow::outlineColourId, col::char2); setColour (juce::TextButton::buttonColourId, col::char2); setColour (juce::TextButton::textColourOffId, col::pale);
}
juce::Font Look::getPopupMenuFont() { return fSemi (14); }
juce::Font Look::getTextButtonFont (juce::TextButton&, int) { return fSemi (13); }
juce::Font Look::getLabelFont (juce::Label&) { return fSemi (13); }
juce::Font Look::getComboBoxFont (juce::ComboBox&) { return fSemi (13); }

//==============================================================================
struct TunerView : Widget
{
    TunerView (Processor& p) : Widget (p) { setTooltip ("Tuner. Click to mute while you tune, right-click to change the reference pitch."); }
    void tick() override
    {
        if (++div % 2) return; const float f = proc.tuner.detect(); const float ref = proc.tunerRef;
        if (f > 20) { const float m = 69 + 12 * std::log2 (f / ref); const int n = juce::roundToInt (m); const float c = (m - (float) n) * 100; if (n != note) cents = c; else cents += .3f * (c - cents); note = n; hold = 14; } else if (hold > 0) --hold; else note = -1;
        repaint();
    }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1); screen (g, b); static const char* N[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; const Colour gr (0xff7dff9c); const bool ok = note >= 0 && std::abs (cents) < 3; const Colour c = note < 0 ? gr.withAlpha (.35f) : ok ? gr : col::amber;
        text (g, note < 0 ? "-" : N[((note % 12) + 12) % 12] + juce::String (note / 12 - 1), b.withWidth (52), fBold (21), c);
        const float x0 = b.getX() + 62, x1 = b.getRight() - 62, cx = (x0 + x1) / 2, y = b.getCentreY();
        for (int i = -10; i <= 10; ++i) { const float x = cx + (x1 - x0) / 2 * (float) i / 10, h = i == 0 ? 15.0f : i % 5 == 0 ? 10.0f : 6.0f; g.setColour (gr.withAlpha (i == 0 ? .55f : .28f)); g.drawLine (x, y - h, x, y + h * .35f, 1); }
        if (note >= 0) { const float x = cx + (x1 - x0) / 2 * juce::jlimit (-1.0f, 1.0f, cents / 50); g.setColour (c.withAlpha (.3f)); g.fillRect (x - 3.5f, y - 16, 7.0f, 25.0f); g.setColour (c); g.fillRect (x - 1.2f, y - 16, 2.4f, 25.0f); text (g, (cents >= 0 ? "+" : "") + juce::String (juce::roundToInt (cents)) + " ct", { cx - 30, b.getBottom() - 14, 60, 12 }, fMono (8), c); }
        auto r = b.removeFromRight (56); text (g, proc.tunerMute ? "MUTED" : "TUNER", r.removeFromTop (r.getHeight() * .5f).translated (0, 3), fSemi (10, .05f), proc.tunerMute ? col::red : gr.withAlpha (.8f)); text (g, "A " + juce::String (juce::roundToInt (proc.tunerRef.load())), r.translated (0, -3), fMono (8.5f), gr.withAlpha (.7f));
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu()) { proc.tunerMute = ! proc.tunerMute; repaint(); return; }
        juce::PopupMenu m; for (int f = 430; f <= 446; f += 2) m.addItem (f, "A = " + juce::String (f) + " Hz", true, juce::roundToInt (proc.tunerRef.load()) == f); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [p = &proc] (int r) { if (r > 0) p->tunerRef = (float) r; });
    }
    int note = -1, hold = 0, div = 0; float cents = 0;
};

struct CpuView : Widget
{
    CpuView (Processor& p) : Widget (p) { setTooltip ("Real time used by the audio engine, and how many captures are running right now."); }
    void tick() override { const float v = (float) proc.loadMeter.getLoadAsProportion(); const int n = proc.modelsRunning(); sm += .15f * (v - sm); if (++div % 8 == 0 || n != models) { models = n; repaint(); } }
    void paint (Graphics& g) override { auto b = getLocalBounds().toFloat().reduced (1); screen (g, b); auto t = b.reduced (7, 3); text (g, "CPU " + juce::String (juce::roundToInt (sm * 100)) + "%", t, fSemi (12), sm > .8f ? col::red : col::amber, juce::Justification::centredLeft); text (g, juce::String (models) + (models == 1 ? " model" : " models"), t, fSemi (12), col::amber, juce::Justification::centredRight); g.setColour (col::char2); g.fillRect (b.getX() + 6, b.getBottom() - 5, b.getWidth() - 12, 2.0f); g.setColour (sm > .8f ? col::red : col::amber); g.fillRect (b.getX() + 6, b.getBottom() - 5, (b.getWidth() - 12) * clamp01 (sm), 2.0f); }
    float sm = 0; int models = 0, div = 0;
};

struct Meter : Widget
{
    Meter (Processor& p, bool in) : Widget (p), input (in) { setTooltip (in ? "Input level into the amp. The lamp lights when the signal clips." : "Output level after the limiter."); }
    void tick() override { const float a = input ? proc.inPeak.load() : proc.outPeakL.load(), b = input ? a : proc.outPeakR.load(); const bool c = input && proc.clipHold > 0; if (std::abs (a - la) + std::abs (b - lb) > 1e-4f || c != clip) { la = a; lb = b; clip = c; repaint(); } }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1); screen (g, b, 3); auto r = b.reduced (4, 3.5f); if (input) { led (g, r.getRight() - 3, r.getCentreY(), 3, col::red, clip ? 1.0f : 0.0f); r.removeFromRight (12); } const float n = 28;
        for (int ch = 0; ch < (input ? 1 : 2); ++ch) { const float v = clamp01 ((toDb (ch ? lb : la) + 54) / 54), h = input ? r.getHeight() : r.getHeight() / 2 - .7f, y = r.getY() + (float) ch * (h + 1.4f); for (int i = 0; i < (int) n; ++i) { const float f = (float) i / n; const Colour c = f > .92f ? col::red : f > .76f ? col::amber : Colour (0xff6fe08a); g.setColour (f < v ? c : c.withAlpha (.13f)); g.fillRect (r.getX() + r.getWidth() * f, y, r.getWidth() / n - 1.2f, h); } }
    }
    bool input, clip = false; float la = 0, lb = 0;
};

/** Top-bar loader for a whole set of captures: click to choose, or drop files or a folder. */
struct LoadAll : Widget, juce::FileDragAndDropTarget
{
    LoadAll (Processor& p) : Widget (p) { setTitle ("Load 10 NAMs"); setWantsKeyboardFocus (true); setMouseCursor (juce::MouseCursor::PointingHandCursor); setTooltip ("Choose up to ten captures, or drop them here. They replace the current set and are placed from lowest gain in slot 1 to highest in slot 10."); }
    void tick() override { const int k = proc.amp.batchTotal() * 100 + proc.amp.batchDone(); if (k != key) { key = k; repaint(); } }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.5f); const int n = proc.amp.batchTotal(), d = proc.amp.batchDone(); const bool over = isMouseOver() || hot;
        g.setColour (juce::Colours::black.withAlpha (.35f)); g.fillRoundedRectangle (b.translated (0, 1.6f), 5); g.setGradientFill ({ col::amber.brighter (over ? .35f : .12f), 0, b.getY(), col::amber.darker (over ? .15f : .35f), 0, b.getBottom(), false }); g.fillRoundedRectangle (b, 5);
        if (n > 0) { screen (g, b, 5); g.setColour (col::amber.withAlpha (.85f)); g.fillRoundedRectangle (b.reduced (6).removeFromBottom (5).withWidth ((b.getWidth() - 12) * std::max (.04f, (float) d / (float) n)), 2); text (g, "LOADING " + juce::String (std::min (n, d + 1)) + " OF " + juce::String (n), b.withTrimmedBottom (10), fBold (13, .03f), col::amber); return; }
        g.setColour (juce::Colours::black.withAlpha (.7f)); g.drawRoundedRectangle (b, 5, 1.1f); g.setColour (juce::Colours::white.withAlpha (.4f)); g.drawLine (b.getX() + 4, b.getY() + 1.4f, b.getRight() - 4, b.getY() + 1.4f, 1); const Colour ink (0xff241503);
        text (g, "LOAD 10 NAMS", b.withTrimmedBottom (b.getHeight() * .36f).translated (0, 2), fBold (15.5f, .02f), ink); text (g, hot ? "let go to load" : "sorts low to high gain", b.withTrimmedTop (b.getHeight() * .56f).translated (0, -2), fSemi (10.2f), ink.withAlpha (.85f)); if (hot || hasKeyboardFocus (false)) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (b.reduced (1), 4, 1.6f); }
    }
    void mouseUp (const juce::MouseEvent& e) override { if (getLocalBounds().contains (e.getPosition())) browse(); }
    bool keyPressed (const juce::KeyPress& k) override { if (k == juce::KeyPress::spaceKey || k == juce::KeyPress::returnKey) { browse(); return true; } return false; }
    void browse()
    {
        if (proc.amp.batchTotal() > 0) return; juce::File start; for (int i = 0; i < kNumSlots && start == juce::File(); ++i) if (const auto q = proc.amp.info (i).path; q.isNotEmpty()) start = juce::File (q).getParentDirectory(); if (! start.isDirectory()) start = Processor::library ("Captures");
        int fl = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems;
       #if JUCE_MAC
        fl |= juce::FileBrowserComponent::canSelectDirectories;
       #endif
        ch = std::make_unique<juce::FileChooser> ("Choose up to 10 NAM captures (hold Shift or Cmd/Ctrl to pick several)", start, "*.nam;*.pnam"); ch->launchAsync (fl, [w = juce::Component::SafePointer<LoadAll> (this)] (const juce::FileChooser& c) { if (! w || c.getResults().isEmpty()) return; juce::StringArray s; for (auto& f : c.getResults()) s.add (f.getFullPathName()); w->proc.loadAll (s); });
    }
    static bool wants (const juce::StringArray& f) { for (auto& s : f) if (isNam (s) || juce::File (s).isDirectory()) return true; return false; }
    bool isInterestedInFileDrag (const juce::StringArray& f) override { return wants (f); }
    void fileDragEnter (const juce::StringArray&, int, int) override { hot = true; repaint(); } void fileDragExit (const juce::StringArray&) override { hot = false; repaint(); }
    void filesDropped (const juce::StringArray& f, int, int) override { hot = false; repaint(); proc.loadAll (f); }
    std::unique_ptr<juce::FileChooser> ch; bool hot = false; int key = -1;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override { return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::button, juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this] { browse(); })); }
};

struct Readout : Widget
{
    Readout (Processor& p) : Widget (p) {}
    void tick() override
    {
        juce::String s; bool any = false, bad = false; const bool layer = proc.params.on (pMode); juce::StringArray n;
        for (int i = 0; i < kNumSlots; ++i) { any |= proc.amp.isLoaded (i) || proc.amp.isLoading (i); bad |= ! proc.amp.isLoaded (i) && proc.amp.info (i).error.isNotEmpty(); if (proc.amp.isLoaded (i) && proc.amp.share (i) > .02f) n.add (layer ? juce::String (i + 1) : juce::String (i + 1) + "  " + proc.amp.info (i).name); }
        const bool note = proc.batchNote.isNotEmpty() && juce::Time::getMillisecondCounter() - proc.batchNoteAt < 7000;
        s = proc.amp.batchTotal() > 0 ? "Measuring gain, capture " + juce::String (std::min (proc.amp.batchTotal(), proc.amp.batchDone() + 1)) + " of " + juce::String (proc.amp.batchTotal()) : proc.matchTotal() > 0 ? "Matching volumes, " + juce::String (std::min (proc.matchTotal(), proc.matchDone() + 1)) + " of " + juce::String (proc.matchTotal()) : note ? proc.batchNote : proc.amp.anyLoading() ? "Loading capture..." : ! any && bad ? "Those captures could not be loaded" : ! any ? "Drop a .nam capture on any slot to begin" : n.isEmpty() ? "No active capture" : layer ? "Layering slots " + n.joinIntoString (" + ") : n.joinIntoString ("   >   "); if (s != t) { t = s; repaint(); }
    }
    void paint (Graphics& g) override { auto b = getLocalBounds().toFloat().reduced (1); screen (g, b); g.setFont (fSemi (13)); g.setColour (col::amber); g.drawFittedText (t, b.reduced (8, 0).toNearestInt(), juce::Justification::centred, 1, .7f); }
    juce::String t;
};

//==============================================================================
struct IrDrop : Widget, juce::FileDragAndDropTarget
{
    IrDrop (Processor& p, int s) : Widget (p), side (s) { setTooltip ("Drop a WAV or AIFF impulse response here, or click to browse."); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void refresh() { repaint(); }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1); screen (g, b, 3); const auto& i = proc.cab.info[side]; auto r = b.reduced (5, 3);
        if (hot) { g.setColour (col::amber); g.drawRoundedRectangle (b, 3, 1.6f); }
        if (i.error.isNotEmpty()) { text (g, i.name, r.removeFromTop (17), fSemi (11), col::red); g.setFont (fMed (9.5f)); g.drawFittedText (i.error, r.toNearestInt(), juce::Justification::centred, 2); return; }
        if (! i.loaded) { text (g, side == 0 ? "Built-in 4x12" : "Drop a cab IR", r.withTrimmedBottom (r.getHeight() * .42f), fSemi (11.5f), side == 0 ? col::pale : col::pale.withAlpha (.7f)); text (g, side == 0 ? "drop a cab IR to replace" : "WAV or AIFF", r.withTrimmedTop (r.getHeight() * .52f), fMed (9.5f), col::pale.withAlpha (.5f)); return; }
        g.setFont (fSemi (11)); g.setColour (col::amber); g.drawFittedText (i.name, r.removeFromTop (15).toNearestInt(), juce::Justification::centred, 1, .7f); text (g, i.detail, r.removeFromBottom (11), fMed (8.6f), col::pale.withAlpha (.6f));
        juce::Path p; const float my = r.getCentreY(); for (size_t k = 0; k < i.wave.size(); ++k) { const float x = r.getX() + r.getWidth() * (float) k / (float) i.wave.size(), y = my - i.wave[k] * r.getHeight() * .5f; if (k == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); } g.setColour (col::pale.withAlpha (.85f)); g.strokePath (p, juce::PathStrokeType (1));
    }
    bool isInterestedInFileDrag (const juce::StringArray& f) override { return f.size() == 1 && isIr (f[0]); }
    void fileDragEnter (const juce::StringArray&, int, int) override { hot = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { hot = false; repaint(); }
    void filesDropped (const juce::StringArray& f, int, int) override { hot = false; proc.loadIr (side, juce::File (f[0])); }
    void mouseUp (const juce::MouseEvent&) override { browse(); }
    void browse() { const auto cur = juce::File (proc.cab.info[side].path); ch = std::make_unique<juce::FileChooser> ("Load a cabinet impulse response", cur.existsAsFile() ? cur : Processor::library ("Impulse Responses"), kAudioGlob); ch->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [w = juce::Component::SafePointer<IrDrop> (this)] (const juce::FileChooser& c) { if (w && c.getResult().existsAsFile()) w->proc.loadIr (w->side, c.getResult()); }); }
    int side; bool hot = false; std::unique_ptr<juce::FileChooser> ch;
};

struct SlotView : Widget, juce::FileDragAndDropTarget, juce::DragAndDropTarget
{
    SlotView (Processor& p, int s) : Widget (p), slot (s), level (p, slotParam (s, sLevel), "LEVEL", Knob::silver), ir (p, "IR", Button::tiny, slotParam (s, sIr)), m (p, "M", Button::tiny, slotParam (s, sMute), col::red), so (p, "S", Button::tiny, slotParam (s, sSolo), Colour (0xffffe15a)), on (p, "ON", Button::tiny, slotParam (s, sOn), col::aqua), ld (p, "LOAD", Button::plate), ed (p, "EDIT", Button::plate), x (p, "X", Button::plate)
    {
        level.onDark = true; for (auto* w : std::initializer_list<Widget*> { &level, &ir, &m, &so, &on, &ld, &ed, &x }) addAndMakeVisible (w);
        ir.setTooltip ("Send this capture through the cab IRs. Turn it off for captures that already include a cab; it is set for you when you load."); m.setTooltip ("Mute"); so.setTooltip ("Solo"); on.setTooltip ("Off removes this capture from the morph and frees its CPU."); ed.setTooltip ("Model controls, layer amount, file details and order."); x.setTooltip ("Unload");
        ld.onClick = [this] { browse(); }; x.onClick = [this] { proc.clearSlot (slot); }; ed.onClick = [this] { if (onEdit) onEdit (slot); };
    }
    void resized() override { ir.setBounds (24, 6, 26, 16); on.setBounds (getWidth() - 34, 6, 26, 16); level.setBounds (getWidth() / 2 - 24, 72, 48, 54); m.setBounds (8, 88, 18, 18); so.setBounds (getWidth() - 26, 88, 18, 18); const int y = getHeight() - 26; ld.setBounds (6, y, 44, 20); ed.setBounds (52, y, 36, 20); x.setBounds (90, y, getWidth() - 96, 20); }
    void tick() override { for (auto* w : std::initializer_list<Widget*> { &level, &ir, &m, &so, &on }) w->tick(); const float s = proc.amp.isLoaded (slot) ? std::min (1.0f, proc.amp.share (slot)) : 0; const bool l = proc.amp.isLoading (slot); const int c = juce::roundToInt (proc.amp.cpu (slot) * 100); if (std::abs (s - share) > .004f || l != loading || (++div % 10 == 0 && c != cpu)) { share = s; loading = l; cpu = c; repaint(); } }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.5f); const auto i = proc.amp.info (slot); const bool act = proc.amp.isLoaded (slot) && share > .01f;
        if (act) { g.setColour (col::amber.withAlpha (.22f * share)); g.fillRoundedRectangle (b.expanded (1.5f), 5); } screen (g, b, 4); if (act || hot) { g.setColour (hot ? col::aqua : col::amber.withAlpha (.25f + .75f * share)); g.drawRoundedRectangle (b.reduced (.6f), 4, 1.5f); }
        text (g, juce::String (slot + 1), { 5, 5, 18, 18 }, fBold (slot == 9 ? 12.5f : 14.5f), col::pale); auto r = RectF (6, 26, b.getWidth() - 9, 27);
        g.setColour (Colour (0xff050506)); g.fillRoundedRectangle (6, 26, (float) getWidth() - 12, 43, 2);
        if (loading) text (g, "loading...", { 6, 32, (float) getWidth() - 12, 24 }, fSemi (12), col::amber);
        else if (i.path.isEmpty()) text (g, "empty", { 6, 34, (float) getWidth() - 12, 24 }, fSemi (12), col::pale.withAlpha (.45f));
        else if (! i.ok)
        {
            juce::Graphics::ScopedSaveState clip (g); g.reduceClipRegion (6, 26, getWidth() - 12, 43); g.setFont (fSemi (11)); g.setColour (col::pale); g.drawText (i.name, 9, 27, getWidth() - 18, 14, juce::Justification::centred, true);
            juce::AttributedString t; t.setJustification (juce::Justification::centred); t.append (i.error.length() > 60 ? juce::String ("Could not load. Press EDIT for details") : i.error, fMed (9.6f), col::red); t.draw (g, { 9, 41, (float) getWidth() - 18, 27 });
        }
        else { g.setFont (fSemi (11.3f)); g.setColour (col::amber); g.drawFittedText (i.name, r.reduced (2, 0).toNearestInt(), juce::Justification::centred, 2, .75f); text (g, i.detail, { 6, 54, (float) getWidth() - 12, 13 }, fMed (9.6f), i.controls.empty() ? col::pale.withAlpha (.7f) : col::aqua); }
        if (cpu > 0) text (g, juce::String (cpu) + "%", { 5, 109, 28, 12 }, fMed (9), col::pale.withAlpha (.55f), juce::Justification::centredLeft);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (e.getDistanceFromDragStart() > 8 && proc.amp.info (slot).path.isNotEmpty()) if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this); c && ! c->isDragAndDropActive()) c->startDragging (slot, this); }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (onEdit) onEdit (slot); }
    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.isInt() && (int) d.description != slot; }
    void itemDragEnter (const SourceDetails&) override { hot = true; repaint(); } void itemDragExit (const SourceDetails&) override { hot = false; repaint(); }
    void itemDropped (const SourceDetails& d) override { hot = false; proc.moveSlot ((int) d.description, slot); repaint(); }
    bool isInterestedInFileDrag (const juce::StringArray& f) override { for (auto& s : f) if (isNam (s)) return true; return false; }
    void fileDragEnter (const juce::StringArray&, int, int) override { hot = true; repaint(); } void fileDragExit (const juce::StringArray&) override { hot = false; repaint(); }
    void filesDropped (const juce::StringArray& f, int, int) override { hot = false; juce::Array<juce::File> a; for (auto& s : f) if (isNam (s)) a.add (juce::File (s)); proc.loadCaptures (slot, a); repaint(); }
    void browse() { const auto cur = juce::File (proc.amp.info (slot).path); ch = std::make_unique<juce::FileChooser> ("Load NAM captures (pick several to fill the next slots)", cur.existsAsFile() ? cur : Processor::library ("Captures"), "*.nam;*.pnam"); ch->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems, [w = juce::Component::SafePointer<SlotView> (this)] (const juce::FileChooser& c) { if (w && ! c.getResults().isEmpty()) w->proc.loadCaptures (w->slot, c.getResults()); }); }
    int slot, cpu = 0, div = 0; float share = -1; bool loading = false, hot = false; Knob level; Button ir, m, so, on, ld, ed, x; std::unique_ptr<juce::FileChooser> ch; std::function<void (int)> onEdit;
};

//==============================================================================
struct Fader : Widget
{
    Fader (Processor& p, int i, juce::String l) : Widget (p), id (i), label (std::move (l)) { setTitle (label + " Hz"); setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
    juce::RangedAudioParameter& par() const { return *proc.params.par[(size_t) id]; }
    void tick() override { const float v = proc.params.norm (id); if (std::abs (v - last) > 1e-4f) { last = v; repaint(); if (onMove) onMove(); } }
    void paint (Graphics& g) override
    {
        const float w = (float) getWidth(), cx = w / 2, h = (float) getHeight() - 26, y = 8 + (1 - std::max (0.0f, last)) * h; g.setColour (juce::Colours::black.withAlpha (.85f)); g.fillRoundedRectangle (cx - 1.7f, 6, 3.4f, h + 4, 1.7f); g.setColour (juce::Colours::white.withAlpha (.1f)); g.drawLine (cx + 2.4f, 7, cx + 2.4f, h + 9);
        const float kw = std::min (24.0f, w - 3); g.setColour (juce::Colours::black.withAlpha (.5f)); g.fillRoundedRectangle (cx - kw / 2, y - 3.5f, kw, 10, 2); g.setGradientFill ({ Colour (0xfff8f6f0), 0, y - 5, Colour (0xff77756f), 0, y + 5, false }); g.fillRoundedRectangle (cx - kw / 2, y - 5, kw, 10, 2); g.setColour (col::char0); g.fillRect (cx - kw / 2 + 1, y - .7f, kw - 2, 1.4f);
        const bool o = isMouseOverOrDragging(); g.setFont (fSemi (w < 24 ? 8.0f : 9.5f)); g.setColour (o ? col::amber : col::pale); g.drawFittedText (o ? juce::String (par().convertFrom0to1 (par().getValue()), 1) : label, 0, getHeight() - 13, getWidth(), 12, juce::Justification::centred, 1, .6f);
    }
    void go (const juce::MouseEvent& e) { par().setValueNotifyingHost (clamp01 (1 - (e.position.y - 8) / ((float) getHeight() - 26))); }
    void mouseDown (const juce::MouseEvent& e) override { par().beginChangeGesture(); go (e); } void mouseDrag (const juce::MouseEvent& e) override { go (e); } void mouseUp (const juce::MouseEvent&) override { par().endChangeGesture(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { par().setValueNotifyingHost (par().getDefaultValue()); }
    int id; juce::String label; float last = -1; std::function<void()> onMove;
};
struct EqCurve : Widget
{
    using Widget::Widget;
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1); screen (g, b, 3); auto r = b.reduced (6, 8); const bool on = proc.params.on (pEqOn), fine = proc.params.on (pEqFine); const int N = fine ? 31 : 10; std::array<Biquad, 31> f; for (int k = 0; k < N; ++k) f[(size_t) k].peak (96000, GraphicEq::freq (fine, k), GraphicEq::q (fine), proc.params ((fine ? pEq31 : pEq10) + k));
        g.setColour (juce::Colours::white.withAlpha (.08f)); for (double q : { 50., 100., 200., 500., 1000., 2000., 5000., 10000. }) { const float x = r.getX() + r.getWidth() * (float) (std::log10 (q / 20) / 3); g.drawVerticalLine ((int) x, r.getY(), r.getBottom()); } g.drawHorizontalLine ((int) r.getCentreY(), r.getX(), r.getRight());
        juce::Path p; for (int i = 0; i <= 90; ++i) { const double hz = 20 * std::pow (1000.0, i / 90.0); double d = 0; for (int k = 0; k < N; ++k) d += f[(size_t) k].magnitudeDb (hz, 96000); const float x = r.getX() + r.getWidth() * (float) i / 90, y = r.getCentreY() - (float) juce::jlimit (-16.0, 16.0, d) / 16 * r.getHeight() / 2; if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
        g.setColour (col::amber.withAlpha (on ? .25f : .1f)); g.strokePath (p, juce::PathStrokeType (5)); g.setColour (col::amber.withAlpha (on ? 1.0f : .45f)); g.strokePath (p, juce::PathStrokeType (1.8f)); if (! on) text (g, "BYPASS", { b.getX() + 6, b.getY() + 3, 50, 11 }, fSemi (8.5f, .05f), col::amber, juce::Justification::centredLeft);
    }
    void tick() override { const bool o = proc.params.on (pEqOn), f = proc.params.on (pEqFine); if (o != a || f != c) { a = o; c = f; repaint(); } } bool a = false, c = false;
};
struct VuView : Widget
{
    VuView (Processor& p) : Widget (p) { setTooltip ("Click to switch between gain reduction and output level."); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void mouseDown (const juce::MouseEvent&) override { out = ! out; repaint(); }
    void tick() override { const float t = ! proc.params.on (pLvOn) ? (out ? -20.0f : 0.0f) : out ? proc.leveler.outLevel.load() + 14 : -proc.leveler.gr.load(); const float n = pos (juce::jlimit (-20.0f, 3.0f, t)); v += .22f * (n - v); if (std::abs (v - shown) > .002f) { shown = v; repaint(); } }
    static float pos (float d) { return std::pow (std::pow (10.0f, d / 20) / std::pow (10.0f, .15f), .8f); }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1); g.setColour (col::char0); g.fillRoundedRectangle (b, 4); auto r = b.reduced (4); g.setGradientFill ({ Colour (0xfffff3d2), r.getCentreX(), r.getBottom(), Colour (0xffd9c08a), r.getCentreX(), r.getY() - 20, true }); g.fillRoundedRectangle (r, 2); g.saveState(); g.reduceClipRegion (r.toNearestInt());
        const float cx = r.getCentreX(), cy = r.getBottom() + 34, R = r.getHeight() + 14; auto at = [&] (float p, float q) { const float t = -.86f + 1.72f * p; return juce::Point<float> (cx + q * std::sin (t), cy - q * std::cos (t)); };
        juce::Path a, h; a.addCentredArc (cx, cy, R, R, 0, -.86f, -.86f + 1.72f * pos (0), true); h.addCentredArc (cx, cy, R, R, 0, -.86f + 1.72f * pos (0), .86f, true); g.setColour (col::char1); g.strokePath (a, juce::PathStrokeType (1.2f)); g.setColour (Colour (0xffc92c1c)); g.strokePath (h, juce::PathStrokeType (3));
        for (float d : { -20.f, -10.f, -7.f, -5.f, -3.f, -2.f, -1.f, 0.f, 1.f, 2.f, 3.f }) { g.setColour (d > 0 ? Colour (0xffc92c1c) : col::char1); g.drawLine ({ at (pos (d), R), at (pos (d), R + 5) }, 1); if (d == -20 || d == -10 || d == -5 || d == -3 || d == 0 || d == 3) { const auto q = at (pos (d), R + 11); text (g, (d > 0 ? "+" : "") + juce::String ((int) d), { q.x - 12, q.y - 5, 24, 10 }, fSemi (8.5f), d > 0 ? Colour (0xffc92c1c) : col::char1); } }
        text (g, "VU", { cx - 20, r.getBottom() - 33, 40, 14 }, fSemi (11, .1f), col::char1); text (g, out ? "OUTPUT" : "GAIN REDUCTION", { cx - 50, r.getBottom() - 20, 100, 11 }, fSemi (7.5f, .1f), col::char1); g.setColour (Colour (0xff1a1a1a)); g.drawLine ({ { cx, cy }, at (shown, R + 3) }, 1.5f); g.restoreState();
        g.setGradientFill ({ juce::Colours::white.withAlpha (.35f), r.getX(), r.getY(), juce::Colours::transparentWhite, r.getX() + 60, r.getCentreY(), false }); g.fillRoundedRectangle (r.withHeight (r.getHeight() * .5f), 2);
    }
    bool out = false; float v = .7f, shown = .7f;
};
struct DelayView : Widget
{
    using Widget::Widget; juce::String a, b;
    void tick() override { auto& p = proc.params; const bool s = p.on (pDlSync); const juce::String x = s ? p.par[pDlNote]->getCurrentValueAsText() : juce::String (juce::roundToInt (p (pDlTime))), y = p.par[pDlMode]->getCurrentValueAsText().toUpperCase() + "   FB " + juce::String (juce::roundToInt (p (pDlFb) * 100)) + "%"; if (x != a || y != b) { a = x; b = y; repaint(); } }
    void paint (Graphics& g) override { auto r = getLocalBounds().toFloat().reduced (1); screen (g, r); text (g, a, r.withTrimmedBottom (22).withTrimmedRight (34), fMono (25), col::aqua, juce::Justification::centredRight); text (g, proc.params.on (pDlSync) ? "NOTE" : "ms", r.withTrimmedBottom (18).removeFromRight (30).translated (-3, 5), fSemi (10), col::aqua.withAlpha (.8f), juce::Justification::centredLeft); text (g, b, r.removeFromBottom (20), fMono (8.6f), col::aqua.withAlpha (.75f)); }
};
/** Shows the shape of the current engine's tail and lights up with the live reverb level. */
struct WakeView : Widget
{
    WakeView (Processor& p) : Widget (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); setTooltip ("Click to browse Gravewake presets."); } std::function<void()> onOpen; void mouseUp (const juce::MouseEvent&) override { if (onOpen) onOpen(); } float lv = 0, key = -1;
    void tick() override { auto& p = proc.params; lv += .25f * (std::min (1.0f, proc.wake.meter.load() * 2.2f) - lv); float k = p (pGwEngine) * 100; for (int i = pGwDecay; i <= pGwInf; ++i) k += p (i) * (1 + .13f * (float) i); if (std::abs (k - key) > 1e-3f || lv > .003f || live) { key = k; live = lv > .003f; repaint(); } } bool live = false;
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1); screen (g, b); auto& p = proc.params; const int e = (int) p (pGwEngine); const auto& in = gwEngines()[(size_t) e]; auto r = b.reduced (10, 7); auto top = r.removeFromTop (24); const float T = p (pGwDecay); const bool fz = p.on (pGwFreeze) || p.on (pGwInf);
        text (g, in.name, top, fBold (19, .06f), col::violet.brighter (.3f), juce::Justification::centredLeft); text (g, p.on (pGwFreeze) ? "FREEZE" : fz ? "INFINITE" : juce::String (T, T < 10 ? 2 : 1) + " s", top, fMono (15), fz ? col::aqua : col::violet, juce::Justification::centredRight); auto sub = r.removeFromTop (12); text (g, proc.wakeName.isEmpty() ? juce::String (in.kind).toUpperCase() + "  -  CLICK FOR PRESETS" : proc.wakeName.toUpperCase(), sub.withTrimmedRight (60), fSemi (9.5f, .1f), col::pale.withAlpha (.6f), juce::Justification::centredLeft); text (g, "PRE " + juce::String (juce::roundToInt (p (pGwPre))) + " ms", sub, fMono (8), col::pale.withAlpha (.6f), juce::Justification::centredRight);
        juce::Random q (e * 77 + 5); const float x0 = r.getX() + p (pGwPre) / 500 * 26, wd = r.getRight() - x0, base = r.getBottom(), tl = std::log2 (1 + T) / 5;
        for (int i = 0; i < 74; ++i)
        {
            const float u = (float) i / 74; float env = fz ? .72f : std::exp (-u / std::max (.03f, tl) * 1.9f); if (e == 4) env *= std::min (1.0f, u * 5 / (.3f + p (pGwA) * 2)); if (e == 5) env = std::min (1.0f, u * 9 / (.5f + 2 * p (pGwA))) * env * 1.4f; if (e == 10) { const float s = p (pGwA) * 2, len = .25f + tl; const float v = u / len; env = v > 1 ? 0 : s < 1 ? 1 + s * (std::sin (kPi * v) - 1) : std::sin (kPi * v) * (2 - s) + v * v * (s - 1); } if (e == 9) env *= std::fmod (u * 9, 1.0f) < .3f ? 1.0f : .35f; if (e == 11) env = q.nextFloat() > .55f ? env : env * .1f;
            const float h = std::max (1.0f, r.getHeight() * std::min (1.0f, env) * (.5f + .5f * q.nextFloat())), x = x0 + wd * u; const Colour c = col::violet.interpolatedWith (col::pale, .3f * (1 - u)); g.setColour (c.withAlpha (p.on (pGwOn) ? .35f + .65f * lv : .22f)); g.fillRect (x, base - h, std::max (1.0f, wd / 74 - 1.7f), h);
        }
    }
};

//==============================================================================
struct Panel : Widget
{
    Panel (Processor& p, juce::String t) : Widget (p), title (std::move (t)), close (p, "DONE", Button::plate) { addAndMakeVisible (close); close.onClick = [this] { setVisible (false); }; setWantsKeyboardFocus (true); }
    bool keyPressed (const juce::KeyPress& k) override { if (k == juce::KeyPress::escapeKey) { setVisible (false); return true; } return false; }
    void paint (Graphics& g) override { auto b = getLocalBounds().toFloat().reduced (1); g.setColour (juce::Colours::black.withAlpha (.5f)); g.fillRoundedRectangle (b.translated (0, 2), 8); g.setGradientFill ({ Colour (0xff2b2c31), 0, 0, Colour (0xff17181b), 0, b.getBottom(), false }); g.fillRoundedRectangle (b, 8); g.setColour (col::amber.withAlpha (.8f)); g.drawRoundedRectangle (b, 8, 1.4f); text (g, title, { 20, 12, 700, 26 }, fBold (18, .03f), col::pale, juce::Justification::centredLeft); }
    void resized() override { close.setBounds (getWidth() - 92, 14, 76, 26); }
    void mouseDown (const juce::MouseEvent&) override {}
    virtual void refresh() {}
    juce::String title; Button close;
};

struct SlotPanel : Panel
{
    SlotPanel (Processor& p) : Panel (p, "Slot"), mix (p, slotParam (0, sMix), "LAYER AMOUNT", Knob::silver), level (p, slotParam (0, sLevel), "LEVEL", Knob::silver), left (p, "< MOVE", Button::plate), right (p, "MOVE >", Button::plate), rev (p, "SHOW FILE", Button::plate)
    {
        for (auto* k : { &mix, &level }) { k->onDark = true; addAndMakeVisible (k); } for (auto* b : { &left, &right, &rev }) addAndMakeVisible (b);
        left.onClick = [this] { if (slot > 0) { proc.moveSlot (slot, slot - 1); show (slot - 1); } }; right.onClick = [this] { if (slot < 9) { proc.moveSlot (slot, slot + 1); show (slot + 1); } }; rev.onClick = [this] { juce::File (proc.amp.info (slot).path).revealToUser(); };
        for (int i = 0; i < kMaxCtl; ++i) { auto* k = ctl.add (new Knob (p, slotParam (0, sCtl0 + i), "", Knob::silver, col::aqua)); k->onDark = true; addChildComponent (k); }
    }
    void show (int s) { slot = s; title = "Slot " + juce::String (s + 1); mix.retarget (slotParam (s, sMix)); level.retarget (slotParam (s, sLevel)); refresh(); setVisible (true); toFront (true); }
    void refresh() override
    {
        info = proc.amp.info (slot); left.setEnabled (slot > 0); right.setEnabled (slot < 9); const int n = std::min (kMaxCtl, (int) info.controls.size());
        for (int i = 0; i < kMaxCtl; ++i)
        {
            auto* k = ctl[i]; k->setVisible (info.ok && i < n); if (i >= n) continue; const auto c = info.controls[(size_t) i]; k->label = c.name.toUpperCase(); k->retarget (slotParam (slot, sCtl0 + i)); k->defaultNorm = [c] { return c.defaultNorm(); };
            const int st = c.choices.size(); k->snap = st > 1 ? std::function<float (float)> ([st] (float v) { return std::round (v * (float) (st - 1)) / (float) (st - 1); }) : nullptr;
            k->custom = [c, st] (float v) { return st > 0 ? c.choices[juce::jlimit (0, st - 1, juce::roundToInt (v * (float) (st - 1)))] : juce::String (c.min + v * (c.max - c.min), 2); };
        }
        repaint();
    }
    void resized() override { Panel::resized(); level.setBounds (24, 62, 74, 88); mix.setBounds (112, 62, 80, 88); left.setBounds (24, 166, 80, 24); right.setBounds (112, 166, 80, 24); rev.setBounds (24, 196, 168, 24); for (int i = 0; i < kMaxCtl; ++i) ctl[i]->setBounds (232 + (i % 4) * 108, 92 + (i / 4) * 104, 92, 94); }
    void paint (Graphics& g) override
    {
        Panel::paint (g); g.setColour (juce::Colours::white.withAlpha (.1f)); g.drawVerticalLine (212, 56, (float) getHeight() - 20);
        if (info.path.isEmpty()) { text (g, "This slot is empty. Load a capture to see its details here.", { 232, 60, 460, 24 }, fSemi (14), col::pale.withAlpha (.7f), juce::Justification::centredLeft); return; }
        if (! info.ok) { text (g, info.name, { 232, 56, 460, 22 }, fSemi (15), col::red, juce::Justification::centredLeft); g.setFont (fMed (13)); g.setColour (col::pale); g.drawFittedText (info.error, 232, 84, 460, 90, juce::Justification::topLeft, 5); return; }
        juce::String kn; static const char* nm[] = { "Gain", "Bass", "Middle", "Treble", "Presence", "Resonance" }; juce::StringArray u; for (size_t k = 0; k < kNumMain; ++k) if (info.mainMap[k] >= 0) u.add (nm[k]);
        text (g, info.name, { 232, 52, 460, 20 }, fSemi (15), col::amber, juce::Justification::centredLeft);
        text (g, info.architecture + " " + info.version + "   " + juce::String (info.modelRate / 1000, 1) + " kHz   " + (info.hasCab ? "cab included" : "direct, no cab") + "   drive " + juce::String (juce::roundToInt (info.drive * 100)) + "%" + (info.hasLite ? "   Full + Lite" : "") + (info.knowsInput ? "   input " + juce::String (info.inputDbu, 1) + " dBu" : ""), { 232, 71, 470, 16 }, fMed (11.5f), col::pale.withAlpha (.75f), juce::Justification::centredLeft);
        if (info.controls.empty()) { g.setFont (fMed (13)); g.setColour (col::pale.withAlpha (.75f)); g.drawFittedText ("This is a fixed capture: one amp setting, with no knobs of its own. The main Gain and tone knobs shape it from the outside. Load a parametric NAM and its real controls appear here.", 232, 104, 440, 80, juce::Justification::topLeft, 4); }
        else text (g, u.isEmpty() ? "" : "Driven by the main " + u.joinIntoString (", ") + (u.size() > 1 ? " knobs" : " knob") + (proc.autoMap ? "" : " when auto-map is on"), { 232, (float) getHeight() - 30, 460, 16 }, fMed (11.5f), col::aqua, juce::Justification::centredLeft);
        if (info.controls.size() > kMaxCtl) text (g, "Only the first 8 controls are shown; the rest stay at their defaults.", { 232, (float) getHeight() - 16, 460, 14 }, fMed (10.5f), col::pale.withAlpha (.6f), juce::Justification::centredLeft);
    }
    void tick() override { for (auto* k : ctl) if (k->isVisible()) k->tick(); mix.tick(); level.tick(); }
    int slot = 0; CaptureInfo info; Knob mix, level; Button left, right, rev; juce::OwnedArray<Knob> ctl;
};

struct AssignPanel : Panel
{
    struct Cell : Widget
    {
        Cell (Processor& p, AssignPanel& o, int r, int c) : Widget (p), owner (o), row (r), cell (c) { setMouseCursor (c < 2 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::UpDownResizeCursor); }
        void paint (Graphics& g) override
        {
            auto b = getLocalBounds().toFloat().reduced (1); screen (g, b, 3); const auto a = proc.getAssignments()[(size_t) row]; juce::String t; const bool live = a.source >= 0 && a.dest >= 0;
            if (cell == 0) t = a.source < 0 ? "Pick a knob" : proc.params.par[(size_t) a.source]->getName (40); else if (cell == 1) { t = "Pick what it moves"; if (a.dest >= 0) { t = proc.params.par[(size_t) a.dest]->getName (50); for (auto& d : proc.destinations()) if (d.first == a.dest) t = d.second; } }
            else if (cell < 4) t = a.dest < 0 ? "-" : proc.params.par[(size_t) a.dest]->getText (cell == 2 ? a.from : a.to, 20); else t = std::abs (a.curve - 1) < .03f ? "Linear" : juce::String (a.curve, 2);
            g.setFont (fSemi (12)); g.setColour (live ? (cell < 2 ? col::amber : col::pale) : col::pale.withAlpha (.45f)); g.drawFittedText (t, b.reduced (7, 0).toNearestInt(), cell < 2 ? juce::Justification::centredLeft : juce::Justification::centred, 1, .7f);
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            start = proc.getAssignments()[(size_t) row]; y0 = e.position.y; if (cell > 1) return; juce::PopupMenu m; m.addItem (1, "None");
            if (cell == 0) for (int s : Processor::sources()) m.addItem (s + 10, proc.params.par[(size_t) s]->getName (40), true, s == start.source);
            else { juce::PopupMenu sub[kNumSlots], ped[kPedals], cabm, fx; bool any[kNumSlots] {}; for (auto& d : proc.destinations()) { if (d.first >= pPed0) { const int s = (d.first - pPed0) / kPedParams; ped[s].addItem (d.first + 10, d.second, true, d.first == start.dest); } else if (d.first >= pSlot0) { const int s = (d.first - pSlot0) / kSlotParams; sub[s].addItem (d.first + 10, d.second, true, d.first == start.dest); any[s] = true; } else if (d.first >= pCab && d.first <= pBlend) cabm.addItem (d.first + 10, d.second, true, d.first == start.dest); else if (d.first > pBlend) fx.addItem (d.first + 10, d.second, true, d.first == start.dest); else m.addItem (d.first + 10, d.second, true, d.first == start.dest); } m.addSeparator(); m.addSubMenu ("Cab IRs", cabm); m.addSubMenu ("Pedals and rack", fx); for (int s = 0; s < kPedals; ++s) m.addSubMenu ("NAM pedal " + juce::String (s + 1), ped[s]); for (int s = 0; s < kNumSlots; ++s) if (any[s]) m.addSubMenu ("Slot " + juce::String (s + 1) + (proc.amp.isLoaded (s) ? "   " + proc.amp.info (s).name : ""), sub[s]); }
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [w = juce::Component::SafePointer<Cell> (this)] (int r) { if (! w || r == 0) return; auto a = w->proc.getAssignments()[(size_t) w->row]; (w->cell == 0 ? a.source : a.dest) = r == 1 ? -1 : r - 10; w->proc.setAssignment (w->row, a); w->owner.repaint(); });
        }
        void mouseDrag (const juce::MouseEvent& e) override { if (cell < 2) return; auto a = start; const float d = (y0 - e.position.y) / 160; if (cell == 2) a.from = clamp01 (a.from + d); else if (cell == 3) a.to = clamp01 (a.to + d); else a.curve = juce::jlimit (.2f, 5.0f, a.curve * std::pow (4.0f, d)); proc.setAssignment (row, a); repaint(); }
        void mouseDoubleClick (const juce::MouseEvent&) override { auto a = proc.getAssignments()[(size_t) row]; if (cell == 2) a.from = 0; if (cell == 3) a.to = 1; if (cell == 4) a.curve = 1; if (cell > 1) { proc.setAssignment (row, a); repaint(); } }
        AssignPanel& owner; int row, cell; Assignment start; float y0 = 0;
    };
    AssignPanel (Processor& p) : Panel (p, "Knob assignments"), autoM (p, "PARAMETRIC AUTO-MAP", Button::lamp, -1, col::aqua)
    {
        for (int r = 0; r < Processor::kRows; ++r) { for (int c = 0; c < 5; ++c) addAndMakeVisible (cells.add (new Cell (p, *this, r, c))); auto* f = flips.add (new Button (p, "FLIP", Button::plate)); f->onClick = [this, r] { auto a = proc.getAssignments()[(size_t) r]; std::swap (a.from, a.to); proc.setAssignment (r, a); repaint(); }; addAndMakeVisible (f); auto* x = flips.add (new Button (p, "X", Button::plate)); x->onClick = [this, r] { proc.setAssignment (r, {}); repaint(); }; addAndMakeVisible (x); }
        addAndMakeVisible (autoM); autoM.get = [this] { return proc.autoMap.load(); }; autoM.onClick = [this] { proc.autoMap = ! proc.autoMap; }; autoM.setTooltip ("When a parametric model has a Gain, Bass, Middle, Treble, Presence or Resonance control, the matching main knob drives it directly.");
    }
    void resized() override { Panel::resized(); autoM.setBounds (getWidth() - 290, 14, 184, 26); const int xs[] = { 20, 190, 520, 612, 704 }, ws[] = { 164, 324, 86, 86, 76 }; for (int r = 0; r < Processor::kRows; ++r) { const int y = 88 + r * 29; for (int c = 0; c < 5; ++c) cells[r * 5 + c]->setBounds (xs[c], y, ws[c], 26); flips[r * 2]->setBounds (788, y + 2, 48, 22); flips[r * 2 + 1]->setBounds (840, y + 2, 26, 22); } }
    void paint (Graphics& g) override { Panel::paint (g); text (g, "One knob can move several things: give it more than one row. Drag a range or curve up and down.", { 20, 40, 640, 18 }, fMed (12), col::pale.withAlpha (.7f), juce::Justification::centredLeft); const char* h[] = { "KNOB", "MOVES", "FROM", "TO", "CURVE" }; const float xs[] = { 22, 192, 520, 612, 704 }, ws[] = { 164, 324, 86, 86, 76 }; for (int i = 0; i < 5; ++i) text (g, h[i], { xs[i], 68, ws[i], 16 }, fSemi (10.5f, .06f), col::pale.withAlpha (.6f), i < 2 ? juce::Justification::centredLeft : juce::Justification::centred); }
    void tick() override { autoM.tick(); }
    juce::OwnedArray<Cell> cells; juce::OwnedArray<Button> flips; Button autoM;
};

struct PresetPanel : Panel, juce::ListBoxModel
{
    PresetPanel (Processor& p) : Panel (p, "Presets"), save (p, "SAVE AS...", Button::plate), exp (p, "EXPORT WITH FILES...", Button::plate), imp (p, "IMPORT...", Button::plate), dir (p, "OPEN FOLDER", Button::plate)
    {
        list.setModel (this); list.setRowHeight (25); addAndMakeVisible (list); for (auto* b : { &save, &exp, &imp, &dir }) addAndMakeVisible (b); save.onClick = [this] { saveAs(); }; dir.onClick = [] { Processor::library ("Presets").revealToUser(); };
        exp.onClick = [this] { ch = std::make_unique<juce::FileChooser> ("Export this preset with its captures and IRs", juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile (proc.presetName + ".nkpbundle"), "*.nkpbundle"); ch->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [w = juce::Component::SafePointer<PresetPanel> (this)] (const juce::FileChooser& c) { if (! w || c.getResult() == juce::File()) return; juce::String e; w->msg = w->proc.exportBundle (c.getResult().withFileExtension ("nkpbundle"), e) ? "Exported " + c.getResult().getFileName() : e; w->repaint(); }); };
        imp.onClick = [this] { ch = std::make_unique<juce::FileChooser> ("Import a preset", juce::File::getSpecialLocation (juce::File::userDesktopDirectory), "*.nkpbundle;*.nkpx"); ch->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [w = juce::Component::SafePointer<PresetPanel> (this)] (const juce::FileChooser& c) { const auto f = c.getResult(); if (! w || ! f.existsAsFile()) return; juce::String e; if (f.hasFileExtension ("nkpbundle")) w->msg = w->proc.importBundle (f, e) ? "Imported " + f.getFileNameWithoutExtension() : e; else { const auto d = Processor::library ("Presets").getNonexistentChildFile (f.getFileNameWithoutExtension(), ".nkpx"); w->msg = f.copyFileTo (d) && w->proc.loadPreset (d) ? "Imported " + d.getFileNameWithoutExtension() : "That file is not a preset"; } w->refresh(); }); };
    }
    void saveAs() { ch = std::make_unique<juce::FileChooser> ("Save preset", Processor::library ("Presets").getChildFile (proc.presetName + ".nkpx"), "*.nkpx"); ch->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [w = juce::Component::SafePointer<PresetPanel> (this)] (const juce::FileChooser& c) { if (! w || c.getResult() == juce::File()) return; w->msg = w->proc.savePreset (c.getResult().withFileExtension ("nkpx")) ? "Saved" : "Could not write the file"; w->refresh(); }); }
    void refresh() override { files = Processor::library ("Presets").findChildFiles (juce::File::findFiles, true, "*.nkpx"); files.sort(); fac = Processor::factoryPresets(); list.updateContent(); list.repaint(); repaint(); }
    int getNumRows() override { return 2 + fac.size() + std::max (1, files.size()); }
    void paintListBoxItem (int r, Graphics& g, int w, int h, bool) override
    {
        const auto b = RectF (12, 0, (float) w - 20, (float) h); const int u = r - fac.size() - 2; if (r == 0 || u == -1) { text (g, r == 0 ? "FACTORY  (keeps your captures and IRs)" : "YOURS", b, fSemi (10.5f, .06f), col::amber, juce::Justification::centredLeft); return; }
        const auto n = u < 0 ? fac[r - 1] : files.isEmpty() ? juce::String ("Nothing saved yet") : files[u].getFileNameWithoutExtension(); const bool cur = n == proc.presetName; if (cur) { g.setColour (col::amber.withAlpha (.18f)); g.fillRoundedRectangle (b.expanded (6, -1), 3); } text (g, n, b, fSemi (13.5f), u >= 0 && files.isEmpty() ? col::pale.withAlpha (.4f) : cur ? col::amber : col::pale, juce::Justification::centredLeft);
    }
    void listBoxItemClicked (int r, const juce::MouseEvent& e) override
    {
        const int u = r - fac.size() - 2; if (r > 0 && u < -1) { proc.loadFactory (r - 1); list.repaint(); } if (u < 0 || u >= files.size()) return; const auto f = files[u];
        if (! e.mods.isPopupMenu()) { msg = proc.loadPreset (f) ? "" : "Could not read that preset"; list.repaint(); repaint(); return; } juce::PopupMenu m; m.addItem (1, "Show file"); m.addItem (2, "Move to trash"); m.showMenuAsync (juce::PopupMenu::Options(), [w = juce::Component::SafePointer<PresetPanel> (this), f] (int q) { if (q == 1) f.revealToUser(); if (q == 2 && w) { f.moveToTrash(); w->refresh(); } });
    }
    void resized() override { Panel::resized(); list.setBounds (20, 52, getWidth() - 250, getHeight() - 72); const int x = getWidth() - 212; save.setBounds (x, 56, 192, 28); exp.setBounds (x, 90, 192, 28); imp.setBounds (x, 124, 192, 28); dir.setBounds (x, 158, 192, 28); }
    void paint (Graphics& g) override { Panel::paint (g); g.setFont (fMed (12)); g.setColour (col::pale.withAlpha (.65f)); g.drawFittedText ("Export packs the captures and IRs into one file, so the sound opens on another computer.", getWidth() - 212, 196, 192, 60, juce::Justification::topLeft, 4); g.setColour (col::aqua); g.drawFittedText (msg, getWidth() - 212, 262, 192, 60, juce::Justification::topLeft, 3); }
    juce::ListBox list; Button save, exp, imp, dir; juce::Array<juce::File> files; juce::StringArray fac; juce::String msg; std::unique_ptr<juce::FileChooser> ch;
};

/** Gravewake's preset browser: 312 factory sounds plus the player's own. */
struct WakePanel : Panel, juce::ListBoxModel
{
    struct Row { juce::String name, cat; int engine; Processor::WakeSnap snap; juce::File file; };
    WakePanel (Processor& p) : Panel (p, "Gravewake presets"), save (p, "SAVE...", Button::plate), undo (p, "UNDO", Button::plate), redo (p, "REDO", Button::plate), ab (p, "A / B", Button::plate), fav (p, "FAVORITES", Button::lamp, -1, col::violet), tails (p, "TAILS", Button::lamp, pGwTails, col::violet), kill (p, "KILL DRY", Button::lamp, pGwKill, col::violet)
    {
        list.setModel (this); list.setRowHeight (24); addAndMakeVisible (list); for (auto* b : { &save, &undo, &redo, &ab, &fav, &tails, &kill }) addAndMakeVisible (b); addAndMakeVisible (search); search.setFont (fSemi (13)); search.setTextToShowWhenEmpty ("Search", col::pale.withAlpha (.4f)); search.onTextChange = [this] { filter(); };
        addAndMakeVisible (cat); addAndMakeVisible (eng); cat.addItem ("Every style", 1); juce::StringArray cs; for (auto& f : wakeFactory()) cs.addIfNotAlreadyThere (f.category); cs.add ("Yours"); for (int i = 0; i < cs.size(); ++i) cat.addItem (cs[i], i + 2); eng.addItem ("Every engine", 1); for (int i = 0; i < 12; ++i) eng.addItem (juce::String (gwEngines()[(size_t) i].name) + "  " + gwEngines()[(size_t) i].kind, i + 2); cat.setSelectedId (1, juce::dontSendNotification); eng.setSelectedId (1, juce::dontSendNotification); cat.onChange = eng.onChange = [this] { filter(); };
        fav.get = [this] { return favOnly; }; fav.onClick = [this] { favOnly = ! favOnly; filter(); }; undo.onClick = [this] { proc.wakeStep (true); list.repaint(); }; redo.onClick = [this] { proc.wakeStep (false); list.repaint(); };
        ab.label = [this] { return juce::String (onB ? "NOW: B" : "NOW: A"); }; ab.setTooltip ("Two scratch settings. Switch to hear one against the other."); ab.onClick = [this] { auto cur = proc.wakeSnap(); auto& other = onB ? a : b; (onB ? b : a) = cur; if (! other.v.empty()) proc.applyWake (other); onB = ! onB; ab.repaint(); list.repaint(); };
        save.onClick = [this] { ch = std::make_unique<juce::FileChooser> ("Save this reverb", Processor::library ("Gravewake").getChildFile ((proc.wakeName.isEmpty() ? juce::String ("My reverb") : proc.wakeName.replaceCharacter (':', ' ')) + ".gwake"), "*.gwake"); ch->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [w = juce::Component::SafePointer<WakePanel> (this)] (const juce::FileChooser& c) { if (! w || c.getResult() == juce::File()) return; const auto f = c.getResult().withFileExtension ("gwake"); write (w->proc, f); w->proc.wakeName = f.getFileNameWithoutExtension(); w->refresh(); }); };
    }
    static bool write (Processor& p, const juce::File& f) { juce::XmlElement x ("GRAVEWAKE"); const auto s = p.wakeSnap(); for (size_t i = 0; i < s.v.size(); ++i) x.setAttribute (ParamBank::ids()[Processor::wakeParams()[i]], (double) s.v[i]); return x.writeTo (f); }
    static bool read (Processor& p, const juce::File& f, Processor::WakeSnap& s) { auto x = juce::parseXML (f); if (! x || ! x->hasTagName ("GRAVEWAKE")) return false; s = {}; s.name = f.getFileNameWithoutExtension(); for (int i : Processor::wakeParams()) s.v.push_back ((float) x->getDoubleAttribute (ParamBank::ids()[i], p.params.par[(size_t) i]->convertFrom0to1 (p.params.par[(size_t) i]->getDefaultValue()))); return true; }
    static juce::File favFile() { return Processor::library ("Gravewake").getChildFile ("favorites.txt"); }
    void refresh() override { favs = juce::StringArray::fromLines (favFile().loadFileAsString()); favs.removeEmptyStrings(); all.clear(); for (auto& f : Processor::library ("Gravewake").findChildFiles (juce::File::findFiles, true, "*.gwake")) { Row q { f.getFileNameWithoutExtension(), "Yours", 0, {}, f }; if (read (proc, f, q.snap)) { q.engine = juce::roundToInt (q.snap.v[0]); all.push_back (q); } } for (auto& f : wakeFactory()) all.push_back ({ f.name, f.category, f.engine, f.snap, {} }); filter(); }
    void filter() { shown.clear(); const auto t = search.getText().trim(); const int e = eng.getSelectedId() - 2; const auto c = cat.getSelectedId() > 1 ? cat.getText() : juce::String(); for (size_t i = 0; i < all.size(); ++i) { auto& q = all[i]; if ((e < 0 || q.engine == e) && (c.isEmpty() || q.cat == c) && (t.isEmpty() || q.name.containsIgnoreCase (t) || q.cat.containsIgnoreCase (t)) && (! favOnly || favs.contains (q.name))) shown.push_back (i); } list.updateContent(); list.repaint(); repaint(); }
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int r, Graphics& g, int w, int h, bool) override { if (r >= (int) shown.size()) return; auto& q = all[shown[(size_t) r]]; const bool cur = q.name == proc.wakeName, f = favs.contains (q.name); if (cur) { g.setColour (col::violet.withAlpha (.2f)); g.fillRect (0, 0, w, h); } juce::Path st; st.addStar ({ 15, (float) h / 2 }, 5, 3, 6.5f); g.setColour (f ? col::amber : col::pale.withAlpha (.25f)); if (f) g.fillPath (st); else g.strokePath (st, juce::PathStrokeType (1)); text (g, q.name, { 30, 0, (float) w - 170, (float) h }, fSemi (13.5f), cur ? col::violet.brighter (.3f) : col::pale, juce::Justification::centredLeft); text (g, q.cat, { (float) w - 150, 0, 138, (float) h }, fMed (11.5f), col::pale.withAlpha (.5f), juce::Justification::centredRight); }
    void listBoxItemClicked (int r, const juce::MouseEvent& e) override { if (r >= (int) shown.size()) return; auto& q = all[shown[(size_t) r]]; if (e.x < 28) { if (favs.contains (q.name)) favs.removeString (q.name); else favs.add (q.name); favFile().replaceWithText (favs.joinIntoString ("\n")); filter(); return; } go (r); }
    void selectedRowsChanged (int) override {} void returnKeyPressed (int r) override { go (r); }
    void go (int r) { if (r < 0 || r >= (int) shown.size()) return; auto& p = *proc.params.par[pGwOn]; if (p.getValue() < .5f) p.setValueNotifyingHost (1); proc.applyWake (all[shown[(size_t) r]].snap); list.repaint(); }
    void resized() override { Panel::resized(); search.setBounds (20, 50, 190, 26); cat.setBounds (218, 50, 160, 26); eng.setBounds (386, 50, 170, 26); fav.setBounds (564, 50, 100, 26); list.setBounds (20, 86, getWidth() - 40, getHeight() - 134); int x = 20; for (auto [b, w] : { std::pair<Button*, int> { &save, 74 }, { &undo, 64 }, { &redo, 64 }, { &ab, 84 }, { &tails, 80 }, { &kill, 96 } }) { b->setBounds (x, getHeight() - 38, w, 26); x += w + 8; } }
    void paint (Graphics& g) override { Panel::paint (g); text (g, juce::String ((int) shown.size()) + " sounds", { (float) getWidth() - 150, (float) getHeight() - 36, 130, 22 }, fMed (12), col::pale.withAlpha (.6f), juce::Justification::centredRight); }
    void tick() override { undo.setEnabled (! proc.wakeUndo.empty()); redo.setEnabled (! proc.wakeRedo.empty()); for (auto* q : { &fav, &tails, &kill }) q->tick(); }
    juce::ListBox list; juce::TextEditor search; juce::ComboBox cat, eng; Button save, undo, redo, ab, fav, tails, kill; std::vector<Row> all; std::vector<size_t> shown; juce::StringArray favs; bool favOnly = false, onB = false; Processor::WakeSnap a, b; std::unique_ptr<juce::FileChooser> ch;
};

struct SetupPanel : Panel
{
    SetupPanel (Processor& p) : Panel (p, "Setup"), iface (p, pInterface, "INTERFACE", Knob::silver), ch (p, pInChannel), q (p, pQuality), e (p, pMulti), os (p, pOS), lib (p, "OPEN CAPTURE FOLDER", Button::plate) { iface.onDark = true; for (auto* w : std::initializer_list<Widget*> { &iface, &ch, &q, &e, &os, &lib }) addAndMakeVisible (w); lib.onClick = [] { Processor::library ("Captures").revealToUser(); }; }
    void resized() override { Panel::resized(); ch.setBounds (24, 74, 150, 26); q.setBounds (24, 134, 150, 26); e.setBounds (24, 194, 150, 26); os.setBounds (24, 254, 150, 26); iface.setBounds (46, 300, 84, 90); lib.setBounds (24, getHeight() - 44, 190, 26); }
    void tick() override { for (auto* w : std::initializer_list<Widget*> { &iface, &ch, &q, &e, &os }) w->tick(); }
    void paint (Graphics& g) override
    {
        Panel::paint (g); auto row = [&] (float y, const char* a, const char* b) { text (g, a, { 24, y - 19, 300, 16 }, fSemi (10.5f, .06f), col::amber, juce::Justification::centredLeft); g.setFont (fMed (12.5f)); g.setColour (col::pale.withAlpha (.8f)); g.drawFittedText (b, 192, (int) y - 8, getWidth() - 216, 44, juce::Justification::centredLeft, 3, 1); };
        row (74, "INPUT CHANNEL", "Which side of a stereo input your guitar is on."); row (134, "MODEL QUALITY", "Lite uses the small network inside A2 captures that have one. Other captures are not affected."); row (194, "ENGINE MODE", "Efficient uses one core. Multi-core shares three or more running captures between cores. Keep all warm runs every active capture, so jumps are instant and CPU use is highest."); row (254, "PEDAL OVERSAMPLING", "Cleans up the overdrive pedal. Captures always run at the rate they were trained at."); row (330, "", "Interface input level for a full-scale signal, from your interface's spec sheet. Used by Input Match, for captures that state their own level.");
    }
    Knob iface; Choice ch, q, e, os; Button lib;
};

//==============================================================================
struct Backdrop : juce::Component
{
    Backdrop (Processor& p) : proc (p) { setInterceptsMouseClicks (false, false); setBufferedToImage (true); }
    static void metal (Graphics& g, RectF r, Colour a, Colour b, float grain, int seed)
    {
        g.setGradientFill ({ a, r.getX(), r.getY(), b, r.getX(), r.getBottom(), false }); g.fillRect (r); juce::Random q (seed); for (float y = r.getY(); y < r.getBottom(); y += 1) { const float v = q.nextFloat() - .5f; g.setColour ((v > 0 ? juce::Colours::white : juce::Colours::black).withAlpha (std::abs (v) * grain)); const float x = r.getX() + q.nextFloat() * r.getWidth() * .5f; g.fillRect (x, y, r.getWidth() * (.3f + .7f * q.nextFloat()), 1.0f); g.setColour ((v > 0 ? juce::Colours::black : juce::Colours::white).withAlpha (std::abs (v) * grain * .6f)); g.fillRect (r.getX(), y, r.getWidth(), 1.0f); }
        juce::ColourGradient s (juce::Colours::white.withAlpha (.16f), r.getX(), r.getY(), juce::Colours::white.withAlpha (0.0f), r.getRight(), r.getY(), false); s.addColour (.32, juce::Colours::white.withAlpha (0.0f)); s.addColour (.55, juce::Colours::white.withAlpha (.13f)); s.addColour (.8, juce::Colours::black.withAlpha (.04f)); g.setGradientFill (s); g.fillRect (r);
    }
    void title (Graphics& g, const char* s, float cx, float y, Colour c = col::ink) { text (g, s, { cx - 100, y, 200, 16 }, fSemi (12.5f, .1f), c); }
    void unit (Graphics& g, float y, float h, Colour a, Colour b, const char* name, const char* sub, Colour accent, int seed)
    {
        const RectF r (14, y, W - 28, h - 4); g.setColour (juce::Colours::black); g.fillRoundedRectangle (r.expanded (2), 4); metal (g, r, a, b, .16f, seed); g.setColour (juce::Colours::white.withAlpha (.22f)); g.drawLine (r.getX(), r.getY() + .7f, r.getRight(), r.getY() + .7f, 1); g.setColour (juce::Colours::black.withAlpha (.5f)); g.drawLine (r.getX(), r.getBottom() - .7f, r.getRight(), r.getBottom() - .7f, 1.4f);
        for (float x : { 44.0f, W - 44 }) { g.setColour (juce::Colours::black.withAlpha (.35f)); g.fillRect (x, r.getY() + 3, 1.0f, r.getHeight() - 6); g.setColour (juce::Colours::white.withAlpha (.12f)); g.fillRect (x + 1, r.getY() + 3, 1.0f, r.getHeight() - 6); } for (float x : { 29.0f, W - 29 }) for (float yy : { r.getY() + 15, r.getBottom() - 15 }) screw (g, x, yy, 5.5f, x * .3f + yy);
        text (g, "VFXA", { 58, y + 9, 100, 11 }, fBold (9.5f, .14f), accent, juce::Justification::centredLeft); text (g, name, { 58, y + 20, 170, 24 }, fBold (20, .03f), col::pale, juce::Justification::centredLeft); text (g, sub, { 58, y + 43, 170, 12 }, fSemi (9.8f, .08f), col::pale.withAlpha (.75f), juce::Justification::centredLeft);
    }
    void paint (Graphics& g) override
    {
        const auto all = getLocalBounds().toFloat(); g.fillAll (Colour (0xff141416)); juce::Random q (3); for (int i = 0; i < 5200; ++i) { const float x = q.nextFloat() * all.getWidth(), y = q.nextFloat() * all.getHeight(); if (y > 16 && y < all.getHeight() - 14 && x > 16 && x < all.getWidth() - 16) continue; g.setColour ((q.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (.1f)); g.fillEllipse (x, y, 1.8f, 1.4f); }
        const RectF h (12, 12, W - 24, HEAD - 20); g.setColour (juce::Colours::black); g.fillRoundedRectangle (h.expanded (3), 7); { juce::Graphics::ScopedSaveState s (g); juce::Path p; p.addRoundedRectangle (h, 5); g.reduceClipRegion (p); metal (g, h, Colour (0xffd6d3cc), Colour (0xffb3b0a9), .11f, 11); } g.setColour (juce::Colours::white.withAlpha (.75f)); g.drawRoundedRectangle (h.reduced (1), 5, 1.2f); g.setColour (juce::Colours::black.withAlpha (.4f)); g.drawRoundedRectangle (h, 5, 1);
        for (auto p : { juce::Point<float> (22, 22), { W - 22, 22 }, { 22, HEAD - 18 }, { W - 22, HEAD - 18 } }) screw (g, p.x, p.y, 4.6f, p.x + p.y);
        // logo plate
        const RectF lg (34, 22, 218, 48); g.setColour (juce::Colours::black.withAlpha (.35f)); g.fillRoundedRectangle (lg.translated (0, 2), 6); g.setGradientFill ({ Colour (0xff1a2d63), lg.getX(), lg.getY(), Colour (0xff0a1231), lg.getX(), lg.getBottom(), false }); g.fillRoundedRectangle (lg, 6); g.setColour (Colour (0xff6c86cf).withAlpha (.6f)); g.drawRoundedRectangle (lg.reduced (1), 5, 1); drawTree (g, 59, 46, 19, Colour (0xff62f0ff), Colour (0xff2f7dff)); text (g, "NAM KNOB", { 85, 23, 110, 46 }, fBold (22, .01f), juce::Colours::white, juce::Justification::centredLeft); text (g, "PRO X", { 190, 25, 56, 46 }, fBold (15, .06f), Colour (0xff6fe6ff), juce::Justification::centredLeft); text (g, "POWER", { W - 72, 66, 56, 11 }, fSemi (8.5f, .1f), col::ink);
        g.setColour (juce::Colours::black.withAlpha (.22f)); for (float x : { 240.0f, 652.0f }) g.fillRect (x, 96.0f, 1.0f, 340.0f); g.setColour (juce::Colours::white.withAlpha (.5f)); for (float x : { 241.0f, 653.0f }) g.fillRect (x, 96.0f, 1.0f, 340.0f);
        title (g, "INPUT", 134, 86); title (g, "NAM VFX MORPH", 446, 86); title (g, "TONE", 776, 86); g.setColour (juce::Colours::black.withAlpha (.12f)); g.fillRect (36.0f, 272.0f, 196.0f, 1.0f);
        const RectF cb (900, 84, 316, 358); g.setColour (juce::Colours::white.withAlpha (.5f)); g.drawRoundedRectangle (cb.translated (0, 1), 7, 1); g.setGradientFill ({ Colour (0xff2b2c31), 0, cb.getY(), Colour (0xff141518), 0, cb.getBottom(), false }); g.fillRoundedRectangle (cb, 7); g.setColour (juce::Colours::black); g.drawRoundedRectangle (cb, 7, 1.2f); text (g, "DUAL CAB IR", { 914, 92, 160, 18 }, fSemi (13.5f, .06f), col::pale, juce::Justification::centredLeft); g.setColour (juce::Colours::white.withAlpha (.1f)); g.fillRect (1057.5f, 118.0f, 1.0f, 258.0f); text (g, "IR A", { 914, 116, 60, 18 }, fSemi (13), col::pale, juce::Justification::centredLeft); text (g, "IR B", { 1066, 116, 60, 18 }, fSemi (13), col::pale, juce::Justification::centredLeft); text (g, "A", { 1008, 395, 20, 18 }, fSemi (13), col::amber); text (g, "B", { 1088, 395, 20, 18 }, fSemi (13), col::amber);
        text (g, "NAM MODEL SLOTS", { 32, 448, 150, 14 }, fSemi (11.5f, .08f), col::ink, juce::Justification::centredLeft); text (g, "Drop .nam files on a slot. Drag a slot to reorder. Double-click for its controls.", { 176, 448, 490, 14 }, fMed (11), col::inkSoft, juce::Justification::centredLeft);
        if (proc.view == 1)
        {
            float y = HEAD; unit (g, y, kLev, Colour (0xff6d5c45), Colour (0xff41362a), "VX-O2", "TUBE OPTO LEVELER", col::amber, 21); text (g, "MODE", { 482, y + 8, 88, 12 }, fSemi (8.8f, .08f), col::pale); text (g, "POSITION", { 1072, y + 6, 100, 12 }, fSemi (8.8f, .08f), col::pale); y += kLev;
            unit (g, y, kEq, Colour (0xff6b6a69), Colour (0xff3b3b3c), "VX-31", "GRAPHIC EQUALIZER", col::amber, 22); text (g, "+12", { 224, y + 7, 22, 10 }, fMed (8.5f), col::pale); text (g, "0", { 224, y + 46, 22, 10 }, fMed (8.5f), col::pale); text (g, "-12", { 224, y + 86, 22, 10 }, fMed (8.5f), col::pale); y += kEq;
            unit (g, y, kDly, Colour (0xff3b3e40), Colour (0xff1c1e20), "VX-D8", "STUDIO MULTI-DELAY", col::aqua, 23); y += kDly;
            unit (g, y, kGw, Colour (0xff35315c), Colour (0xff17152c), "GRAVEWAKE", "TWELVE-ENGINE REVERB", col::violet, 24);
        }
        if (proc.view == 2)
        {
            const RectF bd (14, HEAD + 2, W - 28, RACK - 14); metal (g, bd, Colour (0xff26272b), Colour (0xff131417), .12f, 31); struct D { const char *n, *s; Colour a, b; }; const D d[4] = { { "TIGHT", "BOOST + LOW CUT", Colour (0xffb8472e), Colour (0xff6e2115) }, { "MOSS DRIVE", "OVERDRIVE", Colour (0xff4f9a55), Colour (0xff21522a) }, { "UNDERTOW", "PHASER", Colour (0xffd59a32), Colour (0xff855013) }, { "TWIN VEIL", "STEREO CHORUS", Colour (0xff4b86b8), Colour (0xff1d4468) } };
            auto body = [&] (RectF r, Colour a, Colour b, int seed)
            {
                g.setColour (juce::Colours::black.withAlpha (.5f)); g.fillRoundedRectangle (r.translated (0, 5), 13); g.setGradientFill ({ a, r.getX(), r.getY(), b, r.getRight(), r.getBottom(), false }); g.fillRoundedRectangle (r, 11); juce::Random z (seed);
                for (int k = 0; k < 700; ++k) { g.setColour (juce::Colours::white.withAlpha (z.nextFloat() * .08f)); g.fillRect (r.getX() + 5 + z.nextFloat() * (r.getWidth() - 10), r.getY() + 5 + z.nextFloat() * (r.getHeight() - 10), 1.2f, 1.2f); } g.setColour (juce::Colours::white.withAlpha (.3f)); g.drawRoundedRectangle (r.reduced (1.2f), 10, 1.1f);
            };
            const Colour nb[4][2] = { { Colour (0xff4b4d54), Colour (0xff1f2024) }, { Colour (0xff6b2a30), Colour (0xff2c0f14) }, { Colour (0xff235a5e), Colour (0xff0c2529) }, { Colour (0xff453a78), Colour (0xff1a1535) } };
            for (int i = 0; i < 4; ++i) { const RectF r (29 + (float) i * 298, HEAD + 12, 288, 312); body (r, nb[i][0], nb[i][1], i + 80); g.setColour (juce::Colours::black.withAlpha (.3f)); g.fillRect (r.getX() + 12, r.getY() + 254, r.getWidth() - 24, 1.0f); }
            for (int i = 0; i < 4; ++i) { const RectF r (29 + (float) i * 298, HEAD + 334, 288, 150); body (r, d[i].a, d[i].b, i + 60); text (g, d[i].n, { r.getX() + 16, r.getBottom() - 52, 180, 26 }, fBold (21, .02f), juce::Colours::white, juce::Justification::centredLeft); text (g, d[i].s, { r.getX() + 16, r.getBottom() - 28, 190, 14 }, fSemi (9.8f, .08f), juce::Colours::white.withAlpha (.8f), juce::Justification::centredLeft); }
        }
    }
    Processor& proc;
};

struct Stomp : Button
{
    Stomp (Processor& q, juce::String t, int p) : Button (q, std::move (t), tiny, p, col::red) {}
    void paint (Graphics& g) override
    {
        const float k = (float) std::min (getWidth(), getHeight()) / 56, cx = (float) getWidth() / 2, y = (float) getHeight() / 2, r = (isMouseButtonDown() ? 18.0f : 19.5f) * k;
        g.setColour (juce::Colours::black.withAlpha (.4f)); g.fillEllipse (cx - 23 * k, y - 20 * k, 46 * k, 46 * k); juce::Path n; n.addPolygon ({ cx, y }, 6, 24 * k, .3f); g.setGradientFill ({ Colour (0xffe9e7e1), cx - 14 * k, y - 22 * k, Colour (0xff6c6a66), cx + 14 * k, y + 22 * k, false }); g.fillPath (n);
        g.setGradientFill ({ juce::Colours::white, cx - 8 * k, y - 16 * k, Colour (0xff8c8a85), cx + 12 * k, y + 19 * k, true }); g.fillEllipse (cx - r, y - r, 2 * r, 2 * r); g.setColour (juce::Colours::black.withAlpha (.3f)); g.drawEllipse (cx - r, y - r, 2 * r, 2 * r, 1); if (hasKeyboardFocus (false)) { g.setColour (col::amber); g.drawEllipse (cx - r - 3, y - r - 3, 2 * r + 6, 2 * r + 6, 1.4f); }
    }
};
struct Lamp : Widget { Lamp (Processor& q, int i, Colour c) : Widget (q), id (i), colour (c) { setInterceptsMouseClicks (false, false); } void tick() override { const bool o = proc.params.on (id); if (o != on) { on = o; repaint(); } } void paint (Graphics& g) override { led (g, (float) getWidth() / 2, (float) getHeight() / 2, 5, colour, on ? 1.0f : 0.0f); } int id; Colour colour; bool on = false; };

/** One NAM pedal: ten captures on a morph knob, dots for the slots, and the knobs a parametric capture brings with it. */
struct PedalView : Widget, juce::FileDragAndDropTarget
{
    static Colour tint (int i) { static const Colour c[] = { Colour (0xffffa22e), Colour (0xffff6b57), Colour (0xff55d8b8), Colour (0xffb7a6ff) }; return c[i]; }
    PedalView (Processor& p, int n) : Widget (p), ped (n), morph (p, pedParam (n, eMorph), "MORPH", Knob::rack, tint (n)), gain (p, pedParam (n, eGain), "INPUT", Knob::rack, tint (n)), tone (p, pedParam (n, eTone), "TONE", Knob::rack, tint (n)), level (p, pedParam (n, eLevel), "LEVEL", Knob::rack, tint (n)), mix (p, pedParam (n, eMix), "BLEND", Knob::rack, tint (n)), lamp (p, pedParam (n, eOn), col::red), stomp (p, "NAM Pedal " + juce::String (n + 1), pedParam (n, eOn)), load (p, "LOAD 10 NAMS", Button::plate), clear (p, "X", Button::plate)
    {
        for (auto* k : { &gain, &tone, &level }) k->bipolar = true; for (auto* w : std::initializer_list<Widget*> { &morph, &gain, &tone, &level, &mix, &lamp, &stomp, &load, &clear }) addAndMakeVisible (w);
        load.onClick = [this] { browse (-1); }; clear.onClick = [this] { proc.clearPedal (ped); }; load.setTooltip ("Pick up to ten captures. They are measured and placed from lowest to highest gain, and replace this pedal's set."); clear.setTooltip ("Empty this pedal"); morph.setTooltip ("Sweeps through this pedal's captures, lowest gain to highest."); mix.setTooltip ("Blends in the untouched guitar.");
        for (int i = 0; i < kMaxCtl; ++i) { auto* k = ctl.add (new Knob (p, pedParam (n, eCtl0 + i), "", Knob::rack, col::aqua)); addChildComponent (k); }
        refresh();
    }
    NamPedal& d() const { return proc.peds[(size_t) ped]; }
    void refresh()
    {
        const auto& c = d().controls; const int n = std::min (kMaxCtl, (int) c.size()); const float w = 270.0f / (float) std::max (1, n), kw = std::min (62.0f, w);
        for (int i = 0; i < kMaxCtl; ++i)
        {
            auto* k = ctl[i]; k->setVisible (i < n); if (i >= n) continue; const auto q = c[(size_t) i]; const int st = q.choices.size(); k->label = q.name.toUpperCase(); k->defaultNorm = [q] { return q.defaultNorm(); };
            k->snap = st > 1 ? std::function<float (float)> ([st] (float v) { return std::round (v * (float) (st - 1)) / (float) (st - 1); }) : nullptr; k->custom = [q, st] (float v) { return st > 0 ? q.choices[juce::jlimit (0, st - 1, juce::roundToInt (v * (float) (st - 1)))] : juce::String (q.min + v * (q.max - q.min), 2); };
            k->setBounds ((int) (9 + 135 - w * (float) n / 2 + w * (float) i + (w - kw) / 2), 200, (int) kw, 54);
        }
        repaint();
    }
    void resized() override { lamp.setBounds (252, 6, 26, 24); morph.setBounds (12, 104, 112, 96); gain.setBounds (128, 98, 74, 52); tone.setBounds (204, 98, 74, 52); level.setBounds (128, 148, 74, 52); mix.setBounds (204, 148, 74, 52); stomp.setBounds (116, 256, 56, 50); load.setBounds (12, 272, 98, 22); clear.setBounds (246, 272, 30, 22); }
    static RectF dot (int i) { return { 13.0f + 26.4f * (float) i, 78, 23, 17 }; }
    void tick() override
    {
        for (auto* w : std::initializer_list<Widget*> { &morph, &gain, &tone, &level, &mix, &lamp }) w->tick(); for (auto* k : ctl) if (k->isVisible()) k->tick();
        juce::uint32 k = (juce::uint32) (d().amp.batchTotal() * 31 + d().amp.batchDone()) * 7919u + (juce::Time::getMillisecondCounter() - d().noteAt < 5000 && d().note.isNotEmpty() ? 5u : 0u); for (int i = 0; i < kNumSlots; ++i) k = k * 131 + (juce::uint32) juce::roundToInt (d().amp.share (i) * 40) + (d().amp.isLoaded (i) ? 97u : 0u) + (d().amp.isLoading (i) ? 53u : 0u); if (k != key) { key = k; repaint(); }
    }
    void paint (Graphics& g) override
    {
        text (g, "NAM PEDAL " + juce::String (ped + 1), { 14, 6, 200, 24 }, fBold (17, .03f), col::pale, juce::Justification::centredLeft); const RectF sc (12, 32, 264, 42); screen (g, sc, 4); auto& a = d().amp; juce::String top, sub; juce::StringArray on; int n = 0; bool bad = false; juce::String err;
        for (int i = 0; i < kNumSlots; ++i) { const auto f = a.info (i); if (a.isLoaded (i)) { ++n; if (a.share (i) > .02f) on.add (f.name); } else if (f.error.isNotEmpty()) { bad = true; err = f.name + ": " + f.error; } }
        const bool note = d().note.isNotEmpty() && juce::Time::getMillisecondCounter() - d().noteAt < 5000;
        if (a.batchTotal() > 0) { top = "Measuring " + juce::String (std::min (a.batchTotal(), a.batchDone() + 1)) + " of " + juce::String (a.batchTotal()); sub = "sorting by gain"; }
        else if (n == 0) { top = bad ? err : note ? d().note : "Drop NAM captures here"; sub = "up to 10, sorted low to high gain"; }
        else { top = on.isEmpty() ? juce::String (n) + (n == 1 ? " capture ready" : " captures ready") : on.joinIntoString ("  >  "); sub = note ? d().note : juce::String (n) + (n == 1 ? " capture" : " captures") + (d().controls.empty() ? "" : ", parametric"); }
        g.setFont (fSemi (13)); g.setColour (bad && n == 0 ? col::red : n > 0 || a.batchTotal() > 0 ? tint (ped) : col::pale.withAlpha (.75f)); g.drawFittedText (top, juce::Rectangle<int> (18, 35, 252, 19), juce::Justification::centred, 1, .7f); text (g, sub, { 18, 54, 252, 15 }, fMed (10.5f), col::pale.withAlpha (.6f)); if (hot) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (sc, 4, 1.6f); }
        for (int i = 0; i < kNumSlots; ++i) { const auto q = dot (i); const float sh = a.isLoaded (i) ? std::min (1.0f, a.share (i)) : 0; g.setColour (col::char0.withAlpha (.8f)); g.fillRoundedRectangle (q, 3); if (a.isLoaded (i)) { g.setColour (tint (ped).withAlpha (.28f + .72f * sh)); g.fillRoundedRectangle (q.reduced (1), 2.5f); } g.setColour (i == over ? juce::Colours::white : juce::Colours::black); g.drawRoundedRectangle (q, 3, 1); text (g, juce::String (i + 1), q, fSemi (10.5f), a.isLoaded (i) ? (sh > .4f ? col::char0 : col::pale) : col::pale.withAlpha (.38f)); }
        if (d().controls.empty()) { g.setFont (fMed (11)); g.setColour (col::pale.withAlpha (.5f)); g.drawFittedText ("A parametric capture's own knobs appear here", 14, 212, 260, 30, juce::Justification::centred, 1); }
    }
    int hit (juce::Point<float> p) const { for (int i = 0; i < kNumSlots; ++i) if (dot (i).expanded (1, 3).contains (p)) return i; return -1; }
    void mouseMove (const juce::MouseEvent& e) override { const int o = hit (e.position); if (o != over) { over = o; setTooltip (o < 0 ? juce::String() : d().amp.info (o).path.isEmpty() ? "Slot " + juce::String (o + 1) + ": empty. Click to load one capture." : "Slot " + juce::String (o + 1) + ": " + d().amp.info (o).name + ". Click for options."); repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { over = -1; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (RectF (12, 32, 264, 42).contains (e.position)) { browse (-1); return; } const int s = hit (e.position); if (s < 0) return; const auto f = d().amp.info (s); if (f.path.isEmpty()) { browse (s); return; }
        juce::PopupMenu m; m.addSectionHeader (f.name); m.addItem (1, "Turn the knob to this capture"); m.addItem (2, "Load another capture here..."); m.addItem (3, "Remove"); m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [w = juce::Component::SafePointer<PedalView> (this), s] (int r) { if (! w) return; if (r == 1) w->morph.nudge ((float) s / 9); if (r == 2) w->browse (s); if (r == 3) w->proc.clearPedalSlot (w->ped, s); });
    }
    void browse (int slot)
    {
        if (d().amp.batchTotal() > 0) return; juce::File start; for (int i = 0; i < kNumSlots && start == juce::File(); ++i) if (const auto q = d().amp.info (i).path; q.isNotEmpty()) start = juce::File (q).getParentDirectory(); if (! start.isDirectory()) start = Processor::library ("Captures"); int fl = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles; if (slot < 0) fl |= juce::FileBrowserComponent::canSelectMultipleItems;
       #if JUCE_MAC
        if (slot < 0) fl |= juce::FileBrowserComponent::canSelectDirectories;
       #endif
        ch = std::make_unique<juce::FileChooser> (slot < 0 ? "Choose up to 10 pedal captures" : "Choose a pedal capture", start, "*.nam;*.pnam"); ch->launchAsync (fl, [w = juce::Component::SafePointer<PedalView> (this), slot] (const juce::FileChooser& c) { if (! w || c.getResults().isEmpty()) return; if (slot >= 0) { w->proc.loadPedalSlot (w->ped, slot, c.getResult()); return; } juce::StringArray l; for (auto& f : c.getResults()) l.add (f.getFullPathName()); w->proc.loadPedal (w->ped, l); });
    }
    bool isInterestedInFileDrag (const juce::StringArray& f) override { return LoadAll::wants (f); } void fileDragEnter (const juce::StringArray&, int, int) override { hot = true; repaint(); } void fileDragExit (const juce::StringArray&) override { hot = false; repaint(); }
    void filesDropped (const juce::StringArray& f, int x, int y) override { hot = false; repaint(); const int s = hit ({ (float) x, (float) y }); if (s >= 0 && f.size() == 1 && isNam (f[0])) proc.loadPedalSlot (ped, s, juce::File (f[0])); else proc.loadPedal (ped, f); }
    int ped, over = -1; juce::uint32 key = 0; bool hot = false; Knob morph, gain, tone, level, mix; Lamp lamp; Stomp stomp; Button load, clear; juce::OwnedArray<Knob> ctl; std::unique_ptr<juce::FileChooser> ch;
};

//==============================================================================
class Content : public juce::Component, public juce::DragAndDropContainer, public juce::FileDragAndDropTarget
{
public:
    // Files dropped anywhere that is not a slot: a set goes through the loader, a single capture takes the first empty slot.
    bool isInterestedInFileDrag (const juce::StringArray& f) override { return LoadAll::wants (f); }
    void fileDragEnter (const juce::StringArray&, int, int) override { loadB->hot = true; loadB->repaint(); }
    void fileDragExit (const juce::StringArray&) override { loadB->hot = false; loadB->repaint(); }
    void filesDropped (const juce::StringArray& f, int, int) override { fileDragExit (f); if (f.size() > 1 || juce::File (f[0]).isDirectory()) { proc.loadAll (f); return; } for (int s = 0; s < kNumSlots; ++s) if (proc.amp.info (s).path.isEmpty()) { proc.loadCapture (s, juce::File (f[0])); return; } }
    Content (Processor& p, Editor& e) : proc (p), ed (e), back (p), slotP (p), assignP (p), presetP (p), setupP (p), wakeP (p)
    {
        addAndMakeVisible (back);
        auto* tn = add (new TunerView (p), { 260, 22, 186, 48 }); juce::ignoreUnused (tn);
        loadB = add (new LoadAll (p), { 452, 22, 128, 48 });
        auto* pr = btn ("PRESETS", Button::plate, { 584, 28, 124, 32 }); pr->label = [this] { return proc.presetName; }; pr->arrow = true; pr->onClick = [this] { open (presetP); presetP.refresh(); }; presetB = pr;
        btn ("SAVE", Button::plate, { 712, 28, 52, 32 })->onClick = [this] { if (proc.presetFile.existsAsFile()) { proc.savePreset (proc.presetFile); presetP.msg = "Saved"; } else { open (presetP); presetP.refresh(); presetP.saveAs(); } };
        btn ("RESET", Button::plate, { 768, 28, 56, 32 })->onClick = [this] { juce::PopupMenu m; m.addItem (1, "Reset every control (keeps captures and IRs)"); m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [w = juce::Component::SafePointer<Content> (this)] (int r) { if (w && r == 1) w->proc.resetControls(); }); };
        btn ("ASSIGN", Button::plate, { 828, 28, 62, 32 })->onClick = [this] { open (assignP); }; btn ("SETUP", Button::plate, { 894, 28, 58, 32 })->onClick = [this] { open (setupP); };
        add (new Choice (p, pOS, "OS "), { 956, 28, 76, 32 }); add (new CpuView (p), { 1036, 28, 130, 32 }); add (new Button (p, "Power", Button::power, pPower), { 1170, 18, 52, 52 });
        // input
        knob (pInput, "INPUT", Knob::black, { 34, 112, 92, 104 }); knob (pGain, "GAIN", Knob::black, { 142, 112, 92, 104 }); add (new Meter (p, true), { 40, 234, 188, 18 });
        add (new Button (p, "GATE", Button::toggle, pGate), { 36, 290, 56, 60 }); knob (pGateThr, "THRESH", Knob::silver, { 100, 286, 58, 68 }); knob (pGateRel, "RELEASE", Knob::silver, { 168, 286, 58, 68 });
        auto* a = add (new Button (p, "LEVEL MATCH", Button::lamp, pLevelMatch), { 38, 376, 94, 24 }); a->setTooltip ("Brings every capture to the same loudness."); auto* b = add (new Button (p, "INPUT MATCH", Button::lamp, pInMatch), { 136, 376, 94, 24 }); b->setTooltip ("Feeds each capture the level it was trained at. Set your interface level in Setup.");
        add (new Choice (p, pInChannel, "IN: "), { 38, 408, 192, 24 });
        // centre
        big = knob (pMorph, "NAM VFX MORPH", Knob::giant, { 286, 100, 320, 304 }); add (new Readout (p), { 332, 408, 228, 30 }); auto* md = add (new Choice (p, pMode), { 250, 410, 76, 26 }); md->setTooltip ("Morph sweeps through the slots. Layer plays several at once, using each slot's layer amount."); auto* cv = add (new Choice (p, pCurve), { 566, 410, 78, 26 }); cv->setTooltip ("How one capture hands over to the next.");
        // tone
        const int tx[] = { 662, 738, 814 }; int k = 0; for (auto [id, n] : { std::pair<int, const char*> { pBass, "BASS" }, { pMiddle, "MIDDLE" }, { pTreble, "TREBLE" }, { pPresence, "PRESENCE" }, { pResonance, "RESONANCE" }, { pMaster, "MASTER" } }) { knob (id, n, Knob::black, { tx[k % 3], 110 + 104 * (k / 3), 76, 92 }); ++k; }
        knob (pOutput, "OUTPUT", Knob::black, { 662, 318, 76, 92 }); add (new Button (p, "LIMIT", Button::toggle, pLimit), { 748, 326, 56, 62 }); add (new Meter (p, false), { 806, 344, 82, 20 }); btnLabel = { 806, 366 };
        // cabs
        auto* co = add (new Button (p, "CAB ON", Button::lamp, pCab), { 1140, 91, 66, 20 }); juce::ignoreUnused (co);
        for (int s = 0; s < 2; ++s)
        {
            const int x = 910 + s * 153, q = s ? pBOn : pAOn; add (new Button (p, "ON", Button::tiny, q), { x + 108, 117, 34, 18 }); irs[s] = add (new IrDrop (p, s), { x, 138, 144, 60 }); auto* l = btn ("LOAD", Button::plate, { x, 202, 104, 22 }); l->onClick = [this, s] { irs[s]->browse(); }; auto* xx = btn ("X", Button::plate, { x + 110, 202, 32, 22 }); xx->onClick = [this, s] { proc.clearIr (s); };
            const std::pair<int, const char*> ks[] = { { q + 1, "LEVEL" }, { q + 2, "PAN" }, { q + 3, "LOW CUT" }, { q + 4, "HIGH CUT" } }; for (int i = 0; i < 4; ++i) { auto* kn = knob (ks[i].first, ks[i].second, Knob::silver, { x + 6 + (i % 2) * 72, 228 + (i / 2) * 56, 60, 55 }); kn->onDark = true; kn->bipolar = i < 2; if (i == 0) kn->bipolar = false; }
            auto* al = knob (q + 5, "ALIGN", Knob::silver, { x + 6, 340, 60, 55 }); al->onDark = true; auto* ph = add (new Button (p, "PHASE", Button::tiny, q + 6), { x + 84, 354, 48, 20 }); ph->setTooltip ("Flips the polarity of this IR.");
        }
        auto* bl = knob (pBlend, "BLEND", Knob::silver, { 1026, 382, 64, 58 }); bl->onDark = true; bl->bipolar = true;
        // slots
        { auto* mv = btn ("MATCH VOLUMES", Button::plate, { 674, 446, 112, 20 }); mv->onClick = [this] { proc.matchVolumes(); }; mv->setTooltip ("Measures every loaded capture through your current gain, tone and cab, then sets the LEVEL knobs so all of them are equally loud."); } btn ("SORT BY GAIN", Button::plate, { 790, 446, 98, 20 })->onClick = [this] { proc.sortByGain(); }; auto vb = [&] (const char* t, int v, int x) { auto* q = btn (t, Button::lamp, { x, 446, 78, 20 }, col::aqua); q->get = [this, v] { return proc.view == v; }; q->onClick = [this, v] { proc.view = proc.view == v ? 0 : v; ed.relayout (true); }; }; vb ("PEDALS", 2, 1052); vb ("RACK", 1, 1136);
        for (int s = 0; s < kNumSlots; ++s) { slots[s] = add (new SlotView (p, s), { 28 + s * 119, 470, 114, 152 }); slots[s]->onEdit = [this] (int q) { openSlot (q); }; }
        buildRack(); buildPedals();
        for (auto* q : std::initializer_list<Panel*> { &slotP, &assignP, &presetP, &setupP, &wakeP }) addChildComponent (q);
        slotP.setBounds (252, 112, 690, 330); assignP.setBounds (180, 60, 884, 562); presetP.setBounds (330, 80, 620, 480); setupP.setBounds (330, 80, 580, 460); wakeP.setBounds (278, 60, 684, 560);
    }
    void buildRack()
    {
        dest = &rack; int y = (int) HEAD; auto c = col::amber; auto kn = [&] (int id, const char* n, juce::Rectangle<int> r, Colour q) { return knob (id, n, Knob::rack, r, q); };
        lamp ("ON", pLvOn, { 58, y + 68, 60, 22 }, c); add (new VuView (proc), { 246, y + 6, 214, 88 }); radio ("COMPRESS", pLvMode, 0, { 480, y + 22, 92, 22 }, c); radio ("LIMIT", pLvMode, 1, { 480, y + 47, 92, 22 }, c); kn (pLvGain, "GAIN", { 600, y + 12, 82, 82 }, c); kn (pLvRed, "PEAK REDUCTION", { 712, y + 12, 100, 82 }, c); kn (pLvHf, "HF EMPHASIS", { 846, y + 20, 84, 70 }, c); kn (pLvMix, "MIX", { 950, y + 20, 84, 70 }, c); radio ("PRE AMP", pLvPos, 0, { 1072, y + 21, 100, 22 }, c); radio ("POST CAB", pLvPos, 1, { 1072, y + 46, 100, 22 }, c); radio ("END", pLvPos, 2, { 1072, y + 71, 100, 22 }, c); y += kLev;
        lamp ("ON", pEqOn, { 58, y + 86, 60, 22 }, c); auto* fl = btn ("FLAT", Button::plate, { 124, y + 86, 60, 22 }); fl->onClick = [this] { const bool f = proc.params.on (pEqFine); for (int i = 0; i < (f ? 31 : 10); ++i) { auto& q = *proc.params.par[(size_t) ((f ? pEq31 : pEq10) + i)]; q.beginChangeGesture(); q.setValueNotifyingHost (q.getDefaultValue()); q.endChangeGesture(); } }; radio ("10-BAND", pEqFine, 0, { 58, y + 60, 60, 21 }, c); radio ("31-BAND", pEqFine, 1, { 124, y + 60, 60, 21 }, c);
        curve = add (new EqCurve (proc), { 966, y + 9, 206, 98 });
        for (int f = 0; f < 2; ++f) { const int N = f ? 31 : 10; const float w = 704.0f / (float) N; for (int i = 0; i < N; ++i) { const double hz = GraphicEq::freq (f, i); auto* q = add (new Fader (proc, (f ? pEq31 : pEq10) + i, hz >= 1000 ? juce::String (hz / 1000, hz >= 9999 || std::abs (hz / 1000 - std::round (hz / 1000)) < .04 ? 0 : 1) + "k" : juce::String (juce::roundToInt (hz))), juce::Rectangle<int> (250 + (int) (w * (float) i), y + 4, (int) w, 110)); q->onMove = [this] { curve->repaint(); }; faders[f].add (q); } } y += kEq;
        c = col::aqua; lamp ("ON", pDlOn, { 58, y + 84, 60, 22 }, c); add (new DelayView (proc), { 246, y + 8, 200, 56 }); const char* dm[] = { "DIGITAL", "TAPE", "ANALOG", "MOD", "REVERSE", "DUAL" }; for (int i = 0; i < 6; ++i) radio (dm[i], pDlMode, i, { 246 + (i % 3) * 67, y + 68 + (i / 3) * 21, 64, 20 }, c);
        const std::pair<int, const char*> dk[] = { { pDlTime, "TIME" }, { pDlNote, "NOTE" }, { pDlFb, "FEEDBACK" }, { pDlDiff, "DIFFUSION" }, { pDlMix, "MIX" }, { pDlLow, "LOW CUT" }, { pDlHigh, "HIGH CUT" }, { pDlMod, "MOD" }, { pDlRate, "RATE" }, { pDlDuck, "DUCK" } }; for (int i = 0; i < 10; ++i) kn (dk[i].first, dk[i].second, { 478 + (i % 5) * 104, y + 5 + (i / 5) * 55, 80, 55 }, c); lamp ("SYNC", pDlSync, { 1052, y + 24, 112, 24 }, c); lamp ("PING-PONG", pDlPing, { 1052, y + 68, 112, 24 }, c); y += kDly;
        c = col::violet; lamp ("ON", pGwOn, { 58, y + 66, 46, 22 }, c); add (new Button (proc, "FREEZE", Button::tiny, pGwFreeze, col::aqua), { 107, y + 66, 48, 22 })->setTooltip ("Holds what is ringing now. New notes stay dry on top."); add (new Button (proc, "INFINITE", Button::tiny, pGwInf, col::aqua), { 158, y + 66, 54, 22 })->setTooltip ("Never fades, and every new note joins in.");
        auto* wv = add (new WakeView (proc), { 218, y + 8, 260, 82 }); wv->onOpen = [this] { open (wakeP); wakeP.refresh(); }; for (int i = 0; i < 12; ++i) radio (gwEngines()[(size_t) i].name, pGwEngine, i, { 58 + (i % 6) * 70, y + 96 + (i / 6) * 25, 68, 23 }, c);
        const std::pair<int, const char*> gk[] = { { pGwDecay, "DECAY" }, { pGwPre, "PRE-DELAY" }, { pGwSize, "SIZE" }, { pGwDiff, "DIFFUSION" }, { pGwMod, "MOD" }, { pGwRate, "RATE" }, { pGwA, "A" }, { pGwB, "B" }, { pGwC, "C" }, { pGwTone, "TONE" }, { pGwLow, "LOW DECAY" }, { pGwHigh, "HIGH DECAY" }, { pGwLc, "LOW CUT" }, { pGwHc, "HIGH CUT" }, { pGwDrive, "DRIVE" }, { pGwWidth, "WIDTH" }, { pGwDuck, "DUCK" }, { pGwMix, "MIX" } };
        for (int i = 0; i < 18; ++i) { auto* q = kn (gk[i].first, gk[i].second, { 490 + (i % 9) * 76, y + 8 + (i / 9) * 78, 76, 72 }, i >= 6 && i <= 8 ? col::aqua : c); if (i == 6) gwA = q; if (i == 7) gwB = q; if (i == 8) gwC = q; if (i == 9) q->bipolar = true; }
        dest = nullptr;
    }
    void buildPedals()
    {
        dest = &ped; const int y = (int) HEAD + 334; auto k = [&] (int p, int i, int n, int id, const char* t) { const int w = 86, x0 = 29 + p * 298 + (288 - n * w) / 2; auto* q = knob (id, t, Knob::rack, { x0 + i * w, y + 8, w, 84 }, col::pale); q->bipolar = false; };
        for (int i = 0; i < kPedals; ++i) pv[i] = add (new PedalView (proc, i), { 29 + i * 298, (int) HEAD + 12, 288, 312 });
        k (0, 0, 2, pTiFreq, "LOW CUT"); k (0, 1, 2, pTiBoost, "BOOST"); k (1, 0, 3, pOdDrive, "DRIVE"); k (1, 1, 3, pOdTone, "TONE"); k (1, 2, 3, pOdLevel, "LEVEL"); k (2, 0, 3, pPhRate, "RATE"); k (2, 1, 3, pPhDepth, "DEPTH"); k (2, 2, 3, pPhRes, "RESONANCE"); k (3, 0, 3, pChRate, "RATE"); k (3, 1, 3, pChDepth, "DEPTH"); k (3, 2, 3, pChMix, "MIX");
        const int id[] = { pTiOn, pOdOn, pPhOn, pChOn }; const char* n[] = { "Tight", "Moss Drive", "Undertow", "Twin Veil" }; for (int i = 0; i < 4; ++i) { add (new Stomp (proc, n[i], id[i]), { 29 + i * 298 + 226, y + 92, 52, 50 }); add (new Lamp (proc, id[i], col::red), { 29 + i * 298 + 200, y + 104, 26, 26 }); } dest = nullptr;
    }
    template <class T> T* add (T* w, juce::Rectangle<int> r) { all.add (w); if (dest) dest->push_back (w); addAndMakeVisible (w); w->setBounds (r); return w; }
    Knob* knob (int id, const char* n, Knob::Style s, juce::Rectangle<int> r, Colour c = col::amber) { return add (new Knob (proc, id, n, s, c), r); }
    Button* btn (const char* t, Button::Look l, juce::Rectangle<int> r, Colour c = col::amber) { return add (new Button (proc, t, l, -1, c), r); }
    void lamp (const char* t, int id, juce::Rectangle<int> r, Colour c) { add (new Button (proc, t, Button::lamp, id, c), r); }
    void radio (const char* t, int id, int v, juce::Rectangle<int> r, Colour c) { add (new Radio (proc, t, id, v, c), r); }
    void open (Panel& p) { for (auto* q : std::initializer_list<Panel*> { &slotP, &assignP, &presetP, &setupP, &wakeP }) q->setVisible (q == &p); p.toFront (true); }
    void openSlot (int s) { open (slotP); slotP.show (s); }
    float designHeight() const { return HEAD + (proc.view == 0 ? 0.0f : RACK) + (proc.view == 0 ? 0.0f : 0.0f); }
    void layout() { setSize ((int) W, (int) designHeight()); back.setBounds (getLocalBounds()); for (auto* w : rack) w->setVisible (proc.view == 1); for (auto* w : ped) w->setVisible (proc.view == 2); bands = -1; back.repaint(); }
    void tick()
    {
        if (proc.view == 1) { const int f = proc.params.on (pEqFine); if (f != bands) { bands = f; for (int k = 0; k < 2; ++k) for (auto* w : faders[k]) w->setVisible (k == f); curve->repaint(); } const int e = (int) proc.params (pGwEngine); if (e != eng) { eng = e; gwA->label = gwEngines()[(size_t) e].a; gwB->label = gwEngines()[(size_t) e].b; gwC->label = gwEngines()[(size_t) e].c; for (auto* q : { gwA, gwB, gwC }) q->repaint(); } }
        juce::uint32 sig = 0; for (int i = 0; i < kNumSlots; ++i) sig = sig * 131 + (juce::uint32) juce::roundToInt (proc.amp.share (i) * 60) + (proc.amp.isLoaded (i) ? 7u : 0u); if (sig != shareSig) { shareSig = sig; big->repaint(); }
        for (auto* w : all) if (w->isVisible()) w->tick(); for (auto* q : std::initializer_list<Panel*> { &slotP, &assignP, &presetP, &setupP, &wakeP }) if (q->isVisible()) q->tick();
    }
    void changed()
    {
        if (! proc.batchFailed.isEmpty()) { const auto t = proc.batchFailed.joinIntoString ("\n"); proc.batchFailed.clear(); juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::WarningIcon).withTitle ("Some captures did not load").withMessage (t).withButton ("OK").withAssociatedComponent (this), nullptr); }
         for (auto* v : pv) v->refresh(); for (auto* s : slots) s->repaint(); for (auto* i : irs) i->repaint(); presetB->repaint(); if (slotP.isVisible()) slotP.refresh(); if (assignP.isVisible()) assignP.repaint(); big->repaint(); }
    bool keyPressed (const juce::KeyPress&) override { return false; }

    Processor& proc; Editor& ed; Backdrop back; juce::OwnedArray<Widget> all; std::vector<juce::Component*> rack, ped, *dest = nullptr; SlotView* slots[kNumSlots] {}; PedalView* pv[kPedals] {}; IrDrop* irs[2] {}; Knob *big = nullptr, *gwA = nullptr, *gwB = nullptr, *gwC = nullptr; Button* presetB = nullptr; LoadAll* loadB = nullptr; EqCurve* curve = nullptr; juce::Array<Fader*> faders[2]; juce::Point<int> btnLabel; int bands = -1, eng = -1; juce::uint32 shareSig = 0;
    SlotPanel slotP; AssignPanel assignP; PresetPanel presetP; SetupPanel setupP; WakePanel wakeP;
};

//==============================================================================
Editor::Editor (Processor& p) : AudioProcessorEditor (p), proc (p)
{
    fontsPtr() = &fonts.get(); setLookAndFeel (&look); juce::LookAndFeel::setDefaultLookAndFeel (&look);
    content = std::make_unique<Content> (p, *this); addAndMakeVisible (*content);
    if (p.uiScale <= 0) { float h = 1000, w = 1600; if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) { h = (float) d->userBounds.getHeight(); w = (float) d->userBounds.getWidth(); } p.uiScale = juce::jlimit (.5f, 1.25f, std::min ((h - 70) / (HEAD + RACK), (w - 40) / W)); }
    setResizable (true, true); relayout (true); proc.onChange = [this] { content->changed(); }; ready = true; startTimerHz (30);
}
Editor::~Editor() { proc.onChange = nullptr; juce::LookAndFeel::setDefaultLookAndFeel (nullptr); setLookAndFeel (nullptr); content.reset(); }
void Editor::relayout (bool sz)
{
    content->layout(); const float h = content->designHeight(); if (auto* c = getConstrainer()) { c->setFixedAspectRatio (W / h); c->setSizeLimits ((int) (W * .4f), (int) (h * .4f), (int) (W * 2.5f), (int) (h * 2.5f)); }
    if (sz) setSize (juce::roundToInt (W * proc.uiScale), juce::roundToInt (h * proc.uiScale)); resized();
}
void Editor::resized() { if (content == nullptr) return; const float s = (float) getWidth() / W; if (ready) proc.uiScale = s; content->setTransform (juce::AffineTransform::scale (s)); }
void Editor::timerCallback() { content->tick(); }
void Editor::refreshNow() { content->tick(); }
void Editor::openPanel (int w, int slot) { if (w == 0) content->openSlot (slot); if (w == 1) content->open (content->assignP); if (w == 2) { content->open (content->presetP); content->presetP.refresh(); } if (w == 3) content->open (content->setupP); if (w == 4) { content->open (content->wakeP); content->wakeP.refresh(); } }
} // namespace nk
