// MIT License - Copyright (c) fintonlabs.com
#pragma once
#include "Processor.h"

// The player's own sequence: up to 64 steps, four keys in each octave, and the lanes. Hold, slide and chord are switches under the
// notes. Loudness, move, chance, repeats and control share one tall lane, chosen from a row of previews, and each can go round at a length of its own.
class StepEditor : public juce::Component {
public:
    explicit StepEditor(MinimProcessor&);
    void tick();
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }
    juce::String status() const;               // the chosen step in words, for the foot of the window

    enum Lane { kHoldLane, kSlide, kChord, kLoud, kMove, kChance, kRepeat, kControl, kLanes };
    juce::Point<int> cellAt(int step, int key, int octave) const;   // the middle of a cell, for the tests
    juce::Point<int> laneAt(int step, int lane, float up = 0.5f) const;
    juce::Point<int> lengthAt() const { return lengthButton().getCentre(); }                 // of the lane that is open
    juce::Rectangle<int> preview(int l) const { const int all = getWidth() + 6, i = l - kLoud, x = i * all / 5; return { x, lanesTop() + 3 * kLaneH + 6, (i + 1) * all / 5 - 6 - x, kPreviewH }; }
    void setLength(int which, int length);     // 0: as long as the notes
    int lane = kLoud;                          // the one that is open
    int cursor = 0, cursorRow = 0;             // cursorRow counts keys up from the bottom of the lowest octave there is
    int lowest = 1;                            // the lowest of the four octaves shown: 0 is two down, 2 is as held
private:
    static constexpr int kGutter = 112, kTop = 22, kShown = 4, kRows = kShown * minim::kKeyRows, kLaneH = 17, kPreviewH = 28, kBarsH = 64, kValuesH = 14, kLengthDrag = 100;
    struct Held { int low[8], played[8], count; bool held; };
    Held chord() const;
    int notesOf(const minim::Phrase&, const minim::PhraseStep&, const Held&, int* out, bool* lowered = nullptr) const; // lowered: Range moved something
    int lanesTop() const { return getHeight() - 3 * kLaneH - kPreviewH - kBarsH - kValuesH - 12; }
    float rowH() const { return (float) (lanesTop() - 8 - kTop) / (float) kRows; }
    float rowY(int row) const { return (float) kTop + (float) (kRows - 1 - row) * rowH(); }
    int barsY() const { return getHeight() - kValuesH - kBarsH; }
    int laneY(int l) const { return l < kLoud ? lanesTop() + l * kLaneH : barsY(); }
    static int laneH(int l) { return l < kLoud ? kLaneH : kBarsH; }
    juce::Rectangle<int> lengthButton() const { return { 0, barsY() + 38, kGutter - 10, 22 }; }
    static int moveSpan(const minim::Phrase&);   // the lane shows an octave each way, or two once something needs it
    int valueAt(int l, int y) const;          // what a click at this height sets
    static float heightOf(int l, int value, int span) { return l == kMove ? (float) value / (float) span : (float) value / (l == kLoud ? (float) minim::kMaxLoud : l == kChance ? 100.0f : l == kRepeat ? (float) minim::kMaxRepeats : 127.0f); }
    void paintLane(juce::Graphics&, const minim::Phrase&, float dim);
    void paintPreviews(juce::Graphics&, const minim::Phrase&, float dim);
    static int model(int l) { return l == kLoud ? minim::lnLoud : l == kMove ? minim::lnMove : l == kChance ? minim::lnChance : l == kRepeat ? minim::lnRepeat : l == kControl ? minim::lnControl : -1; } // -1: part of the note itself
    float colW() const { return (float) (getWidth() - kGutter) / (float) juce::jmax(1, count()); }
    int noteCount() const { const auto ph = proc.phrase(); return ph ? (int) ph->steps.size() : 0; }
    int count() const { const auto ph = proc.phrase(); if (!ph) return 0; int n = (int) ph->steps.size(); for (const auto& l : ph->lanes) n = juce::jmax(n, l.length); return n; } // columns
    int stepAt(int x) const { return juce::jlimit(0, juce::jmax(0, count() - 1), (int) ((float) (x - kGutter) / colW())); }
    void scroll(int octaves);
    void fitOctaves();
    void apply(minim::Phrase&&);
    MinimProcessor& proc;
    std::shared_ptr<const minim::Phrase> shown, base, wrote; // drawn, as it was when the mouse went down, and the last one written here
    int part = -1, from = 0, lastStep = 0, shownStep = -2; long long shownCount = -2; bool setting = true, moved = false, pulled = false; uint32_t hash = 0; float wheel = 0;
};
