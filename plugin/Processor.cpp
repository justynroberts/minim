// MIT License - Copyright (c) fintonlabs.com
#include "Processor.h"
#include "Editor.h"
using namespace minim;

// Parameter IDs are for ever: sessions and automation are saved by them. Add new ones to the end of core/Params.h
// with the next version number here, never rename one, and never reorder a choice list.
juce::AudioProcessorValueTreeState::ParameterLayout MinimProcessor::layout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout out;
    for (int i = 0; i < kNumParams; ++i) {
        const ParamDef& d = paramDef(i);
        const ParameterID pid(d.id, 1);
        switch (d.kind) {
            case Kind::Bool: out.add(std::make_unique<AudioParameterBool>(pid, d.name, d.def > 0.5f)); break;
            case Kind::Choice: { StringArray names; for (const auto& c : *d.choices) names.add(c); out.add(std::make_unique<AudioParameterChoice>(pid, d.name, names, (int) d.def)); break; }
            case Kind::Int: {
                const String unit = d.unit; const bool rise = i == pRise, signedOct = i == pShift;
                out.add(std::make_unique<AudioParameterInt>(pid, d.name, (int) d.min, (int) d.max, (int) d.def, AudioParameterIntAttributes().withStringFromValueFunction([unit, rise, signedOct](int v, int) {
                    if (rise && v == 0) return String("Off");
                    if (unit.isEmpty()) return String(v);
                    return (signedOct && v > 0 ? "+" : "") + String(v) + " " + unit; })));
                break;
            }
            case Kind::Float:
                out.add(std::make_unique<AudioParameterFloat>(pid, d.name, NormalisableRange<float>(d.min, d.max), d.def,
                    AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return String(roundToInt(v * 100)) + "%"; })
                                                   .withValueFromStringFunction([](const String& t) { return t.retainCharacters("0123456789.-").getFloatValue() / 100.0f; })));
                break;
        }
    }
    return out;
}

MinimProcessor::MinimProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo())),
      apvts(*this, nullptr, "Minim", layout()) {
    for (int i = 0; i < kNumParams; ++i) { raw.push_back(apvts.getRawParameterValue(paramDef(i).id)); ranged.push_back(apvts.getParameter(paramDef(i).id)); }
    made.ensureSize(8192);
    program = juce::jmax(0, patternIndex());
    loadFavourites(); loadSaved();
}

juce::File& MinimProcessor::favouritesFile() {
    static juce::File f = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
#if JUCE_MAC
        .getChildFile("Application Support")
#endif
        .getChildFile("Fintonlabs").getChildFile("Minim").getChildFile("favourites.txt");
    return f;
}

void MinimProcessor::loadFavourites() {
    const auto f = favouritesFile();
    if (!f.existsAsFile()) return; // nothing saved yet, or it could not be: keep what this copy has
    favourites.clear(); favourites.addLines(f.loadFileAsString()); favourites.trim(); favourites.removeEmptyStrings(); favourites.removeDuplicates(false);
}

void MinimProcessor::toggleFavourite(int index) {
    if (!juce::isPositiveAndBelow(index, patternCount())) return;
    loadFavourites(); // another copy of Minim may have changed the file since
    const juce::String name = patternInfo(index).name;
    if (favourites.contains(name)) favourites.removeString(name); else favourites.add(name);
    writeFavourites();
}

bool MinimProcessor::writeFavourites() {
    const auto f = favouritesFile();
    return favouritesSaved = f.create().wasOk() && f.replaceWithText(favourites.joinIntoString("\n"));
}

bool MinimProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    return l.getMainInputChannelSet().isDisabled() && (l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() || l.getMainOutputChannelSet() == juce::AudioChannelSet::mono());
}

void MinimProcessor::send(juce::MidiBuffer& to) {
    for (int i = 0; i < out.count; ++i) {
        const MidiEvent& e = out.e[i];
        to.addEvent(e.on ? juce::MidiMessage::noteOn(e.channel, e.note, (juce::uint8) e.velocity) : juce::MidiMessage::noteOff(e.channel, e.note), e.offset);
    }
    out.clear();
}

void MinimProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    buffer.clear(); // Minim makes no sound
    const int total = buffer.getNumSamples();
    for (int i = 0; i < kNumParams; ++i) player.params[i] = raw[(size_t) i]->load(std::memory_order_relaxed);
    { const juce::SpinLock::ScopedTryLockType l(audioLock); if (l.isLocked() && ownChanged) { player.setOwn(forAudio); ownChanged = false; } } // busy: next block will do

    double bpm = 120, ppq = 0; bool playing = false;
    if (auto* head = getPlayHead())
        if (auto p = head->getPosition()) {
            if (auto b = p->getBpm(); b && *b > 0) bpm = *b;
            if (auto q = p->getPpqPosition(); q && p->getIsPlaying()) { ppq = *q; playing = true; }
        }

    made.clear(); out.clear();
    if (stopAll.exchange(false)) player.allOff(0, out);
    player.beginBlock(bpm, playing, ppq, out);
    send(made);
    int done = 0;
    for (const auto e : midi) {
        const auto m = e.getMessage(); const int at = juce::jlimit(0, juce::jmax(0, total - 1), e.samplePosition);
        if (at > done) { player.run(done, at, out); done = at; send(made); }
        if (m.isNoteOn()) player.keyDown(m.getNoteNumber(), m.getFloatVelocity(), m.getChannel(), at, out);
        else if (m.isNoteOff()) player.keyUp(m.getNoteNumber(), m.getChannel(), at, out);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) { player.allOff(at, out); made.addEvent(m, at); }
        else made.addEvent(m, at); // bend, wheel, pedal, pressure and the rest go on to the sound unchanged
        send(made);
    }
    player.run(done, total, out); send(made);
    midi.swapWith(made);
}

// Bypassed: end what is sounding once, then let the keys through untouched.
void MinimProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    buffer.clear();
    if (player.soundingCount() == 0 && player.heldKeys() == 0) return;
    made.clear(); out.clear(); player.allOff(0, out); send(made);
    made.addEvents(midi, 0, buffer.getNumSamples(), 0); midi.swapWith(made);
}

void MinimProcessor::setValue(int id, float plain) {
    auto* p = ranged[(size_t) id]; const float n = p->convertTo0to1(plain);
    if (std::abs(p->getValue() - n) < 1e-7f) return;
    p->beginChangeGesture(); p->setValueNotifyingHost(n); p->endChangeGesture();
}

// Hosts repeat the current program after restoring a session: that must not undo the user's edits. They also call off the message thread.
void MinimProcessor::setCurrentProgram(int i) {
    if (i == program || !juce::isPositiveAndBelow(i, getNumPrograms())) return;
    if (!juce::MessageManager::existsAndIsCurrentThread()) { pending = i; triggerAsyncUpdate(); return; }
    loadPattern(i);
}

void MinimProcessor::loadPattern(int index) {
    if (!juce::isPositiveAndBelow(index, patternCount())) return;
    remember(true); origin = patternInfo(index).name;
    if (isMine(index)) {
        const Saved p = saved[(size_t) index - namedPatterns().size()];
        if (p.sequence) replaceOwn(std::make_shared<Phrase>(p.phrase));
        for (int i = 0; i < kNumParams; ++i) if (storesParam(i, p.sequence)) setValue(i, p.v[(size_t) i]);
        choose(p.name); updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
        return; // the host's programs are the factory patterns only
    }
    const auto& np = namedPatterns()[(size_t) index];
    float v[kNumParams]; applyNamedPattern(np, v);
    for (int i = 0; i < kNumParams; ++i) if (np.sets(i)) setValue(i, v[i]);
    choose({}); program = index;
    updateHostDisplay(ChangeDetails().withProgramChanged(true));
}

int MinimProcessor::patternIndex() const {
    const auto v = values(); const int factory = (int) namedPatterns().size(), mine = findMine(chosen());
    if (mine >= 0 && matches(saved[(size_t) (mine - factory)], v.data())) return mine; // the one that was picked, even if another is the same
    const int i = matchPattern(v.data()); if (i >= 0) return i;
    for (size_t k = 0; k < saved.size(); ++k) if (matches(saved[k], v.data())) return factory + (int) k;
    return -1;
}

void MinimProcessor::stepPattern(int delta) {
    const int n = getNumPrograms(), now = patternIndex();
    loadPattern((((now < 0 ? program.load() : now) + delta) % n + n) % n);
}

void MinimProcessor::newPattern() {
    const int style = (int) value(pStyle);
    remember(true); choose({}); origin = {};
    Step steps[kSteps];
    generatePattern(style, ++seed, steps);
    for (int t = 0; t < kSteps; ++t) {
        setValue(stepParam(t, tNote), (float) steps[t].rung);
        setValue(stepParam(t, tAccent), steps[t].accent ? 1.0f : 0.0f);
        setValue(stepParam(t, tTie), steps[t].tie ? 1.0f : 0.0f);
    }
    setValue(pPhrase, 0); // back from a fixed sequence to the grid
    setValue(pMode, (float) (styleIsChord(style) ? amChord : amPattern));
    setValue(pLen, (float) kSteps);
}

void MinimProcessor::getStateInformation(juce::MemoryBlock& data) {
    auto state = apvts.copyState();
    state.setProperty("version", 1, nullptr); state.setProperty("program", program.load(), nullptr);
    state.setProperty("editorWidth", editorWidth.load(), nullptr); state.setProperty("seed", (int) seed, nullptr);
    { const juce::ScopedLock l(ownLock); state.setProperty("own", juce::String(writePhrase(*own)), nullptr); state.setProperty("chosen", chosenName, nullptr); }
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, data);
}

void MinimProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName(apvts.state.getType())) return;        // damaged or someone else's: change nothing
    const auto state = juce::ValueTree::fromXml(*xml);
    program = juce::jlimit(0, getNumPrograms() - 1, (int) state.getProperty("program", 0));
    editorWidth = juce::jlimit(kMinWidth, kMaxWidth, (int) state.getProperty("editorWidth", 1220));
    seed = (uint32_t) (int) state.getProperty("seed", 0);
    auto ph = std::make_shared<Phrase>(blankPhrase()); // a session from before 0.4, or a damaged one, has no sequence of its own
    readPhrase(state.getProperty("own", "").toString().toStdString(), *ph);
    replaceOwn(ph); choose(state.getProperty("chosen", "").toString());
    apvts.replaceState(state);
    // JUCE skips a switch that already reads the same, which can leave the host seeing 0.6 for on. Give it the exact value.
    for (auto* p : ranged) if (const float exact = p->convertTo0to1(p->convertFrom0to1(p->getValue())); std::abs(p->getValue() - exact) > 1e-6f) p->setValueNotifyingHost(exact);
}

// ---- the player's own sequence ----
std::shared_ptr<const Phrase> MinimProcessor::phrase() const {
    const auto& all = phrases(); const int i = (int) value(pPhrase);
    if (i == kOwnPhrase) { const juce::ScopedLock l(ownLock); return own->steps.empty() ? nullptr : own; }
    if (i < 1 || i > (int) all.size() || all[(size_t) (i - 1)].steps.empty()) return nullptr;
    return { std::shared_ptr<const Phrase>(), &all[(size_t) (i - 1)] }; // the factory list outlives everything: nothing to count
}

void MinimProcessor::replaceOwn(std::shared_ptr<const Phrase> ph) {
    { const juce::ScopedLock l(ownLock); own = ph; }
    const juce::SpinLock::ScopedLockType l(audioLock); forAudio = *ph; ownChanged = true;
}

void MinimProcessor::remember(bool everything, bool range) {
    if (history.size() >= 200) history.erase(history.begin());
    const juce::ScopedLock l(ownLock); history.push_back({ everything, range, values(), own, chosenName, origin });
}

void MinimProcessor::undo() {
    if (history.empty()) return;
    const Before b = history.back(); history.pop_back();
    replaceOwn(b.own); choose(b.chosen); origin = b.origin;
    for (int i = 0; i < kNumParams; ++i) if (i == pPhrase || (b.everything && storesParam(i, false)) || (b.range && i == pReach)) setValue(i, b.v[(size_t) i]);
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
}

void MinimProcessor::editSteps() {
    if (ownActive()) return;
    const auto v = values(); const auto now = phrase(); const int index = patternIndex();
    int keys = (int) (player.dispChord.load(std::memory_order_relaxed) & 15u); if (keys == 0) keys = 3; // the chord the window draws when none is held
    remember(true, true);
    if (index >= 0) origin = patternInfo(index).name;
    replaceOwn(std::make_shared<Phrase>(now ? *now : phraseFromGrid(v.data(), keys)));
    // Octaves lifts the Range for a walk but means nothing to a sequence, so Range has to allow them itself.
    const int oct = (int) v[pOct], span = reachSemitones((int) v[pReach]);
    if (!now && (int) v[pMode] < amChord && oct > 1 && span > 0 && span < 12 * oct) setValue(pReach, oct == 2 ? 3.0f : oct == 3 ? 4.0f : 0.0f);
    choose({}); setValue(pPhrase, (float) kOwnPhrase);
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
}

void MinimProcessor::setOwn(const Phrase& ph, bool newGesture) {
    if (newGesture) remember(false);
    replaceOwn(std::make_shared<Phrase>(ph));
    if (newGesture) updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true)); // so the project knows it has something to save
}

// ---- saved patterns ----
const juce::String MinimProcessor::kMine { "My patterns" };
bool MinimProcessor::useTrash = true;

MinimProcessor::Info MinimProcessor::patternInfo(int index) const {
    const auto& all = namedPatterns();
    if (index < 0 || index >= patternCount()) return { {}, {}, 0 };
    if (!isMine(index)) { const auto& p = all[(size_t) index]; return { p.name, p.group, p.phrase > 0 ? p.length : 0 }; }
    const auto& p = saved[(size_t) index - all.size()]; return { p.name, kMine, p.sequence ? (int) p.phrase.steps.size() : 0 };
}

int MinimProcessor::findMine(const juce::String& name) const {
    if (name.isNotEmpty()) for (size_t i = 0; i < saved.size(); ++i) if (saved[i].name.equalsIgnoreCase(name)) return (int) (namedPatterns().size() + i);
    return -1;
}

bool MinimProcessor::matches(const Saved& p, const float* v) const {
    if ((int) v[pPhrase] != (p.sequence ? kOwnPhrase : 0)) return false;
    for (int i = 0; i < kNumParams; ++i) if (storesParam(i, p.sequence) && std::abs(p.v[(size_t) i] - v[i]) > 0.002f) return false;
    if (!p.sequence) return true;
    const juce::ScopedLock l(ownLock); return samePhrase(*own, p.phrase);
}

// The first line says what it is, then name=, steps= for a sequence, and the settings by parameter ID.
bool MinimProcessor::readSaved(const juce::File& f, Saved& out) {
    if (f.getSize() > 65536) return false;
    juce::StringArray lines; lines.addLines(f.loadFileAsString());
    if (lines.isEmpty() || lines[0].trim() != "Minim pattern 1") return false;
    out = {}; out.file = f;
    for (int i = 0; i < kNumParams; ++i) out.v[(size_t) i] = paramDef(i).def;
    for (int i = 1; i < lines.size(); ++i) {
        const auto key = lines[i].upToFirstOccurrenceOf("=", false, false).trim(), text = lines[i].fromFirstOccurrenceOf("=", false, false).trim();
        if (key == "name") out.name = cleanName(text);
        else if (key == "steps") { if (!readPhrase(text.toStdString(), out.phrase)) return false; out.sequence = true; }
        else if (const int id = findParam(key.toStdString()); id >= 0) { const auto& d = paramDef(id); const float x = text.getFloatValue(); if (!std::isfinite(x)) return false; out.v[(size_t) id] = d.kind == Kind::Float ? juce::jlimit(d.min, d.max, x) : std::round(juce::jlimit(d.min, d.max, x)); }
    }
    out.v[pPhrase] = out.sequence ? (float) kOwnPhrase : 0.0f;
    return out.name.isNotEmpty();
}

void MinimProcessor::loadSaved() {
    std::vector<Saved> found; int bad = 0;
    auto files = patternsFolder().findChildFiles(juce::File::findFiles, false, "*.minim"); files.sort();
    for (const auto& f : files) {
        Saved p; if (!readSaved(f, p)) { ++bad; continue; }
        while (findPattern(p.name.toStdString()) >= 0 || std::any_of(found.begin(), found.end(), [&](const Saved& o) { return o.name.equalsIgnoreCase(p.name); })) p.name << " copy"; // a file copied by hand
        found.push_back(std::move(p));
    }
    std::sort(found.begin(), found.end(), [](const Saved& a, const Saved& b) { return a.name.compareNatural(b.name) < 0; });
    saved = std::move(found); unreadable = bad; ++savedVersion;
}

juce::String MinimProcessor::cleanName(const juce::String& name) {
    return juce::File::createLegalFileName(name.removeCharacters("\r\n\t=")).trimCharactersAtStart(". ").trim().substring(0, 40).trimCharactersAtEnd(". ");
}

juce::String MinimProcessor::suggestedName() const {
    if (const auto c = chosen(); c.isNotEmpty()) return c;
    const juce::String base = origin.isEmpty() ? juce::String("My pattern") : origin;
    if (nameProblem(base).isEmpty() && findMine(base) < 0) return base;
    for (int n = 2;; ++n) { const auto name = cleanName(base.substring(0, 36)) + " " + juce::String(n); if (nameProblem(name).isEmpty() && findMine(name) < 0) return name; }
}

juce::String MinimProcessor::nameProblem(const juce::String& name) const {
    const auto n = cleanName(name);
    if (n.isEmpty()) return "Type a name for it";
    for (const auto& p : namedPatterns()) if (n.equalsIgnoreCase(p.name)) return "A built-in pattern has that name";
    return {};
}

juce::String MinimProcessor::savePattern(const juce::String& wanted) {
    if (const auto problem = nameProblem(wanted); problem.isNotEmpty()) return problem;
    loadSaved(); // another copy of Minim may have saved one since
    const auto name = cleanName(wanted); const auto v = values(); const auto playing = phrase(); const bool sequence = playing != nullptr; const int old = findMine(name);
    juce::StringArray lines { "Minim pattern 1", "name=" + name };
    if (sequence) lines.add("steps=" + juce::String(writePhrase(*playing)));
    for (int i = 0; i < kNumParams; ++i) if (i != pPhrase && storesParam(i, sequence)) lines.add(juce::String(paramDef(i).id) + "=" + juce::String(v[(size_t) i]));
    const auto f = old >= 0 ? saved[(size_t) old - namedPatterns().size()].file : patternsFolder().getNonexistentChildFile(name, ".minim", false);
    if (!f.getParentDirectory().createDirectory().wasOk() || !f.replaceWithText(lines.joinIntoString("\n") + "\n")) return "It could not be saved to " + patternsFolder().getFullPathName();
    if (sequence && !ownActive()) { remember(true); replaceOwn(std::make_shared<Phrase>(*playing)); setValue(pPhrase, (float) kOwnPhrase); } // a factory sequence saved under a new name is now the player's
    loadSaved(); choose(name); origin = name;
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    return {};
}

bool MinimProcessor::deletePattern(int index) {
    if (!isMine(index)) return false;
    const Saved p = saved[(size_t) index - namedPatterns().size()];
    if (p.file.existsAsFile() && !(useTrash ? p.file.moveToTrash() : p.file.deleteFile())) return false;
    loadFavourites(); if (favourites.contains(p.name)) { favourites.removeString(p.name); writeFavourites(); }
    if (chosen().equalsIgnoreCase(p.name)) choose({}); // it plays on, and can be saved again
    loadSaved(); return true;
}

juce::File MinimProcessor::writeClip(juce::String& problem) {
    const auto v = values(); const auto ph = phrase();
    const uint64_t chord = player.dispChord.load(std::memory_order_relaxed); int keys[8] = { 57, 60, 64 }, count = (int) (chord & 15u);
    if (count == 0) count = 3; else for (int i = 0; i < count; ++i) keys[i] = (int) ((chord >> (4 + 7 * i)) & 127u);
    const Clip clip = renderClip(v.data(), ph && ownActive() ? *ph : blankPhrase(), keys, count, 0.79f); // 100 of 127, what a host gives a drawn note
    if (clip.events.empty()) { problem = "There are no notes to drag yet"; return {}; }
    juce::MidiMessageSequence track; track.addEvent(juce::MidiMessage::textMetaEvent(3, patternName()));
    for (const auto& e : clip.events) track.addEvent(e.on ? juce::MidiMessage::noteOn(e.channel, e.note, (juce::uint8) e.velocity) : juce::MidiMessage::noteOff(e.channel, e.note), e.offset);
    track.addEvent(juce::MidiMessage::endOfTrack(), clip.ticks); // the clip is as long as the pattern, even if it ends in silence
    juce::MidiFile midi; midi.setTicksPerQuarterNote(kTicksPerBeat); midi.addTrack(track);
    const auto f = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("Minim clips").getChildFile(cleanName(patternName()) + ".mid");
    bool ok = f.getParentDirectory().createDirectory().wasOk() && (!f.existsAsFile() || f.deleteFile());
    if (ok) { juce::FileOutputStream file(f); ok = file.openedOk() && midi.writeTo(file, 0); file.flush(); ok = ok && file.getStatus().wasOk(); }
    if (!ok) { problem = "The MIDI file could not be written to " + f.getFullPathName(); return {}; }
    return f;
}

juce::AudioProcessorEditor* MinimProcessor::createEditor() { return new MinimEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MinimProcessor(); }
