// MIT License - Copyright (c) fintonlabs.com
#pragma once
#include "Processor.h"

// The player's own sequence: up to 64 steps, four keys in each octave, and a lane each for loudness, hold, slide, whole chord and move.
class StepEditor : public juce::Component {
public:
    explicit StepEditor(MinimProcessor&);
    void tick();
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { base = nullptr; }
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }
    juce::String status() const;               // the chosen step in words, for the foot of the window

    enum Lane { kLoud, kHoldLane, kSlide, kChord, kMove, kLanes };
    juce::Point<int> cellAt(int step, int key, int octave) const;   // the middle of a cell, for the tests
    juce::Point<int> laneAt(int step, int lane, float up = 0.5f) const;
    int cursor = 0, cursorRow = 0;             // cursorRow counts keys up from the bottom of the lowest octave there is
    int lowest = 1;                            // the lowest of the four octaves shown: 0 is two down, 2 is as held
private:
    static constexpr int kGutter = 84, kTop = 22, kShown = 4, kRows = kShown * minim::kKeyRows, kLaneH = 17, kLoudH = 40;
    struct Held { int low[8], played[8], count; bool held; };
    Held chord() const;
    int notesOf(const minim::Phrase&, const minim::PhraseStep&, const Held&, int* out, bool* lowered = nullptr) const; // lowered: Range moved something
    int lanesTop() const { return getHeight() - kLoudH - 4 * kLaneH - 4; }
    float rowH() const { return (float) (lanesTop() - 8 - kTop) / (float) kRows; }
    float rowY(int row) const { return (float) kTop + (float) (kRows - 1 - row) * rowH(); }
    int laneY(int lane) const { return lanesTop() + (lane == kLoud ? 0 : kLoudH + 4 + (lane - 1) * kLaneH); }
    float colW() const { return (float) (getWidth() - kGutter) / (float) juce::jmax(1, count()); }
    int count() const { const auto ph = proc.phrase(); return ph ? (int) ph->steps.size() : 0; }
    int stepAt(int x) const { return juce::jlimit(0, juce::jmax(0, count() - 1), (int) ((float) (x - kGutter) / colW())); }
    void scroll(int octaves);
    void fitOctaves();
    void apply(minim::Phrase&&);
    MinimProcessor& proc;
    std::shared_ptr<const minim::Phrase> shown, base, wrote; // drawn, as it was when the mouse went down, and the last one written here
    int part = -1, from = 0, lastStep = 0, shownStep = -2; bool setting = true, moved = false; uint32_t hash = 0; float wheel = 0;
};
