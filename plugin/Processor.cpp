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
    loadFavourites();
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
    if (!juce::isPositiveAndBelow(index, (int) namedPatterns().size())) return;
    loadFavourites(); // another copy of Minim may have changed the file since
    const juce::String name = namedPatterns()[(size_t) index].name;
    if (favourites.contains(name)) favourites.removeString(name); else favourites.add(name);
    const auto f = favouritesFile();
    favouritesSaved = f.create().wasOk() && f.replaceWithText(favourites.joinIntoString("\n"));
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
    const auto& all = namedPatterns();
    if (!juce::isPositiveAndBelow(index, (int) all.size())) return;
    float v[kNumParams]; applyNamedPattern(all[(size_t) index], v);
    for (int i = 0; i < kNumParams; ++i) if (all[(size_t) index].sets(i)) setValue(i, v[i]);
    program = index;
    updateHostDisplay(ChangeDetails().withProgramChanged(true));
}

int MinimProcessor::patternIndex() const {
    float v[kNumParams]; for (int i = 0; i < kNumParams; ++i) v[i] = raw[(size_t) i]->load();
    return matchPattern(v);
}

void MinimProcessor::stepPattern(int delta) {
    const int n = getNumPrograms(), now = patternIndex();
    loadPattern((((now < 0 ? program.load() : now) + delta) % n + n) % n);
}

void MinimProcessor::newPattern() {
    const int style = (int) value(pStyle);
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
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, data);
}

void MinimProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (!xml || !xml->hasTagName(apvts.state.getType())) return;        // damaged or someone else's: change nothing
    const auto state = juce::ValueTree::fromXml(*xml);
    program = juce::jlimit(0, getNumPrograms() - 1, (int) state.getProperty("program", 0));
    editorWidth = juce::jlimit(kMinWidth, kMaxWidth, (int) state.getProperty("editorWidth", 1220));
    seed = (uint32_t) (int) state.getProperty("seed", 0);
    apvts.replaceState(state);
}

juce::AudioProcessorEditor* MinimProcessor::createEditor() { return new MinimEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MinimProcessor(); }
