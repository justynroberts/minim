// MIT License - Copyright (c) fintonlabs.com
#pragma once
#include "Processor.h"

// The player's own sequence: up to 64 steps, four keys in each octave, and the lanes. Loudness, move, chance, repeats and control
// can each go round at a length of their own; the window is then as wide as the longest.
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
    juce::Point<int> lengthAt(int l) const { return { kGutter - 22, laneY(l) + laneH(l) / 2 }; }
    void setLength(int which, int length);     // 0: as long as the notes
    int lane = kLoud;                          // the one the length keys work on
    int cursor = 0, cursorRow = 0;             // cursorRow counts keys up from the bottom of the lowest octave there is
    int lowest = 1;                            // the lowest of the four octaves shown: 0 is two down, 2 is as held
private:
    static constexpr int kGutter = 112, kTop = 22, kShown = 4, kRows = kShown * minim::kKeyRows, kLaneH = 17, kLoudH = 40, kControlH = 34, kLengthDrag = 100;
    struct Held { int low[8], played[8], count; bool held; };
    Held chord() const;
    int notesOf(const minim::Phrase&, const minim::PhraseStep&, const Held&, int* out, bool* lowered = nullptr) const; // lowered: Range moved something
    int lanesTop() const { return getHeight() - kLoudH - kControlH - 6 * kLaneH - 12; }
    float rowH() const { return (float) (lanesTop() - 8 - kTop) / (float) kRows; }
    float rowY(int row) const { return (float) kTop + (float) (kRows - 1 - row) * rowH(); }
    int laneY(int l_) const { int y = lanesTop(); for (int l = 0; l < l_; ++l) y += laneH(l); return y + (l_ >= kLoud ? 4 : 0) + (l_ >= kMove ? 4 : 0) + (l_ >= kControl ? 4 : 0); }
    static int laneH(int l) { return l == kLoud ? kLoudH : l == kControl ? kControlH : kLaneH; }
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
