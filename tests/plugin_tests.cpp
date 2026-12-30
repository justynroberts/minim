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

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI init;
    // Never the user's own favourites: a file of our own, empty at the start.
    MinimProcessor::favouritesFile() = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("minim-test-favourites.txt");
    MinimProcessor::favouritesFile().deleteFile();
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
          p.loadPattern(findPattern("Psy Turn")); snapshot(dir, "bass", p, 1220, [](MinimEditor& e) { e.content.groups.selectRow(6); }); snapshot(dir, "all", p, 1220, [](MinimEditor& e) { e.content.groups.selectRow(1); });
          p.loadPattern(findPattern("Pop Beat Four Bars")); snapshot(dir, "drums", p, 1220); p.loadPattern(findPattern("Overtones Fourteen")); snapshot(dir, "overtones", p, 1220, [](MinimEditor& e) { e.content.groups.selectRow(12); }); p.loadPattern(findPattern("Bossa Guitar")); snapshot(dir, "guitar", p, 1220);
          MinimProcessor::favouritesFile().deleteFile(); }
        { MinimProcessor p; snapshot(dir, "search", p, 1220, [](MinimEditor& e) { e.content.search.setText("acid", false); e.content.search.onTextChange(); }); }
        { MinimProcessor p; snapshot(dir, "search-none", p, 1220, [](MinimEditor& e) { e.content.search.setText("zzzz", false); e.content.search.onTextChange(); }); }
        { MinimProcessor p; snapshot(dir, "focus", p, 1220, [](MinimEditor& e) { e.content.grid.cursor = 5; e.setVisible(true); e.addToDesktop(0); e.content.grid.grabKeyboardFocus(); }); }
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
      check(n == 346 && all, "all 346 patterns load through the real parameters, read back by name and play"); }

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
    c.groups.selectRow(1);
    c.search.setText("acid", false); c.search.onTextChange(); check(c.list.patternRows() >= 6 && c.list.patternRows() < 20, "search narrows the list");
    c.search.setText("zzzz", false); c.search.onTextChange(); check(c.list.patternRows() == 0, "and can come up empty"); c.search.setText("", false); c.search.onTextChange();
    check(c.list.group() == "All" && c.list.patternRows() == 346, "cleared, it is back on the list it was showing: all 346");
    c.search.setText("acid", false); c.search.onTextChange(); c.groups.selectRow(2); check(c.search.isEmpty() && c.list.group() == "Rolling" && c.list.patternRows() == 16, "choosing a group ends the search");
    p.loadPattern(4); c.refresh();
    c.grid.cursor = 3; const int was = (int) p.value(stepParam(3, tNote)); c.grid.keyPressed(juce::KeyPress(juce::KeyPress::upKey)); check((int) p.value(stepParam(3, tNote)) == was + 1, "the arrow keys edit a step");
    c.grid.keyPressed(juce::KeyPress('a', juce::ModifierKeys(), 'a')); check(p.value(stepParam(3, tAccent)) > 0.5f, "and a sets its accent");
    c.refresh(); check(p.patternName() == "Custom" && c.list.getSelectedRow() < 0, "an edited pattern is shown as your own");
    p.loadPattern(findPattern("Acid Liquid")); c.refresh(); check(!c.mode.isEnabled() && !c.length.isEnabled() && c.gate.isEnabled(), "settings a fixed sequence does not use are greyed out");
    c.fresh.onClick(); check(p.phrase() == nullptr && c.mode.isEnabled(), "New pattern brings the grid back");
    c.on.setToggleState(false, juce::sendNotificationSync); check(p.value(pOn) < 0.5f, "the On switch works");
    bool named = true; for (auto* k : c.getChildren()) { const bool ok = k->getTitle().isNotEmpty() && (k->getWantsKeyboardFocus() || !k->isEnabled() || k->getComponentID() == "display"); if (!ok) std::printf("      unnamed or unreachable: %s\n", typeid(*k).name()); named = named && ok; }; check(named, "every control has a name and can be reached by keyboard");
    e->setSize(MinimProcessor::kMinWidth, 492); e.reset(); e.reset(static_cast<MinimEditor*>(p.createEditor())); check(e->getWidth() == MinimProcessor::kMinWidth, "the window opens at the size it was left");
    MinimProcessor::favouritesFile().deleteFile();
    std::printf("%d checks, %d failed\n", checks, failures); return failures != 0;
}
