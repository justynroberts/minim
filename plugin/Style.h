// MIT License - Copyright (c) fintonlabs.com
// The colours, the type and the few drawing helpers every part of the window shares. See DESIGN.md.
#pragma once
#include <BinaryData.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace look {
using namespace juce;
// Graphite: one ground, one raised surface, hairlines. Violet is what Minim plays, teal is what you hold.
inline const Colour kGround { 0xff18181b }, kRaised { 0xff27272a }, kBeat { 0xff1f1f23 }, kLine { 0xff3f3f46 }, kText { 0xfffafafa }, kSoft { 0xffa1a1aa },
             kPlay { 0xffa855f7 }, kHold { 0xff14b8a6 }, kIvory { 0xffd4d4d8 };

inline Font font(float size, bool strong = false) {
    static const Typeface::Ptr regular = Typeface::createSystemTypefaceFor(BinaryData::FamiljenGroteskRegular_ttf, BinaryData::FamiljenGroteskRegular_ttfSize);
    static const Typeface::Ptr bold = Typeface::createSystemTypefaceFor(BinaryData::FamiljenGroteskBold_ttf, BinaryData::FamiljenGroteskBold_ttfSize);
    return Font(FontOptions(strong ? bold : regular).withHeight(size));
}
inline String noteName(int note) { static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return String(n[note % 12]) + String(note / 12 - 2); } // named the way Live does
inline void focusRing(Graphics& g, const Component& c, Rectangle<float> r) { if (c.hasKeyboardFocus(true)) { g.setColour(kText); g.drawRoundedRectangle(r, 5.0f, 1.5f); } }
}
