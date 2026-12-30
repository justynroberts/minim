// MIT License - Copyright (c) fintonlabs.com
// Laid out once at a fixed size and scaled as a whole. See DESIGN.md for the look.
#pragma once
#include "Processor.h"
#include "StepEditor.h"

class MinimLook : public juce::LookAndFeel_V4 {
public:
    MinimLook();
    void drawLinearSlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawComboBox(juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getLabelFont(juce::Label&) override;
    juce::Font getTextButtonFont(juce::TextButton&, int) override;
    void fillTextEditorBackground(juce::Graphics&, int, int, juce::TextEditor&) override;
    void drawTextEditorOutline(juce::Graphics&, int, int, juce::TextEditor&) override;
};

// The pattern: a grid of rungs you can edit, or a fixed sequence drawn as the notes it will send.
class StepGrid : public juce::Component {
public:
    explicit StepGrid(MinimProcessor&);
    void tick();
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent& e) override { paintNote = -1; edit(e, true); }
    void mouseDrag(const juce::MouseEvent& e) override { edit(e, false); }
    bool keyPressed(const juce::KeyPress&) override;
    void focusGained(FocusChangeType) override { repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }
    int cursor = 0;
private:
    static constexpr int kGutter = 58, kTop = 22;
    struct Chord { int low[8], played[8], count; bool held; };
    Chord chord() const;
    void paintPhrase(juce::Graphics&, const minim::Phrase&);
    int rowH() const { return juce::jmax(8, (getHeight() - kTop - 6) / (minim::kRungs + 2)); }
    float colW() const { return (float) (getWidth() - kGutter) / (float) minim::kSteps; }
    float colX(int t) const { return (float) kGutter + colW() * (float) t; }
    int rowY(int r) const { return kTop + r * rowH(); }
    int laneY(int which) const { return kTop + minim::kRungs * rowH() + 6 + which * rowH(); }
    void toggle(int step, int which) { proc.setValue(minim::stepParam(step, which), proc.value(minim::stepParam(step, which)) > 0.5f ? 0.0f : 1.0f); }
    void edit(const juce::MouseEvent&, bool first);
    MinimProcessor& proc; uint32_t hash = 0; int shownStep = -2, paintNote = -1;
};

// The groups, with Favourites, My patterns and All above them. One click shows that group's patterns.
class GroupList : public juce::ListBox, private juce::ListBoxModel {
public:
    explicit GroupList(MinimProcessor&);
    void show(const juce::String& group, bool searching);
    std::function<void(const juce::String&)> onChoose;
    int getNumRows() override { return names.size(); }
    juce::String getNameForRow(int r) override { return names[r]; }
    void paintListBoxItem(int, juce::Graphics&, int, int, bool) override;
    void selectedRowsChanged(int) override;
    void paintOverChildren(juce::Graphics&) override;
private:
    MinimProcessor& proc; juce::StringArray names; std::vector<int> counts; bool following = false;
};

// The patterns of one group, the favourites, all of them, or whatever the search finds. One click loads a pattern; its star keeps it.
class PatternList : public juce::ListBox, private juce::ListBoxModel {
public:
    static const juce::String kFavourites, kAll;
    explicit PatternList(MinimProcessor&);
    void setFilter(const juce::String&);
    void setGroup(const juce::String&);
    const juce::String& group() const { return shownGroup; }
    bool searching() const { return filter.isNotEmpty(); }
    void step(int delta);                      // the arrows walk what is listed
    void toggleFavourite(int index);
    std::function<void()> onView;              // the group, the search or the favourites changed
    bool keyPressed(const juce::KeyPress&) override;
    juce::Component* refreshComponentForRow(int, bool, juce::Component*) override;
    void tick();
    void resized() override { juce::ListBox::resized(); if (getSelectedRow() >= 0) scrollToEnsureRowIsOnscreen(getSelectedRow()); }
    int getNumRows() override { return (int) rows.size(); }
    juce::String getNameForRow(int r) override { return juce::isPositiveAndBelow(r, (int) rows.size()) ? rows[(size_t) r].name : juce::String(); }
    void paintListBoxItem(int, juce::Graphics&, int, int, bool) override;
    void selectedRowsChanged(int) override;
    void paintOverChildren(juce::Graphics&) override;
    int patternRows() const { int n = 0; for (const auto& r : rows) n += r.index >= 0; return n; }
    int patternAt(int r) const { return juce::isPositiveAndBelow(r, (int) rows.size()) ? rows[(size_t) r].index : -1; }
private:
    struct Row { int index; juce::String name; };
    struct Catcher;
    void rebuild();
    void select();
    void clicked(int row, bool star);
    int rowOf(int index) const { for (int r = 0; r < (int) rows.size(); ++r) if (index >= 0 && rows[(size_t) r].index == index) return r; return -1; }
    MinimProcessor& proc; std::vector<Row> rows; juce::String filter, shownGroup; int shown = -2, hover = -1, version = -1; bool following = false;
};

// One keyboard for both directions: the keys you hold, and the notes going out.
class Keys : public juce::Component {
public:
    explicit Keys(MinimProcessor& p) : proc(p) { setTitle("Keys held and notes sent"); setComponentID("display"); setInterceptsMouseClicks(false, false); }
    void tick();
    void paint(juce::Graphics&) override;
private:
    static constexpr int kLow = 24, kHigh = 108;
    MinimProcessor& proc; uint64_t out[2] = {}, in[2] = {};
};

// The eight slots: a click changes to one, or starts an empty one as a copy of what is playing.
class SlotRow : public juce::Component {
public:
    explicit SlotRow(MinimProcessor& p) : proc(p) { setTitle("Pattern slots"); setWantsKeyboardFocus(true); }
    void tick();
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent& e) override { hover = slotAt(e.x); repaint(); }
    void mouseExit(const juce::MouseEvent&) override { hover = -1; repaint(); }
    bool keyPressed(const juce::KeyPress&) override;
    void focusGained(FocusChangeType) override { cursor = proc.slot(); repaint(); }
    void focusLost(FocusChangeType) override { repaint(); }
    juce::Rectangle<int> slotBounds(int i) const { return { i * (getWidth() + 6) / minim::kSlots, 0, (getWidth() + 6) / minim::kSlots - 6, getHeight() }; }
    std::function<void(const juce::String&)> onSay;
    int cursor = 0;
private:
    int slotAt(int x) const { return juce::jlimit(0, minim::kSlots - 1, x * minim::kSlots / juce::jmax(1, getWidth() + 6)); }
    void choose(int);
    void empty(int);
    MinimProcessor& proc; juce::String shown; int hover = -1;
};

// Dragged onto a track, it drops the pattern there as a MIDI clip.
class ClipButton : public juce::TextButton {
public:
    explicit ClipButton(MinimProcessor& p) : juce::TextButton("Drag MIDI"), proc(p) { setMouseCursor(juce::MouseCursor::DraggingHandCursor); }
    void mouseDown(const juce::MouseEvent& e) override { dragged = false; juce::TextButton::mouseDown(e); }
    void mouseDrag(const juce::MouseEvent&) override;
    std::function<void(const juce::String&)> onProblem;
    bool dragged = false;
private:
    MinimProcessor& proc;
};

class Content : public juce::Component, private juce::Timer {
public:
    static constexpr int kWidth = 1220, kHeight = 840;
    explicit Content(MinimProcessor&);
    ~Content() override { setLookAndFeel(nullptr); }
    void paint(juce::Graphics&) override;
    void resized() override;
    void refresh() { timerCallback(); }

    juce::TextButton previous { "<" }, next { ">" }, favourite { "*" }, info { "i" }, fresh { "New pattern" }, panic { "All notes off" },
                     edit { "Edit steps" }, save { "Save" }, remove { "Delete" }, undo { "Undo" }, clear { "Clear" }, keep { "Save" }, cancel { "Cancel" };
    juce::ToggleButton on { "On" }, latch { "Latch" }, smooth { "Smooth" };
    juce::TextEditor search, nameBox;
    GroupList groups; PatternList list; StepGrid grid; StepEditor editor; SlotRow slots; Keys keys; ClipButton clip;
    juce::ComboBox mode, rate, key, reach, style, channel, moveBy, slotKeys, slotWhen;
    juce::Slider gate, swing, length, octaves, rise, shift, steps, control;
private:
    void timerCallback() override;
    void showAbout();
    void setNaming(bool);
    void finishSave();
    void say(const juce::String&);             // a line at the foot of the window, for a few seconds
    struct Place { int column, row; };
    struct Field { juce::Component* control; const char* label; Place at[2]; }; // beside the grid, beside the step editor
    std::vector<Field> fields;
    MinimProcessor& proc; MinimLook look;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderLinks;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboLinks;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonLinks;
    juce::String shownName, shownFoot, notice; bool shownFixed = false, shownFavourite = false, shownOwn = false, naming = false, stepsMoved = false; int shownMode = -1, shownIndex = -2, noticeLeft = 0;
    std::shared_ptr<const minim::Phrase> stepsFrom; // the sequence as it was when the length slider was picked up
};

class MinimEditor : public juce::AudioProcessorEditor {
public:
    explicit MinimEditor(MinimProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;
    Content content;
private:
    MinimProcessor& proc;
};
