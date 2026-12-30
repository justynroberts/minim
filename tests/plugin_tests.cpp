// MIT License - Copyright (c) fintonlabs.com
// Drives the real processor and window without a DAW.  <program> --snapshots <folder>  also writes pictures of the window.
#include "Editor.h"
#include <cstdio>
using namespace minim;
static int checks = 0, failures = 0;
static void check(bool ok, const char* what) { ++checks; if (!ok) ++failures; std::printf("%s %s\n", ok ? "ok:  " : "FAIL:", what); }

struct Sent { int time, channel, note, velocity; bool on; bool operator==(const Sent& o) const { return time == o.time && channel == o.channel && note == o.note && velocity == o.velocity && on == o.on; } };

// A host's play head, so the processor sees a tempo and a song position.
struct Head : juce::AudioPlayHead {
    double ppq = 0, bpm = 120; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm(bpm); p.setPpqPosition(ppq); p.setIsPlaying(playing); return p; }
};

// Holds an A minor chord from the first block and collects the MIDI that comes out.
static std::vector<Sent> render(MinimProcessor& p, int blocks = 200, bool* silent = nullptr, bool release = true) {
    Head head; p.setPlayHead(&head); p.setRateAndBufferSizeDetails(48000, 512); p.prepareToPlay(48000, 512);
    juce::AudioBuffer<float> b(2, 512); std::vector<Sent> out; bool quiet = true;
    for (int i = 0; i < blocks; ++i) {
        juce::MidiBuffer m;
        if (i == 0) { for (int n : { 57, 60, 64 }) m.addEvent(juce::MidiMessage::noteOn(1, n, 0.8f), 0); m.addEvent(juce::MidiMessage::pitchWheel(1, 9000), 7); }
        if (release && i == blocks - 4) for (int n : { 57, 60, 64 }) m.addEvent(juce::MidiMessage::noteOff(1, n), 0);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 512; ++k) b.setSample(c, k, 0.5f);
        p.processBlock(b, m); quiet = quiet && b.getMagnitude(0, 512) == 0.0f;
        for (const auto e : m) { const auto msg = e.getMessage(); if (msg.isNoteOnOrOff()) out.push_back({ i * 512 + e.samplePosition, msg.getChannel(), msg.getNoteNumber(), msg.getVelocity(), msg.isNoteOn() }); else if (msg.isPitchWheel()) out.push_back({ i * 512 + e.samplePosition, msg.getChannel(), -1, msg.getPitchWheelValue(), true }); }
        head.ppq += 512.0 / 48000.0 * head.bpm / 60.0;
    }
    p.setPlayHead(nullptr); if (silent) *silent = quiet;
    return out;
}
static int notes(const std::vector<Sent>& s) { int n = 0; for (const auto& e : s) n += e.on && e.note >= 0; return n; }
static bool closed(const std::vector<Sent>& s) { int open[128] = {}; for (const auto& e : s) if (e.note >= 0) { open[e.note] += e.on ? 1 : -1; if (open[e.note] < 0 || open[e.note] > 1) return false; } for (int o : open) if (o) return false; return true; }

static void snapshot(const juce::File& dir, const juce::String& name, MinimProcessor& p, int width = 1220, std::function<void(MinimEditor&)> before = {}) {
    p.editorWidth = width; std::unique_ptr<MinimEditor> e(static_cast<MinimEditor*>(p.createEditor()));
    if (before) before(*e); e->content.refresh();
    const auto f = dir.getChildFile(name + ".png"); f.deleteFile(); juce::FileOutputStream out(f);
    juce::PNGImageFormat().writeImageToStream(e->createComponentSnapshot(e->getLocalBounds(), true, width > 1500 ? 1.0f : 2.0f), out);
}

// A real click or drag on a component, in its own coordinates.
static void drag(juce::Component& c, std::vector<juce::Point<int>> path, int clicks = 1) {
    const auto source = juce::Desktop::getInstance().getMainMouseSource(); const auto now = juce::Time::getCurrentTime(); const auto start = path.front().toFloat();
    auto event = [&](juce::Point<int> at) { return juce::MouseEvent(source, at.toFloat(), juce::ModifierKeys::leftButtonModifier, 0.5f, 0, 0, 0, 0, &c, &c, now, start, now, clicks, path.size() > 1); };
    c.mouseDown(event(path.front())); for (size_t i = 1; i < path.size(); ++i) c.mouseDrag(event(path[i])); if (clicks == 2) c.mouseDoubleClick(event(path.front())); c.mouseUp(event(path.back()));
}
static std::string own(const MinimProcessor& p) { const auto ph = p.phrase(); return ph ? writeSteps(*ph) : std::string("grid"); }
// A host that keeps its place from call to call. keys: note, then +velocity on or 0 off, all at the start of the first block.
struct Live {
    MinimProcessor& p; Head head; long long at = 0; std::vector<Sent> notes, controls;
    explicit Live(MinimProcessor& q) : p(q) { p.setPlayHead(&head); p.setRateAndBufferSizeDetails(48000, 512); p.prepareToPlay(48000, 512); }
    ~Live() { p.setPlayHead(nullptr); }
    void run(int blocks, std::vector<std::pair<int, bool>> keys = {}) {
        juce::AudioBuffer<float> b(2, 512);
        for (int i = 0; i < blocks; ++i) {
            juce::MidiBuffer m; if (i == 0) for (auto [n, down] : keys) m.addEvent(down ? juce::MidiMessage::noteOn(1, n, 0.8f) : juce::MidiMessage::noteOff(1, n), 0);
            head.ppq = (double) at / 24000.0; p.processBlock(b, m);
            for (const auto e : m) { const auto x = e.getMessage(); const int t = (int) at + e.samplePosition; if (x.isNoteOnOrOff()) notes.push_back({ t, x.getChannel(), x.getNoteNumber(), x.getVelocity(), x.isNoteOn() }); else if (x.isController()) controls.push_back({ t, x.getChannel(), x.getControllerNumber(), x.getControllerValue(), true }); }
            at += 512;
        }
    }
    int first(int note) const { for (const auto& e : notes) if (e.on && e.note == note) return e.time; return -1; }
};
static void setSteps(MinimProcessor& p, const char* steps) { Phrase ph; if (!readPhrase(std::string("0 0 57 0 | ") + steps, ph)) std::abort(); if (!p.ownActive()) p.editSteps(); p.setOwn(ph, true); }

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI init;
    // Never the user's own favourites: a file of our own, empty at the start.
    MinimProcessor::favouritesFile() = juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("minim-test", "").getChildFile("favourites.txt");
    MinimProcessor::favouritesFile().getParentDirectory().createDirectory(); MinimProcessor::useTrash = false;
    struct Tidy { juce::File f = MinimProcessor::favouritesFile().getParentDirectory(); ~Tidy() { f.deleteRecursively(); } } tidy;
    if (argc > 2 && juce::String(argv[1]) == "--snapshots") {
        const auto dir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]); dir.createDirectory();
        { MinimProcessor p; snapshot(dir, "grid", p); }
        { MinimProcessor p; render(p, 12, nullptr, false); snapshot(dir, "grid-playing", p); }
        { MinimProcessor p; p.loadPattern(findPattern("Shifting Sands with Bass")); render(p, 30, nullptr, false); snapshot(dir, "sequence", p); }
        { MinimProcessor p; p.loadPattern(findPattern("Riff Long Way Round")); snapshot(dir, "sequence-64", p); }
        { MinimProcessor p; p.loadPattern(findPattern("Trance Gate")); p.setValue(pOn, 0); snapshot(dir, "chords-off", p); }
        { MinimProcessor p; p.loadPattern(findPattern("Up and Down")); p.setValue(pOct, 3); snapshot(dir, "walk", p, MinimProcessor::kMinWidth); }
        { MinimProcessor p; p.newPattern(); snapshot(dir, "custom-large", p, MinimProcessor::kMaxWidth); }
        { MinimProcessor p; snapshot(dir, "favourites-none", p, 1220, [](MinimEditor& e) { e.content.groups.selectRow(0); }); }
        { MinimProcessor p; for (const char* n : { "Helix", "Acid Liquid", "Minor Steps Three with Bass", "Three Three Two" }) p.toggleFavourite(findPattern(n));
          p.loadPattern(findPattern("Acid Liquid")); snapshot(dir, "favourites", p, 1220, [](MinimEditor& e) { e.content.groups.selectRow(0); });
          p.loadPattern(findPattern("Psy Turn")); snapshot(dir, "bass", p, 1220, [](MinimEditor& e) { e.content.groups.selectRow(7); }); snapshot(dir, "all", p, 1220, [](MinimEditor& e) { e.content.groups.selectRow(2); });
          p.loadPattern(findPattern("Pop Beat Four Bars")); snapshot(dir, "drums", p, 1220); p.loadPattern(findPattern("Overtones Fourteen")); snapshot(dir, "overtones", p, 1220, [](MinimEditor& e) { e.content.groups.selectRow(13); }); p.loadPattern(findPattern("Bossa Guitar")); snapshot(dir, "guitar", p, 1220);
          MinimProcessor::favouritesFile().deleteFile(); }
        { MinimProcessor p; snapshot(dir, "search", p, 1220, [](MinimEditor& e) { e.content.search.setText("acid", false); e.content.search.onTextChange(); }); }
        { MinimProcessor p; snapshot(dir, "search-none", p, 1220, [](MinimEditor& e) { e.content.search.setText("zzzz", false); e.content.search.onTextChange(); }); }
        { MinimProcessor p; snapshot(dir, "focus", p, 1220, [](MinimEditor& e) { e.content.grid.cursor = 5; e.setVisible(true); e.addToDesktop(0); e.content.grid.grabKeyboardFocus(); }); }
        { MinimProcessor p; p.loadPattern(findPattern("Overtones Fourteen")); p.editSteps(); snapshot(dir, "steps-overtones", p); }
        { MinimProcessor p; setSteps(p, "1ob@120 _ 13 ~2od@70 . 1&3od&2oe@110 _ _ *ob@154 . 1+7@60 1+5 r . 4od@30 2-3"); render(p, 30, nullptr, false); snapshot(dir, "steps", p, 1220, [](MinimEditor& e) { e.content.editor.cursor = 5; }); }
        { MinimProcessor p; setSteps(p, "1ob@120 _ 13 ~2od@70 . 1&3od&2oe@110 _ _ *ob@154 . 1+7@60 1+5 r . 4od@30 2-3"); Phrase ph = *p.phrase(); setPhraseLength(ph, 64); p.setOwn(ph, true); snapshot(dir, "steps-64", p, MinimProcessor::kMinWidth); }
        { MinimProcessor p; setSteps(p, ". . . . . . . ."); snapshot(dir, "steps-empty", p); }
        { MinimProcessor p; p.setValue(pSlotKeys, 1); p.loadPattern(findPattern("Helix")); p.chooseSlot(1); p.loadPattern(findPattern("Shifting Sands with Bass")); p.chooseSlot(2); setSteps(p, "1ob@120 _ 13%75 ~2od@70 . 1&3od&2oe@110x3 _ _ *ob@154%50 . 1+7@60x2 1+5 | L 60 90 120 70 140 | M 0 0 0 5 0 -5 7 | T 10 30 60 90 127 90 60 -1 40 80 100 20 10 50 90 120");
          Live h(p); h.run(20, { { 57, true }, { 60, true }, { 64, true } }); p.chooseSlot(0); h.run(3); snapshot(dir, "lanes-slots", p, 1220, [](MinimEditor& e) { e.content.editor.cursor = 5; }); snapshot(dir, "lanes-small", p, MinimProcessor::kMinWidth);
          for (auto [l, name] : { std::pair<int, const char*>{ StepEditor::kMove, "lane-move" }, { StepEditor::kChance, "lane-chance" }, { StepEditor::kRepeat, "lane-repeats" }, { StepEditor::kControl, "lane-control" } }) snapshot(dir, name, p, 1220, [which = l](MinimEditor& e) { e.content.editor.lane = which; });
          snapshot(dir, "lanes-focus", p, 1220, [](MinimEditor& e) { e.setVisible(true); e.addToDesktop(0); e.content.editor.lane = StepEditor::kMove; e.content.editor.grabKeyboardFocus(); }); snapshot(dir, "slots-focus", p, 1220, [](MinimEditor& e) { e.setVisible(true); e.addToDesktop(0); e.content.slots.grabKeyboardFocus(); e.content.slots.cursor = 5; }); }
        { MinimProcessor p; p.loadPattern(findPattern("Overtones Fourteen")); p.editSteps(); snapshot(dir, "saving", p, 1220, [](MinimEditor& e) { e.content.save.onClick(); }); }
        { MinimProcessor p; snapshot(dir, "mine-none", p, 1220, [](MinimEditor& e) { e.content.groups.selectRow(1); });
          p.loadPattern(findPattern("Overtones Fourteen")); if (p.savePattern("Ferry Home").isNotEmpty()) std::abort(); p.newPattern(); if (p.savePattern("Late Lift").isNotEmpty()) std::abort(); p.toggleFavourite(p.findMine("Ferry Home")); MinimProcessor::patternsFolder().getChildFile("broken.minim").replaceWithText("x");
          p.loadPattern(p.findMine("Ferry Home")); snapshot(dir, "mine", p, 1220, [](MinimEditor& e) { e.content.groups.selectRow(1); });
          Phrase ph = *p.phrase(); setCell(ph.steps[1], 3, 3, true); p.setOwn(ph, true); snapshot(dir, "mine-changed", p, 1220, [](MinimEditor& e) { e.content.groups.selectRow(1); }); }
        { MinimProcessor p; setSteps(p, "1 2 3 4 1od . . ."); snapshot(dir, "steps-focus", p, 1220, [](MinimEditor& e) { e.setVisible(true); e.addToDesktop(0); e.content.editor.cursor = 2; e.content.editor.grabKeyboardFocus(); }); }
        return 0;
    }

    { MinimProcessor p; bool silent = false; const auto s = render(p, 200, &silent);
      check(notes(s) > 12, "holding a chord sends notes out as MIDI");
      check(closed(s), "and every one of them is ended once the keys are let go");
      check(silent, "it makes no sound of its own");
      bool bend = false; for (const auto& e : s) bend = bend || (e.note < 0 && e.time == 7 && e.velocity == 9000); check(bend, "pitch bend and the rest pass through on their own sample");
      check(p.producesMidi() && p.acceptsMidi() && !p.isMidiEffect(), "hosts see an instrument with MIDI in and out"); }

    { MinimProcessor p; bool all = true; int n = p.getNumPrograms();
      for (int i = 0; i < n; ++i) { p.loadPattern(i); all = all && p.patternIndex() == i && p.getCurrentProgram() == i && notes(render(p, 400)) > 2; }
      check(n == 366 && all, "all 366 patterns load through the real parameters, read back by name and play"); }

    { MinimProcessor p; p.loadPattern(findPattern("Acid Liquid")); p.setValue(pSwing, 0.3f); p.setValue(pChannel, 4); p.setValue(pShift, -1);
      juce::MemoryBlock saved; p.getStateInformation(saved);
      MinimProcessor q; q.setStateInformation(saved.getData(), (int) saved.getSize());
      bool same = true; for (int i = 0; i < kNumParams; ++i) same = same && juce::exactlyEqual(p.value(i), q.value(i));
      check(same && q.getCurrentProgram() == p.getCurrentProgram(), "a saved session restores every setting exactly");
      check(render(p) == render(q), "and sends exactly the same notes");
      q.setValue(stepParam(2, tNote), 7); q.setCurrentProgram(q.getCurrentProgram()); check((int) q.value(stepParam(2, tNote)) == 7, "a host repeating the current program changes nothing");
      const char junk[] = "not a session"; q.setStateInformation(junk, sizeof junk); check((int) q.value(stepParam(2, tNote)) == 7 && (int) q.value(pChannel) == 4, "damaged state is ignored"); }

    { MinimProcessor p; p.loadPattern(findPattern("Helix")); const float before = p.value(stepParam(1, tNote));
      p.loadPattern(findPattern("Acid Liquid")); check(p.phrase() != nullptr && juce::exactlyEqual(p.value(stepParam(1, tNote)), before), "a fixed sequence leaves your grid as it was");
      p.setValue(pLatch, 1); p.setValue(pKey, 3); p.setValue(pChannel, 9); p.loadPattern(findPattern("Roller"));
      check(p.value(pLatch) > 0.5f && (int) p.value(pKey) == 3 && (int) p.value(pChannel) == 9 && p.value(pOn) > 0.5f, "choosing a pattern leaves latch, key and the output alone");
      p.newPattern(); check(p.phrase() == nullptr && p.patternName() == "Custom", "New pattern writes a grid of your own"); }

    { MinimProcessor p; auto s = render(p, 20, nullptr, false); juce::AudioBuffer<float> b(2, 512); juce::MidiBuffer m; p.processBlockBypassed(b, m);
      for (const auto e : m) s.push_back({ 0, e.getMessage().getChannel(), e.getMessage().getNoteNumber(), 0, e.getMessage().isNoteOn() }); check(closed(s), "bypass ends what was sounding");
      MinimProcessor q; auto t = render(q, 20, nullptr, false); q.allNotesOff(); q.processBlock(b, m); for (const auto e : m) t.push_back({ 0, e.getMessage().getChannel(), e.getMessage().getNoteNumber(), 0, e.getMessage().isNoteOn() }); check(closed(t), "and so does All notes off"); }

    { MinimProcessor p; juce::MemoryBlock saved; p.getStateInformation(saved); std::vector<float> before; for (auto* x : p.getParameters()) before.push_back(x->getValue());
      for (float at : { 0.604f, 0.4f }) for (auto* x : p.getParameters()) x->setValueNotifyingHost(at);
      p.setStateInformation(saved.getData(), (int) saved.getSize()); int off = 0; for (int i = 0; i < p.getParameters().size(); ++i) off += std::abs(p.getParameters()[i]->getValue() - before[(size_t) i]) > 1e-4f;
      for (auto* x : p.getParameters()) x->setValueNotifyingHost(0.604f); p.setStateInformation(saved.getData(), (int) saved.getSize()); for (int i = 0; i < p.getParameters().size(); ++i) off += std::abs(p.getParameters()[i]->getValue() - before[(size_t) i]) > 1e-4f;
      check(off == 0, "a restored session gives the host exact values, even for a switch it had left half way"); }

    // ---- the step editor ----
    { MinimProcessor p; std::unique_ptr<MinimEditor> e(static_cast<MinimEditor*>(p.createEditor())); auto& c = e->content; auto& s = c.editor;
      p.loadPattern(findPattern("Overtones Fourteen")); c.refresh(); const auto before = render(p); check(c.edit.isEnabled() && !s.isVisible() && !c.clear.isEnabled(), "a built-in sequence offers Edit steps");
      c.edit.onClick(); check(p.ownActive() && s.isVisible() && !c.grid.isVisible() && !c.edit.isEnabled(), "Edit steps opens the step editor on a copy"); check(render(p) == before && notes(before) > 10, "and the copy sounds exactly the same");
      c.undo.onClick(); check(p.patternIndex() == findPattern("Overtones Fourteen") && c.grid.isVisible(), "Undo goes back to the built-in one");
      setSteps(p, ". . . . . . . ."); c.refresh();
      drag(s, { s.cellAt(0, 0, 2) }); check(own(p) == "1 . . . . . . .", "a click adds a note"); drag(s, { s.cellAt(0, 2, 3) }); check(own(p) == "1&3od . . . . . . .", "a second on the same step stacks one, in its own octave");
      drag(s, { s.cellAt(0, 0, 2) }); check(own(p) == "3od . . . . . . .", "a click on a note takes it away again");
      drag(s, { s.cellAt(1, 1, 2), s.cellAt(4, 1, 2) }); check(own(p) == "3od 2 2 2 2 . . .", "a quick drag draws every step it passes"); c.undo.onClick(); check(own(p) == "3od . . . . . . .", "and Undo takes the whole drag back");
      drag(s, { s.cellAt(1, 1, 2), s.cellAt(1, 2, 2), s.cellAt(1, 3, 2) }); check(own(p) == "3od 4 . . . . . .", "dragging up inside a step moves the note, it does not smear");
      drag(s, { s.laneAt(2, StepEditor::kHoldLane), s.laneAt(3, StepEditor::kHoldLane) }); check(own(p) == "3od 4 _ _ . . . .", "Hold makes a note longer, a step at a time");
      drag(s, { s.laneAt(5, StepEditor::kHoldLane) }); check(own(p) == "3od 4 _ _ . . . .", "but there is nothing to hold after a rest");
      drag(s, { s.laneAt(1, StepEditor::kLoud, 0.99f) }); check(p.phrase()->steps[1].velocity > 150, "the loudness lane goes up to an accent"); drag(s, { s.laneAt(1, StepEditor::kLoud, 0.0f) }); check(p.phrase()->steps[1].velocity == 1, "and down to a whisper, never to nothing");
      drag(s, { s.laneAt(1, StepEditor::kSlide) }); check(p.phrase()->steps[1].slide, "Slide marks a step"); s.lane = StepEditor::kMove; drag(s, { s.laneAt(1, StepEditor::kMove, 0.774f) }); check(p.phrase()->steps[1].shift == 7, "a click in Move shifts it, seven here"); drag(s, { s.laneAt(1, StepEditor::kMove), s.laneAt(1, StepEditor::kMove, 1.8f) }); check(p.phrase()->steps[1].shift == 24, "and dragging on past the edge goes to two octaves"); drag(s, { s.laneAt(1, StepEditor::kMove) }, 2); check(p.phrase()->steps[1].shift == 0, "and a double click puts it back");
      drag(s, { s.laneAt(4, StepEditor::kChord) }); check(p.phrase()->steps[4].chord, "Chord fills a step with every key held"); drag(s, { s.cellAt(1, 3, 2) }); check(own(p) == "3od . . . * . . .", "removing a note removes what held it");
      setSteps(p, "1 2 3"); c.refresh(); c.steps.setValue(6, juce::sendNotificationSync); check(own(p) == "1 2 3 1 2 3", "lengthening goes on repeating"); c.steps.onDragStart(); c.steps.setValue(2, juce::sendNotificationSync); c.steps.setValue(6, juce::sendNotificationSync); c.steps.onDragEnd(); check(own(p) == "1 2 3 1 2 3", "dragging the length down and back loses nothing");
      c.moveBy.setSelectedId(4, juce::sendNotificationSync); check(p.phrase()->scale == skMinor, "Move can count in a scale");
      { p.setValue(pReach, 1); setSteps(p, "1 1of"); s.cursor = 1; check(s.status().contains("brought down by Range"), "a note that Range pulls down says so"); s.cursor = 0; check(!s.status().contains("Range"), "and one it leaves alone does not"); p.setValue(pReach, 2); setSteps(p, "1 2 3 1 2 3"); c.refresh(); c.moveBy.setSelectedId(4, juce::sendNotificationSync); }
      s.cursor = 1; s.cursorRow = 8; s.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)); check(own(p) == "1 12 3 1 2 3", "Return adds a note from the keyboard"); s.keyPressed(juce::KeyPress('h', juce::ModifierKeys(), 'h')); check(own(p) == "1 _ 3 1 2 3", "h holds");
      s.keyPressed(juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0)); check(own(p) == "1 12 3 1 2 3", "and the undo key works");
      juce::MemoryBlock saved; p.getStateInformation(saved); MinimProcessor q; q.setStateInformation(saved.getData(), (int) saved.getSize()); check(own(q) == own(p) && q.phrase()->scale == skMinor && render(q) == render(p) && notes(render(q)) > 10, "the project keeps your steps and plays them the same");
      p.loadPattern(0); check(own(p) == "grid", "choosing another pattern leaves it"); p.undo(); check(own(p) == "1 12 3 1 2 3", "and Undo brings back steps that were never saved");
      c.refresh(); c.clear.onClick(); check(phraseEmpty(*p.phrase()) && !c.clip.isEnabled(), "Clear empties it, and there is then nothing to drag"); bool named = true; for (auto* k : c.getChildren()) named = named && k->getTitle().isNotEmpty() && (k->getWantsKeyboardFocus() || !k->isEnabled() || k->getComponentID() == "display"); check(named, "every control beside the step editor has a name and can be reached by keyboard"); }

    // ---- lanes ----
    { MinimProcessor p; std::unique_ptr<MinimEditor> e(static_cast<MinimEditor*>(p.createEditor())); auto& c = e->content; auto& s = c.editor; using S = StepEditor;
      setSteps(p, "1 2 3 ."); c.refresh();
      const auto open = [&](int l) { drag(s, { s.preview(l).getCentre() }); };
      open(S::kChance); check(s.lane == S::kChance && own(p) == "1 2 3 .", "a click on a preview opens that lane and changes nothing"); drag(s, { s.laneAt(0, S::kChance, 0.6f), s.laneAt(1, S::kChance, 0.6f) }); check(own(p) == "1%60 2%60 3 .", "Chance is drawn across like the rest"); drag(s, { s.laneAt(0, S::kChance) }, 2); check(own(p) == "1 2%60 3 .", "a double click puts it back");
      open(S::kRepeat); drag(s, { s.laneAt(2, S::kRepeat, 0.3f) }); check(own(p) == "1 2%60 3x3 .", "a click on the third block repeats three times"); drag(s, { s.laneAt(2, S::kRepeat, 1.0f) }); check(own(p) == "1 2%60 3x8 .", "and the top is eight"); drag(s, { s.laneAt(3, S::kRepeat) }); check(own(p) == "1 2%60 3x8 .", "a rest has nothing to repeat");
      open(S::kControl); drag(s, { s.laneAt(0, S::kControl, 1.0f), s.laneAt(3, S::kControl, 1.0f) }); check(p.phrase()->control && controlAt(*p.phrase(), 3) == 127, "the control lane is drawn across, rests too"); drag(s, { s.laneAt(1, S::kControl) }, 2); check(controlAt(*p.phrase(), 1) == -1 && controlAt(*p.phrase(), 0) == 127, "and a double click leaves a step out");
      const auto was = own(p); drag(s, { s.laneAt(0, S::kControl, 0.0f).translated(0, 8) }); check(own(p) == was && controlAt(*p.phrase(), 0) == 127, "a click on the numbers changes nothing"); open(S::kLoud);
      s.setLength(S::kLoud, 3); check(p.phrase()->lanes[lnLoud].length == 3, "a lane can have a length of its own"); drag(s, { s.lengthAt(), s.lengthAt().translated(0, -24) }); check(p.phrase()->lanes[lnLoud].length == 7 && s.cellAt(0, 0, 2).x < s.cellAt(1, 0, 2).x, "pulled on its number, here to seven");
      drag(s, { s.laneAt(5, S::kLoud, 0.5f) }); check(std::abs(p.phrase()->lanes[lnLoud].v[5] - 80) < 6, "and its steps past the end of the notes can be set"); check(s.status().startsWith("Step 6: C"), "where the notes have come round again"); drag(s, { s.cellAt(5, 0, 2) }); check(own(p).find("12%60") != std::string::npos, "and drawing there draws in the step it repeats");
      s.lane = S::kLoud; s.keyPressed(juce::KeyPress(',', juce::ModifierKeys(), ',')); check(p.phrase()->lanes[lnLoud].length == 6, "the keys change a length too"); s.keyPressed(juce::KeyPress('/', juce::ModifierKeys(), '/')); check(p.phrase()->lanes[lnLoud].length == 0, "and put it back"); c.undo.onClick(); check(p.phrase()->lanes[lnLoud].length == 6, "Undo knows about lengths");
      s.cursor = 0; s.keyPressed(juce::KeyPress('p', juce::ModifierKeys(), 'p')); s.keyPressed(juce::KeyPress('r', juce::ModifierKeys(), 'r')); check(own(p).rfind("1%75x2", 0) == 0 && s.lane == S::kRepeat, "p and r set chance and repeats from the keyboard, and open the lane"); check(s.status().contains("plays 75%") && s.status().contains("struck 2 times") && s.status().contains("control 74 at 127"), "and the foot of the window says so");
      juce::MemoryBlock saved; p.getStateInformation(saved); MinimProcessor q; q.setStateInformation(saved.getData(), (int) saved.getSize()); check(samePhrase(*p.phrase(), *q.phrase()), "the project keeps every lane"); check(p.savePattern("Lanes").isEmpty(), "and so"); p.loadPattern(0); p.loadPattern(p.findMine("Lanes")); check(samePhrase(*p.phrase(), *q.phrase()), "does a saved pattern"); p.deletePattern(p.findMine("Lanes"));
      p.setValue(pControl, 1); { Live h(p); h.run(60, { { 57, true } }); check(!h.controls.empty() && h.controls[0].time == 0 && h.controls[0].note == 1 && h.controls[0].velocity == 127, "the control goes out as MIDI, on the number that was chosen"); }
      juce::String problem; const auto f = p.writeClip(problem); juce::FileInputStream in(f); juce::MidiFile m; int cc = 0; if (in.openedOk() && m.readFrom(in)) for (const auto* x : *m.getTrack(0)) cc += x->message.isController(); check(cc > 0, "and into the clip"); f.deleteFile();
      c.clear.onClick(); check(phraseEmpty(*p.phrase()) && !p.phrase()->control && p.phrase()->lanes[lnLoud].length == 0, "Clear clears the lanes"); }

    // ---- slots ----
    { MinimProcessor p; std::unique_ptr<MinimEditor> e(static_cast<MinimEditor*>(p.createEditor())); auto& c = e->content; auto& row = c.slots; const auto click = [&](int i) { drag(row, { row.slotBounds(i).getCentre() }); c.refresh(); };
      p.loadPattern(findPattern("Helix")); const auto helix = render(p); click(1); check(p.slot() == 1 && p.slotFilled(0) && p.patternName() == "Helix", "an empty slot starts as a copy of what is playing"); p.loadPattern(findPattern("Acid Liquid")); const auto acid = render(p);
      click(2); setSteps(p, "1 . 3 . 4%90x2 _ | L 60 90 120"); const auto steps = render(p); click(0); check(p.slot() == 0 && p.patternName() == "Helix" && render(p) == helix, "going back finds the first as it was"); click(1); check(p.patternName() == "Acid Liquid" && render(p) == acid, "and the second"); click(2); check(p.ownActive() && render(p) == steps, "and steps of your own");
      p.setValue(pGate, 0.21f); click(0); click(2); check(std::abs(p.value(pGate) - 0.21f) < 1e-4f, "what is changed in a slot stays in it"); p.setValue(pKey, 4); p.setValue(pLatch, 1); click(0); check((int) p.value(pKey) == 4 && p.value(pLatch) > 0.5f, "key and latch are not the slot's to change"); p.setValue(pLatch, 0); p.setValue(pKey, 0);
      click(2); Phrase ph = *p.phrase(); setCell(ph.steps[1], 0, 2, true); p.setOwn(ph, true); click(1); p.undo(); check(p.slot() == 2 && own(p).rfind("1 . 3", 0) == 0, "Undo goes back to the slot the change was made in"); click(1); check(p.patternName() == "Acid Liquid", "and leaves the other alone");
      row.cursor = 0; row.keyPressed(juce::KeyPress(juce::KeyPress::deleteKey)); check(!p.slotFilled(0), "Delete empties a slot"); p.undo(); check(p.slotFilled(0) && p.slotName(0) == "Helix", "and Undo brings it back"); row.keyPressed(juce::KeyPress('2', juce::ModifierKeys(), '2')); p.emptySlot(p.slot()); check(p.slotFilled(p.slot()), "the one that is playing cannot be emptied");
      juce::MemoryBlock saved; p.getStateInformation(saved); MinimProcessor q; q.setStateInformation(saved.getData(), (int) saved.getSize()); check(q.slot() == p.slot() && q.slotFilled(2) && !q.slotFilled(3) && q.slotName(0) == "Helix", "a project keeps its slots"); q.chooseSlot(2); p.chooseSlot(2); check(render(q) == render(p) && samePhrase(*p.phrase(), *q.phrase()), "and each plays the same");
      const char* old = "<Minim version=\"1\" program=\"3\"/>"; juce::MemoryBlock before; if (const auto xml = juce::parseXML(old)) juce::AudioProcessor::copyXmlToBinary(*xml, before); q.setStateInformation(before.getData(), (int) before.getSize()); check(q.slot() == 0 && !q.slotFilled(1) && !q.canUndo(), "a project from before slots opens with one"); }
    { MinimProcessor p; setSteps(p, "1"); p.chooseSlot(1); setSteps(p, "2"); p.chooseSlot(2); setSteps(p, "3"); p.setValue(pSlotKeys, 1); p.chooseSlot(0);
      Live h(p); h.run(40, { { 57, true }, { 60, true }, { 64, true } }); h.run(1, { { 1, true } }); h.run(10, { { 1, false } }); check(p.waitingSlot() == 1 && p.slot() == 0, "a key chooses a slot, and it waits for the bar"); h.run(150); check(h.first(60) == 96000, "the change is exactly on the bar line"); check(own(p) == "1", "before the window has caught up");
      h.run(5); p.followSlots(); check(p.slot() == 1 && own(p) == "2", "then the window follows"); h.run(1, { { 2, true } }); h.run(200); h.run(1, { { 0, true } }); h.run(200); p.followSlots(); check(p.slot() == 0 && own(p) == "1" && p.slotFilled(2), "two changes before it looks are no trouble"); p.setOwn([] { Phrase x; readPhrase("0 0 57 0 | 4", x); return x; }(), true); h.run(60); check(h.first(69) > 0, "and edits are heard straight away again");
      check(p.chooseSlot(2) == MinimProcessor::Chose::waiting, "a click while keys are held waits for the bar too"); p.chooseSlot(0); h.run(200); p.followSlots(); check(p.slot() == 0, "and a click on the one playing calls it off"); h.run(5, { { 57, false }, { 60, false }, { 64, false } }); check(closed(h.notes), "no note is left hanging"); bool low = false; for (const auto& n : h.notes) low = low || n.note < 12; check(!low, "and no slot key goes on to the synth"); }

    // ---- saved patterns ----
    { MinimProcessor p; std::unique_ptr<MinimEditor> e(static_cast<MinimEditor*>(p.createEditor())); auto& c = e->content; const int factory = (int) namedPatterns().size();
      check(p.savePattern("  ").isNotEmpty() && p.savePattern("roller").isNotEmpty() && p.patternCount() == factory, "a saved pattern needs a name, and not a built-in one's");
      setSteps(p, "1ob@120 _ 13 ~2od@70 . 1&3od@110 *ob 1+7"); p.setValue(pGate, 0.8f); p.setValue(pRate, 1); const auto sound = render(p);
      c.refresh(); c.save.onClick(); check(c.nameBox.isVisible() && !c.edit.isVisible() && c.nameBox.getText() == "Roller 2", "Save asks for a name, and suggests one from the pattern you started with"); c.nameBox.setText("Night/Bus: 1", false); c.keep.onClick(); c.refresh();
      const int at = p.findMine("NightBus 1"); check(at == factory && p.patternIndex() == at && p.patternName() == "NightBus 1" && c.list.group() == "My patterns" && c.list.patternRows() == 1 && !c.nameBox.isVisible(), "and the pattern is listed under My patterns, without the letters a file cannot have");
      p.loadPattern(findPattern("Helix")); c.refresh(); p.loadPattern(at); check(render(p) == sound, "loaded again it plays exactly the same");
      MinimProcessor other; check(other.findMine("nightbus 1") == factory, "another copy of Minim finds it"); other.loadPattern(factory); check(render(other) == sound && other.getCurrentProgram() == p.getCurrentProgram() - findPattern("Helix"), "and plays it the same, without touching the host's program");
      c.refresh(); Phrase ph = *p.phrase(); ph.steps[4] = ph.steps[0]; p.setOwn(ph, true); check(p.patternIndex() == -1 && p.patternName() == "NightBus 1" && p.suggestedName() == "NightBus 1", "once changed it keeps its name, ready to be saved over"); check(p.savePattern("NightBus 1").isEmpty() && p.patternCount() == factory + 1 && p.patternIndex() == factory, "and saving over it makes no second one");
      p.loadPattern(findPattern("Overtones Ten")); p.savePattern("Tens"); check(p.ownActive() && p.patternName() == "Tens", "a built-in sequence saved under a new name becomes yours");
      p.loadPattern(findPattern("Sky Climber")); p.setValue(stepParam(2, tNote), 7); p.setValue(pSwing, 0.4f); const auto grid = render(p); p.savePattern("Alpha"); p.loadPattern(0); p.setValue(pSwing, 0); p.loadPattern(p.findMine("Alpha")); check(render(p) == grid && p.phrase() == nullptr, "a grid can be saved too, with its settings");
      p.toggleFavourite(p.findMine("Tens")); c.list.setGroup("Favourites"); check(c.list.patternRows() == 1 && c.list.patternAt(0) == p.findMine("Tens"), "a saved pattern can be a favourite");
      c.search.setText("tens", false); c.search.onTextChange(); check(c.list.patternRows() == 1, "and the search finds it"); c.search.setText("", false); c.search.onTextChange();
      juce::MemoryBlock saved; p.loadPattern(p.findMine("Tens")); p.getStateInformation(saved); c.refresh(); c.remove.onClick(); c.refresh(); check(p.findMine("Tens") < 0 && p.favouriteCount() == 0 && p.ownActive() && p.patternCount() == factory + 2, "Delete takes it off the list and out of the favourites, and it plays on");
      MinimProcessor q; q.setStateInformation(saved.getData(), (int) saved.getSize()); check(q.ownActive() && notes(render(q)) > 10, "a project that uses a deleted pattern still plays it");
      const auto dir = MinimProcessor::patternsFolder(); dir.getChildFile("a.minim").replaceWithText("not a pattern"); dir.getChildFile("b.minim").replaceWithText("Minim pattern 1\nname=Bad\nsteps=0 0 57 0 | 1 zz\n"); dir.getChildFile("c.minim").replaceWithText("Minim pattern 1\nname=Roller\ngate=99\nrate=-4\nwhat=1\nstep1Note=3\n"); p.loadSaved();
      check(p.unreadable == 2 && p.findMine("Roller copy") > 0, "damaged files are counted and left alone, and a borrowed name is told apart"); p.loadPattern(p.findMine("Roller copy")); check(juce::exactlyEqual(p.value(pGate), 1.0f) && p.value(pRate) >= 0, "and settings out of range are brought back in"); }

    MinimProcessor::patternsFolder().deleteRecursively();

    // ---- the clip ----
    { MinimProcessor p; setSteps(p, "1 . 13 ~2od _ . . ."); juce::String problem; const auto f = p.writeClip(problem); juce::FileInputStream in(f); juce::MidiFile m; const bool read = in.openedOk() && m.readFrom(in);
      int on = 0; double end = 0; std::vector<int> pitches; if (read) { for (const auto* h : *m.getTrack(0)) { if (h->message.isNoteOn()) { ++on; pitches.push_back(h->message.getNoteNumber()); } if (h->message.isEndOfTrackMetaEvent()) end = h->message.getTimeStamp(); } }
      check(problem.isEmpty() && read && m.getTimeFormat() == 960 && on == 4 && pitches == std::vector<int>({ 57, 57, 64, 72 }), "Drag MIDI writes a file with the notes that are heard"); check(juce::exactlyEqual(end, 1920.0), "as long as the pattern: eight sixteenths are half a bar");
      p.setOwn(blankPhrase(), true); f.deleteFile(); }

    MinimProcessor p; std::unique_ptr<MinimEditor> e(static_cast<MinimEditor*>(p.createEditor())); auto& c = e->content;
    c.gate.setValue(0.8, juce::sendNotificationSync); check(std::abs(p.value(pGate) - 0.8f) < 1e-3f, "a slider in the window moves its parameter");
    c.rate.setSelectedId(2, juce::sendNotificationSync); check((int) p.value(pRate) == 1, "a menu sets its parameter");
    p.loadPattern(0); c.refresh(); c.next.onClick(); check(p.patternIndex() == 1 && c.list.getSelectedRow() == 1, "the arrow loads the next pattern and the list shows it");
    c.list.selectRow(4); check(p.patternIndex() == 4, "a click in the list loads that pattern");
    check(c.list.group() == "Rolling" && c.list.patternRows() == 16, "the list opens on the group the pattern is in, and shows only that group");
    c.groups.selectRow(c.groups.getNumRows() - 3); check(c.list.group() == "Riffs" && c.list.patternRows() == 14 && p.patternIndex() == 4, "choosing a group lists its patterns and loads nothing");
    c.next.onClick(); check(juce::String(namedPatterns()[(size_t) p.patternIndex()].group) == "Riffs", "and the arrows then walk that group");
    p.loadPattern(findPattern("Helix")); c.refresh(); check(c.list.group() == "Rolling" && c.list.getSelectedRow() >= 0, "a pattern chosen by the host brings its group into view");
    // favourites
    c.groups.selectRow(0); check(c.list.group() == "Favourites" && c.list.patternRows() == 0, "Favourites starts empty");
    c.favourite.onClick(); check(p.isFavourite(findPattern("Helix")) && c.list.patternRows() == 1 && c.favourite.getToggleState(), "the star in the header keeps the pattern that is playing");
    p.toggleFavourite(findPattern("Acid Liquid")); p.toggleFavourite(findPattern("Roller")); c.list.setGroup("Favourites");
    check(c.list.patternRows() == 3 && c.list.patternAt(0) == findPattern("Roller"), "favourites are listed together, whatever group they came from");
    c.next.onClick(); c.next.onClick(); check(p.patternIndex() == findPattern("Roller") && c.list.group() == "Favourites", "the arrows walk the favourites and come round again");
    c.list.selectRow(2); c.list.keyPressed(juce::KeyPress('f', juce::ModifierKeys(), 'f')); check(!p.isFavourite(findPattern("Acid Liquid")) && c.list.patternRows() == 2 && c.list.group() == "Favourites", "F on a pattern takes it out again, and the list stays where it is");
    { MinimProcessor other; check(other.isFavourite(findPattern("Helix")) && other.isFavourite(findPattern("Roller")) && other.favouriteCount() == 2, "another copy of Minim finds the same favourites");
      other.toggleFavourite(findPattern("Dice")); p.toggleFavourite(findPattern("Up")); check(p.isFavourite(findPattern("Dice")) && p.favouriteCount() == 4, "and a favourite made in one copy is not lost by the other"); }
    { juce::MemoryBlock saved; p.getStateInformation(saved); MinimProcessor q; q.setStateInformation(saved.getData(), (int) saved.getSize());
      std::unique_ptr<MinimEditor> again(static_cast<MinimEditor*>(q.createEditor())); check(again->content.list.group() == "Favourites" && again->content.list.patternRows() == 4, "a saved session reopens on the list it was left showing"); }
    { const auto real = MinimProcessor::favouritesFile(); const auto blocker = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("minim-test-not-a-folder"); blocker.replaceWithText("x");
      MinimProcessor::favouritesFile() = blocker.getChildFile("favourites.txt"); // a file where the folder should be: nothing can be written there on any system
      p.toggleFavourite(findPattern("Tide")); check(p.isFavourite(findPattern("Tide")) && !p.favouritesSaved, "a favourite that cannot be saved is still kept for now, and the failure is known");
      MinimProcessor::favouritesFile() = real; blocker.deleteFile(); p.toggleFavourite(findPattern("Tide")); check(p.favouritesSaved, "and saving works again once it can"); }
    c.groups.selectRow(2);
    c.search.setText("acid", false); c.search.onTextChange(); check(c.list.patternRows() >= 6 && c.list.patternRows() < 20, "search narrows the list");
    c.search.setText("zzzz", false); c.search.onTextChange(); check(c.list.patternRows() == 0, "and can come up empty"); c.search.setText("", false); c.search.onTextChange();
    check(c.list.group() == "All" && c.list.patternRows() == 366, "cleared, it is back on the list it was showing: all 366");
    c.search.setText("acid", false); c.search.onTextChange(); c.groups.selectRow(3); check(c.search.isEmpty() && c.list.group() == "Rolling" && c.list.patternRows() == 16, "choosing a group ends the search");
    p.loadPattern(4); c.refresh();
    c.grid.cursor = 3; const int was = (int) p.value(stepParam(3, tNote)); c.grid.keyPressed(juce::KeyPress(juce::KeyPress::upKey)); check((int) p.value(stepParam(3, tNote)) == was + 1, "the arrow keys edit a step");
    c.grid.keyPressed(juce::KeyPress('a', juce::ModifierKeys(), 'a')); check(p.value(stepParam(3, tAccent)) > 0.5f, "and a sets its accent");
    c.refresh(); check(p.patternName() == "Custom" && c.list.getSelectedRow() < 0, "an edited pattern is shown as your own");
    p.loadPattern(findPattern("Acid Liquid")); c.refresh(); check(!c.mode.isEnabled() && !c.length.isEnabled() && c.gate.isEnabled(), "settings a fixed sequence does not use are greyed out");
    c.fresh.onClick(); check(p.phrase() == nullptr && c.mode.isEnabled(), "New pattern brings the grid back");
    c.on.setToggleState(false, juce::sendNotificationSync); check(p.value(pOn) < 0.5f, "the On switch works");
    bool named = true; for (auto* k : c.getChildren()) { const bool ok = k->getTitle().isNotEmpty() && (k->getWantsKeyboardFocus() || !k->isEnabled() || k->getComponentID() == "display"); if (!ok) std::printf("      unnamed or unreachable: %s\n", typeid(*k).name()); named = named && ok; }; check(named, "every control has a name and can be reached by keyboard");
    e->setSize(MinimProcessor::kMinWidth, 630); e.reset(); e.reset(static_cast<MinimEditor*>(p.createEditor())); check(e->getWidth() == MinimProcessor::kMinWidth, "the window opens at the size it was left");
    MinimProcessor::favouritesFile().deleteFile();
    std::printf("%d checks, %d failed\n", checks, failures); return failures != 0;
}
