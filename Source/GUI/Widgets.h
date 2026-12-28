#pragma once
#include "../Plugin/Processor.h"
#include "BinaryData.h"

namespace nk
{
using juce::Colour; using juce::Graphics; using RectF = juce::Rectangle<float>;

namespace col
{
const Colour amber (0xffffa22e), ink (0xff34353a), inkSoft (0xff6b6a68), char0 (0xff101114), char1 (0xff1b1c20), char2 (0xff2a2b30), pale (0xffe9e6df), aqua (0xff55d8b8), violet (0xffa9a2ff), red (0xffff4a3d);
}

struct Fonts
{
    juce::Typeface::Ptr med, semi, bold, mono;
    Fonts()
    {
        med = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowMedium_ttf, BinaryData::BarlowMedium_ttfSize);
        semi = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowSemiBold_ttf, BinaryData::BarlowSemiBold_ttfSize);
        bold = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowBold_ttf, BinaryData::BarlowBold_ttfSize);
        mono = juce::Typeface::createSystemTypefaceFor (BinaryData::B612MonoBold_ttf, BinaryData::B612MonoBold_ttfSize);
    }
    static juce::Font make (juce::Typeface::Ptr t, float h, float track = 0) { return juce::Font (juce::FontOptions (t).withPointHeight (h)).withExtraKerningFactor (track); }
};
/** Set by the editor, which keeps the shared fonts alive while any window is open. */
inline Fonts*& fontsPtr() { static Fonts* f = nullptr; return f; }
inline juce::Font fMed (float h, float t = 0) { return Fonts::make (fontsPtr()->med, h, t); }
inline juce::Font fSemi (float h, float t = 0) { return Fonts::make (fontsPtr()->semi, h, t); }
inline juce::Font fBold (float h, float t = 0) { return Fonts::make (fontsPtr()->bold, h, t); }
inline juce::Font fMono (float h, float t = 0) { return Fonts::make (fontsPtr()->mono, h, t); }

inline void text (Graphics& g, const juce::String& s, RectF r, juce::Font f, Colour c, juce::Justification j = juce::Justification::centred)
{ g.setFont (f); g.setColour (c); g.drawText (s, r, j, true); }

inline void screen (Graphics& g, RectF r, float rad = 4)
{
    g.setColour (juce::Colours::white.withAlpha (.35f)); g.drawRoundedRectangle (r.translated (0, .8f), rad, 1);
    g.setGradientFill ({ Colour (0xff0a0b0d), r.getX(), r.getY(), Colour (0xff17191d), r.getX(), r.getBottom(), false }); g.fillRoundedRectangle (r, rad);
    g.setColour (juce::Colours::black); g.drawRoundedRectangle (r, rad, 1);
    g.setGradientFill ({ juce::Colours::white.withAlpha (.07f), r.getX(), r.getY(), juce::Colours::transparentWhite, r.getX(), r.getCentreY(), false }); g.fillRoundedRectangle (r.reduced (1.5f), rad - 1);
}
inline void screw (Graphics& g, float x, float y, float r, float ang)
{
    g.setColour (juce::Colours::black.withAlpha (.35f)); g.fillEllipse (x - r - .5f, y - r + .8f, 2 * r + 1, 2 * r + 1);
    g.setGradientFill ({ Colour (0xfff2f0ea), x - r, y - r, Colour (0xff85837e), x + r, y + r, false }); g.fillEllipse (x - r, y - r, 2 * r, 2 * r);
    juce::Path p; p.addRectangle (-r * .8f, -r * .13f, r * 1.6f, r * .26f); g.setColour (Colour (0xff3a3937)); g.fillPath (p, juce::AffineTransform::rotation (ang).translated (x, y));
}
inline void led (Graphics& g, float x, float y, float r, Colour c, float on)
{
    if (on > .02f) { g.setGradientFill ({ c.withAlpha (.55f * on), x, y, c.withAlpha (0.0f), x + r * 3, y, true }); g.fillEllipse (x - r * 3, y - r * 3, r * 6, r * 6); }
    g.setColour (juce::Colours::black.withAlpha (.7f)); g.fillEllipse (x - r - 1, y - r - 1, 2 * r + 2, 2 * r + 2);
    g.setGradientFill ({ c.darker (2.2f).interpolatedWith (c.brighter (.7f), on), x - r * .3f, y - r * .4f, c.darker (3).interpolatedWith (c, on), x + r, y + r, true }); g.fillEllipse (x - r, y - r, 2 * r, 2 * r);
}
/** The emblem: a branching tree inside a ring. */
inline juce::Path treePath()
{
    juce::Path out; std::function<void (float, float, float, float, float, int)> grow = [&] (float x, float y, float a, float len, float w, int d)
    {
        const float x2 = x + len * std::sin (a), y2 = y - len * std::cos (a); juce::Path s; s.startNewSubPath (x, y); s.quadraticTo ((x + x2) / 2 + len * .13f * std::cos (a) * (d & 1 ? 1.0f : -1.0f), (y + y2) / 2, x2, y2);
        juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (s, s); out.addPath (s);
        if (d == 0) return; const float sp = d == 5 ? .62f : .47f; grow (x2, y2, a - sp, len * .74f, w * .66f, d - 1); grow (x2, y2, a + sp * .92f, len * .74f, w * .66f, d - 1);
        if (d >= 4) grow (x2, y2, a + .04f, len * .7f, w * .6f, d - 2);
    };
    grow (0, .42f, 0, .36f, .13f, 5);
    for (int i = -2; i <= 2; ++i) { juce::Path r; r.startNewSubPath (0, .36f); r.quadraticTo ((float) i * .12f, .5f, (float) i * .24f, .62f + (i == 0 ? .1f : 0) - std::abs ((float) i) * .03f); juce::PathStrokeType (.06f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (r, r); out.addPath (r); }
    return out;
}
inline void drawTree (Graphics& g, float cx, float cy, float r, Colour a, Colour b)
{
    static const juce::Path t = treePath(); auto p = t; const auto bb = p.getBounds(); p.applyTransform (juce::AffineTransform::translation (-bb.getCentreX(), -bb.getCentreY()).scaled (r * 1.62f / std::max (bb.getWidth(), bb.getHeight())).translated (cx, cy));
    g.setGradientFill ({ a, cx - r * .4f, cy - r, b, cx + r * .4f, cy + r, false }); g.fillPath (p); g.drawEllipse (cx - r, cy - r, 2 * r, 2 * r, r * .07f);
}

//==============================================================================
struct Widget : juce::Component, juce::SettableTooltipClient
{
    Widget (Processor& q) : proc (q) { setRepaintsOnMouseActivity (true); }
    virtual void tick() {}
    Processor& proc;
};

/** A physical knob bound to a parameter. Drag, wheel, double-click for default, right-click for MIDI learn. */
struct Knob : Widget
{
    enum Style { black, silver, giant, rack };
    Knob (Processor& q, int param, juce::String name, Style s, Colour ring = col::amber) : Widget (q), id (param), label (std::move (name)), style (s), accent (ring)
    { setTitle (label); setWantsKeyboardFocus (true); bipolar = false; setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }

    juce::RangedAudioParameter& par() const { return *proc.params.par[(size_t) id]; }
    void retarget (int p) { id = p; last = -1; repaint(); }
    void tick() override { const float v = proc.params.norm (id); const bool l = proc.learnTarget.load() == id; if (std::abs (v - last) > 1e-4f || l != learning) { last = v; learning = l; repaint(); } }
    juce::String valueText() const { return custom ? custom (proc.params.norm (id)) : par().getText (proc.params.norm (id), 32); }

    void paint (Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat(); const float v = last < 0 ? proc.params.norm (id) : last;
        const float lab = style == giant ? 0 : style == black ? 18.0f : 13.0f; const float d = std::min (b.getWidth(), b.getHeight() - lab), cx = b.getCentreX(), cy = d / 2 + (style == giant ? (b.getHeight() - d) / 2 : 0);
        const float a0 = -2.356f, a1 = 2.356f, ang = a0 + v * (a1 - a0);
        if (style == giant) giantKnob (g, cx, cy, d / 2, ang);
        else
        {
            const float ro = d / 2 - 1.5f, r = style == black ? ro * .72f : ro * .76f; const bool dark = style == rack || onDark;
            if (style == black)
            {
                for (int i = 0; i <= 10; ++i) { const float t = a0 + (a1 - a0) * (float) i / 10; g.setColour (col::ink.withAlpha (i % 5 == 0 ? 1.0f : .6f)); const float rr = i % 5 == 0 ? 1.7f : 1.2f, q = ro * .95f; g.fillEllipse (cx + q * std::sin (t) - rr, cy - q * std::cos (t) - rr, 2 * rr, 2 * rr); }
            }
            else
            {
                juce::Path tr, vl; tr.addCentredArc (cx, cy, ro - 1, ro - 1, 0, a0, a1, true); const float z = bipolar ? 0.0f : a0; vl.addCentredArc (cx, cy, ro - 1, ro - 1, 0, std::min (z, ang), std::max (z, ang), true);
                g.setColour (dark ? juce::Colours::black.withAlpha (.65f) : juce::Colours::black.withAlpha (.28f)); g.strokePath (tr, juce::PathStrokeType (2.6f));
                g.setColour (accent.withAlpha (.25f)); g.strokePath (vl, juce::PathStrokeType (5.5f)); g.setColour (accent); g.strokePath (vl, juce::PathStrokeType (2.2f));
            }
            g.setGradientFill ({ juce::Colours::black.withAlpha (.5f), cx, cy + r * .28f, juce::Colours::transparentBlack, cx, cy + r * 1.55f, true }); g.fillEllipse (cx - r * 1.3f, cy - r * 1.02f, r * 2.6f, r * 2.6f);
            const bool blk = style == black; const Colour hi = blk ? Colour (0xff55565b) : Colour (0xfffbfaf6), lo = blk ? Colour (0xff0b0c0e) : Colour (0xff8e8c87);
            juce::Path k; const int teeth = 30; for (int i = 0; i < teeth * 2; ++i) { const float t = kPi * (float) i / teeth + ang, q = r * ((i & 1) ? .955f : 1.0f); if (i == 0) k.startNewSubPath (cx + q * std::sin (t), cy - q * std::cos (t)); else k.lineTo (cx + q * std::sin (t), cy - q * std::cos (t)); } k.closeSubPath();
            g.setGradientFill ({ hi, cx - r * .6f, cy - r, lo, cx + r * .5f, cy + r, false }); g.fillPath (k);
            const float c = r * .74f; g.setGradientFill ({ blk ? Colour (0xff1c1d20) : Colour (0xffd2d0ca), cx - c * .5f, cy - c, blk ? Colour (0xff37383d) : Colour (0xfff6f5f1), cx + c * .4f, cy + c, false }); g.fillEllipse (cx - c, cy - c, 2 * c, 2 * c);
            g.setColour (juce::Colours::white.withAlpha (blk ? .10f : .6f)); g.drawEllipse (cx - c, cy - c, 2 * c, 2 * c, .8f);
            juce::Path n; n.addRoundedRectangle (-r * .075f, -r * .97f, r * .15f, r * .62f, r * .06f); g.setColour (blk ? juce::Colours::white : Colour (0xff1a1a1c)); g.fillPath (n, juce::AffineTransform::rotation (ang).translated (cx, cy));
            const bool show = isMouseButtonDown() || isMouseOver() || hasKeyboardFocus (false); const Colour tc = dark ? col::pale : col::ink;
            const auto tr = RectF (-20, d + (style == black ? 2.0f : -1.0f), b.getWidth() + 40, lab);
            g.saveState(); g.setFont (style == black ? fSemi (11.5f, .05f) : fSemi (9.6f, .03f)); g.setColour (learning ? accent : show ? (dark ? accent : Colour (0xffa04e00)) : tc);
            g.drawFittedText (learning ? "MOVE A CC" : show ? valueText() : label, tr.getIntersection (b.expanded (0)).toNearestInt(), juce::Justification::centred, 1, .7f); g.restoreState();
        }
        if (proc.params.overridden (id)) { g.setColour (col::aqua); g.fillEllipse (b.getRight() - 8, 2, 5, 5); }
        else if (proc.ccFor (id) >= 0) { g.setColour (col::violet); g.fillEllipse (b.getRight() - 8, 2, 5, 5); }
    }
    void giantKnob (Graphics& g, float cx, float cy, float R, float ang)
    {
        const float r = R * .70f, a0 = -2.356f, st = 4.712f / 9;
        for (int i = 0; i <= 90; ++i) { const float t = a0 + 4.712f * (float) i / 90; const bool mj = i % 10 == 0; const float q0 = r * 1.09f, q1 = r * (mj ? 1.19f : i % 5 == 0 ? 1.15f : 1.125f); g.setColour (col::ink.withAlpha (mj ? 1.0f : .55f)); g.drawLine (cx + q0 * std::sin (t), cy - q0 * std::cos (t), cx + q1 * std::sin (t), cy - q1 * std::cos (t), mj ? 1.8f : 1.0f); }
        for (int i = 0; i < 10; ++i)
        {
            const float t = a0 + st * (float) i, q = r * 1.33f, x = cx + q * std::sin (t), y = cy - q * std::cos (t); const float sh = proc.amp.isLoaded (i) ? proc.amp.share (i) : 0.0f; const bool ld = proc.amp.isLoaded (i);
            if (sh > .01f) { g.setGradientFill ({ col::amber.withAlpha (.85f * std::min (1.0f, sh)), x, y, col::amber.withAlpha (0.0f), x + r * .21f, y, true }); g.fillEllipse (x - r * .21f, y - r * .21f, r * .42f, r * .42f); }
            text (g, juce::String (i + 1), { x - 16, y - 12, 32, 24 }, fSemi (r * .155f), sh > .4f ? Colour (0xff5a2c00) : col::ink.withAlpha (ld ? 1.0f : .42f));
        }
        for (int i = 4; i > 0; --i) { g.setColour (juce::Colours::black.withAlpha (.09f)); const float q = r * (1 + .035f * (float) i); g.fillEllipse (cx - q + 2, cy - q + 9, 2 * q, 2 * q); }
        g.setColour (Colour (0xff232326)); g.fillEllipse (cx - r * 1.035f, cy - r * 1.035f, r * 2.07f, r * 2.07f);
        const int teeth = 96;
        for (int i = 0; i < teeth; ++i)
        {
            const float t = 2 * kPi * (float) i / teeth + ang, li = .5f + .5f * std::cos (t + .65f); juce::Path w; w.addPieSegment (cx - r, cy - r, 2 * r, 2 * r, t, t + 2 * kPi / teeth * .62f, .8f);
            g.setColour (Colour (0xff57564f).interpolatedWith (Colour (0xfffdfcf8), li)); g.fillPath (w);
        }
        const float c = r * .82f; g.setColour (Colour (0xff6f6d68)); g.fillEllipse (cx - c - 1.5f, cy - c - 1.5f, 2 * c + 3, 2 * c + 3);
        // machined face: a conical highlight that stays still while the knob turns, like real metal
        const int seg = 120; for (int i = 0; i < seg; ++i) { const float t = 2 * kPi * (float) i / seg, s = std::pow (std::abs (std::cos (t - .75f)), 6.0f) * .8f + std::pow (std::abs (std::cos (t + .7f)), 14.0f) * .35f; juce::Path w; w.addPieSegment (cx - c, cy - c, 2 * c, 2 * c, t, t + 2 * kPi / seg + .02f, 0); g.setColour (Colour (0xffc4c2bb).interpolatedWith (juce::Colours::white, std::min (1.0f, s))); g.fillPath (w); }
        g.setColour (juce::Colours::black.withAlpha (.035f)); for (float q = c * .12f; q < c; q += 2.6f) g.drawEllipse (cx - q, cy - q, 2 * q, 2 * q, .7f);
        g.setColour (juce::Colours::white.withAlpha (.75f)); g.drawEllipse (cx - c + .8f, cy - c + .8f, 2 * c - 1.6f, 2 * c - 1.6f, 1.2f);
        const auto tf = juce::AffineTransform::rotation (ang).translated (cx, cy); juce::Path n; n.addRoundedRectangle (-3.6f, -c * .93f, 7.2f, c * .34f, 3.6f); g.setColour (Colour (0xff1c1c1f)); g.fillPath (n, tf);
        juce::Path dot; dot.addEllipse (-3.6f, -r * .955f, 7.2f, 7.2f); g.setColour (col::amber); g.fillPath (dot, tf);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { menu(); return; }
        grabKeyboardFocus(); start = par().getValue(); par().beginChangeGesture(); dragging = true; lastPos = e.position; if (onTouch) onTouch(); repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging) return; const auto d = e.position - lastPos; lastPos = e.position;
        start = clamp01 (start + (d.x * .6f - d.y) / (style == giant ? 320.0f : 190.0f) * (e.mods.isShiftDown() ? .12f : 1.0f)); set (start);
    }
    void mouseUp (const juce::MouseEvent&) override { if (dragging) { dragging = false; par().endChangeGesture(); repaint(); } }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) nudge (def()); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { nudge (par().getValue() + w.deltaY * (w.isReversed ? -1.0f : 1.0f) * (e.mods.isShiftDown() ? .04f : .16f)); }
    bool keyPressed (const juce::KeyPress& k) override
    {
        const float st = k.getModifiers().isShiftDown() ? .002f : .01f; if (k.isKeyCode (juce::KeyPress::upKey) || k.isKeyCode (juce::KeyPress::rightKey)) { nudge (par().getValue() + st); return true; }
        if (k.isKeyCode (juce::KeyPress::downKey) || k.isKeyCode (juce::KeyPress::leftKey)) { nudge (par().getValue() - st); return true; } return false;
    }
    float def() const { return defaultNorm ? defaultNorm() : par().getDefaultValue(); }
    void set (float v) { par().setValueNotifyingHost (snap ? snap (v) : v); }
    void nudge (float v) { par().beginChangeGesture(); set (clamp01 (v)); par().endChangeGesture(); }
    void menu()
    {
        juce::PopupMenu m; const int cc = proc.ccFor (id); m.addSectionHeader (label + "   " + valueText());
        m.addItem (1, "Learn a MIDI control"); m.addItem (2, cc >= 0 ? "Forget MIDI CC " + juce::String (cc) : "Forget MIDI control", cc >= 0); m.addItem (3, "Type a value..."); m.addItem (4, "Back to default");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [w = juce::Component::SafePointer<Knob> (this)] (int r)
        { if (w == nullptr) return; if (r == 1) w->proc.learnTarget = w->id; if (r == 2) { w->proc.clearCc (w->id); w->repaint(); } if (r == 3) w->type(); if (r == 4) w->nudge (w->def()); });
    }
    void type()
    {
        entry = std::make_unique<juce::TextEditor>(); addAndMakeVisible (*entry); entry->setBounds (getLocalBounds().withSizeKeepingCentre (std::min (getWidth(), 66), 22)); entry->setFont (fSemi (12)); entry->setJustification (juce::Justification::centred);
        entry->setText (valueText()); entry->selectAll(); entry->grabKeyboardFocus();
        auto done = [this] (bool ok) { if (entry == nullptr) return; const auto t = entry->getText(); juce::MessageManager::callAsync ([w = juce::Component::SafePointer<Knob> (this)] { if (w) w->entry.reset(); }); if (ok && t.containsAnyOf ("0123456789")) { float v = t.retainCharacters ("0123456789.-").getFloatValue(); const auto r = par().getNormalisableRange(); if (t.contains ("%") || (r.end <= 1.5f && std::abs (v) > r.end)) v /= 100; else if (t.containsIgnoreCase ("khz")) v *= 1000; else if (t.endsWithIgnoreCase (" s") && r.end > 100) v *= 1000; nudge (par().convertTo0to1 (r.getRange().clipValue (v))); } };
        entry->onReturnKey = [done] { done (true); }; entry->onEscapeKey = [done] { done (false); }; entry->onFocusLost = [done] { done (true); };
    }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        struct V : juce::AccessibilityValueInterface { V (Knob& q) : k (q) {} bool isReadOnly() const override { return false; } double getCurrentValue() const override { return k.par().convertFrom0to1 (k.par().getValue()); } void setValueAsString (const juce::String& t) override { setValue (t.getDoubleValue()); } void setValue (double v) override { k.nudge (k.par().convertTo0to1 ((float) v)); }
            AccessibleValueRange getRange() const override { auto r = k.par().getNormalisableRange(); return { { r.start, r.end }, (r.end - r.start) / 100.0 }; } juce::String getCurrentValueAsString() const override { return k.valueText(); } Knob& k; };
        return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::slider, juce::AccessibilityActions(), juce::AccessibilityHandler::Interfaces { std::make_unique<V> (*this) });
    }
    int id; juce::String label; Style style; Colour accent; bool bipolar, onDark = false, dragging = false, learning = false; float last = -1, start = 0; juce::Point<float> lastPos;
    std::function<float()> defaultNorm; std::function<float (float)> snap; std::function<juce::String (float)> custom; std::function<void()> onTouch; std::unique_ptr<juce::TextEditor> entry;
};

/** Push button: bound to an on/off parameter, or a plain action. */
struct Button : Widget
{
    enum Look { plate, lamp, toggle, power, tiny };
    Button (Processor& q, juce::String t, Look l, int param = -1, Colour c = col::amber) : Widget (q), title (std::move (t)), look (l), id (param), accent (c) { setTitle (title); setMouseCursor (juce::MouseCursor::PointingHandCursor); setWantsKeyboardFocus (true); }
    bool state() const { return id >= 0 ? proc.params.on (id) : get ? get() : false; }
    void tick() override { const bool s = state(); if (s != was) { was = s; repaint(); } }
    void click() { if (id >= 0) { auto& p = *proc.params.par[(size_t) id]; p.beginChangeGesture(); p.setValueNotifyingHost (p.getValue() > .5f ? 0.0f : 1.0f); p.endChangeGesture(); } if (onClick) onClick(); tick(); }
    void mouseUp (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && id >= 0) { menu(); return; } if (getLocalBounds().contains (e.getPosition()) && isEnabled()) click(); repaint(); }
    void menu() { juce::PopupMenu m; const int cc = proc.ccFor (id); m.addItem (1, "Learn a MIDI control"); m.addItem (2, "Forget MIDI control", cc >= 0); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [w = juce::Component::SafePointer<Button> (this)] (int r) { if (w && r == 1) w->proc.learnTarget = w->id; if (w && r == 2) w->proc.clearCc (w->id); }); }
    bool keyPressed (const juce::KeyPress& k) override { if (k == juce::KeyPress::spaceKey || k == juce::KeyPress::returnKey) { click(); return true; } return false; }
    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1); const bool s = state(), over = isMouseOver(), dn = isMouseButtonDown();
        if (look == power)
        {
            const float cx = b.getCentreX(), cy = b.getCentreY(), r = std::min (b.getWidth(), b.getHeight()) * .30f; if (s) { g.setGradientFill ({ col::red.withAlpha (.55f), cx, cy, col::red.withAlpha (0.0f), cx + r * 1.7f, cy, true }); g.fillEllipse (cx - r * 1.7f, cy - r * 1.7f, r * 3.4f, r * 3.4f); }
            g.setGradientFill ({ Colour (0xfff4f2ec), cx, cy - r, Colour (0xff7d7b76), cx, cy + r, false }); g.fillEllipse (cx - r, cy - r, 2 * r, 2 * r); const float q = r * .74f; g.setGradientFill ({ s ? Colour (0xffffb0a0) : Colour (0xff6a3a34), cx - q * .2f, cy - q * .3f, s ? Colour (0xffe52a1c) : Colour (0xff35110d), cx + q, cy + q, true }); g.fillEllipse (cx - q, cy - q, 2 * q, 2 * q); return;
        }
        if (look == toggle)
        {
            const float cx = b.getCentreX(), cy = b.getY() + 15; g.setColour (juce::Colours::black.withAlpha (.35f)); g.fillEllipse (cx - 10, cy - 8, 20, 20); g.setGradientFill ({ Colour (0xfffafaf6), cx, cy - 10, Colour (0xff85837d), cx, cy + 10, false }); g.fillEllipse (cx - 9.5f, cy - 9.5f, 19, 19); g.setColour (Colour (0xff17171a)); g.fillEllipse (cx - 5, cy - 5, 10, 10);
            const float d = s ? -1.0f : 1.0f; g.setGradientFill ({ Colour (0xffffffff), cx - 4, 0, Colour (0xff92908a), cx + 4, 0, false }); juce::Path p; p.addQuadrilateral (cx - 2.4f, cy, cx + 2.4f, cy, cx + 4.6f, cy + 14 * d, cx - 4.6f, cy + 14 * d); g.fillPath (p); g.fillEllipse (cx - 4.7f, cy + 14 * d - 4.7f, 9.4f, 9.4f);
            text (g, title, b.withTop (b.getBottom() - 13).expanded (12, 0), fSemi (9.8f, .04f), onDark ? col::pale : col::ink); if (s) led (g, cx + 17, cy, 2.8f, accent, 1); return;
        }
        const float rad = look == tiny ? 2.5f : 3.5f; g.setColour (juce::Colours::black.withAlpha (.3f)); g.fillRoundedRectangle (b.translated (0, 1.3f), rad);
        const bool lit = s && look != plate; const Colour top = lit && look == tiny ? accent.brighter (.2f) : Colour (0xff3c3d43), bot = lit && look == tiny ? accent.darker (.25f) : Colour (0xff17181b);
        g.setGradientFill ({ dn ? bot : top.brighter (over ? .15f : 0.0f), 0, b.getY(), dn ? top : bot, 0, b.getBottom(), false }); g.fillRoundedRectangle (b, rad); g.setColour (juce::Colours::black.withAlpha (.8f)); g.drawRoundedRectangle (b, rad, 1); g.setColour (juce::Colours::white.withAlpha (.12f)); g.drawLine (b.getX() + 3, b.getY() + 1.2f, b.getRight() - 3, b.getY() + 1.2f, 1);
        auto t = b; if (look == lamp) { led (g, b.getX() + 10, b.getCentreY(), 2.8f, accent, s ? 1.0f : 0.0f); t.removeFromLeft (14); }
        if (arrow) { juce::Path a; const float x = b.getRight() - 13, y = b.getCentreY(); a.addTriangle (x - 4, y - 2.2f, x + 4, y - 2.2f, x, y + 3); g.setColour (col::amber); g.fillPath (a); t.reduce (18, 0); }
        g.setFont (fSemi (std::min (12.0f, b.getHeight() * .52f), .03f)); g.setColour (lit && look == tiny ? Colour (0xff1a1206) : isEnabled() ? col::pale : col::pale.withAlpha (.35f)); g.drawFittedText (label ? label() : title, t.reduced (2, 0).toNearestInt(), juce::Justification::centred, 1, .75f);
        if (hasKeyboardFocus (false)) { g.setColour (accent.withAlpha (.7f)); g.drawRoundedRectangle (b, rad, 1.2f); }
    }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override { return std::make_unique<juce::AccessibilityHandler> (*this, id >= 0 ? juce::AccessibilityRole::toggleButton : juce::AccessibilityRole::button, juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this] { click(); })); }
    juce::String title; Look look; int id; Colour accent; bool was = false, onDark = false, arrow = false; std::function<bool()> get; std::function<void()> onClick; std::function<juce::String()> label;
};

/** Drop-down bound to a choice parameter. */
struct Choice : Widget
{
    Choice (Processor& q, int param, juce::String pre = {}) : Widget (q), id (param), prefix (std::move (pre)) { setTitle (q.params.par[(size_t) id]->getName (40)); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void tick() override { const int v = (int) proc.params (id); if (v != last) { last = v; repaint(); } }
    void paint (Graphics& g) override { auto b = getLocalBounds().toFloat().reduced (1); screen (g, b, 3.5f); juce::Path a; const float x = b.getRight() - 10, y = b.getCentreY(); a.addTriangle (x - 3.5f, y - 2, x + 3.5f, y - 2, x, y + 2.6f); g.setColour (col::amber); g.fillPath (a); g.setFont (fSemi (std::min (12.0f, b.getHeight() * .5f), .02f)); g.drawFittedText (prefix + proc.params.par[(size_t) id]->getCurrentValueAsText(), b.withTrimmedRight (15).withTrimmedLeft (4).toNearestInt(), juce::Justification::centred, 1, .75f); }
    void mouseDown (const juce::MouseEvent&) override
    {
        auto* p = dynamic_cast<juce::AudioParameterChoice*> (proc.params.par[(size_t) id]); if (! p) return; juce::PopupMenu m; for (int i = 0; i < p->choices.size(); ++i) m.addItem (i + 1, p->choices[i], true, i == p->getIndex());
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [p] (int r) { if (r > 0) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) (r - 1))); p->endChangeGesture(); } });
    }
    int id, last = -1; juce::String prefix;
};

/** One of several lamp buttons that set a choice parameter. */
struct Radio : Button
{
    Radio (Processor& q, juce::String t, int param, int val, Colour c) : Button (q, std::move (t), tiny, -1, c), pid (param), value (val)
    { get = [this] { return (int) proc.params (pid) == value; }; onClick = [this] { auto& p = *proc.params.par[(size_t) pid]; p.beginChangeGesture(); p.setValueNotifyingHost (p.convertTo0to1 ((float) value)); p.endChangeGesture(); }; }
    int pid, value;
};
} // namespace nk
