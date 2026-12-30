# Minim

A pattern arpeggiator that plays other instruments. Hold a chord and Minim sends the pattern out as MIDI, locked to the host's tempo and song position, for any synth to play. It makes no sound of its own. VST3, AU and standalone on macOS. By Fintonlabs.

![Minim](docs/minim.png)

The player and the first 223 patterns come from [Tenet](https://github.com/justynroberts/tenet)'s pattern page, note for note.

| | |
|---|---|
| Patterns | 346 factory patterns in 13 groups: 123 sixteen-step grids you can edit and 223 fixed sequences of up to 64 steps with octaves, stacked keys, slides, scale steps and a velocity per step |
| Grid | 16 steps and 8 rungs. Rung 1 is the lowest held key, rung 2 the next, and past the top of the chord the rungs carry on an octave up, so one grid follows any chord. Accent and tie per step |
| Modes | Pattern, Up, Down, Up-down, Played, Random, Chord |
| New pattern | Writes a fresh grid in one of twelve styles: Rolling, Anthem, Pluck, Offbeat, Gated, Random, Triplet, Psy bass, Stabs, Call, Climb, Euclid |
| Timing | Every note on its own sample. Rate from 1/4 to 1/32 with triplets, gate, swing, and Rise, which lifts the figure a chord tone each bar |
| Key and Range | Fixed sequences follow the chord you hold, or a key you name. Range keeps high rungs within reach of the hand |
| Output | Notes on the channel you play on or one you choose, shifted by up to three octaves. Pitch bend, wheel, pedal and pressure pass through untouched |
| Window | The pattern browser (groups on the left, that group's patterns beside them, search across all of them, and a star on any pattern to keep it under Favourites), the grid showing the note each rung will send for the chord you hold, and one keyboard showing the keys held and the notes sent |

## Install

Get the latest from [Releases](https://github.com/justynroberts/minim/releases/latest).

- **macOS 11 or newer, Apple silicon and Intel:** open the disk image and follow `Install.txt` inside it. Signed and notarised. VST3, Audio Unit and a standalone app.
- **Windows 10 or newer, 64-bit:** unzip and copy `Minim.vst3` to `C:\Program Files\Common Files\VST3`. The Windows build is not code-signed.

## Quick start

1. Put Minim on a MIDI track and connect it to a synth (see below).
2. Hold a chord. The pattern plays in time with the project.
3. Pick a group on the left, then a pattern beside it. The arrows in the header step through the list you are looking at.
4. Click the star beside a pattern you like, or press F on it. It is then under Favourites in every project.
5. Type in the search box to look through every group at once.
6. Click in the grid to write your own pattern, or press New pattern for a fresh one in the chosen style.
7. Latch keeps the chord going after you let go. All notes off stops everything.

## Drums and guitar

- **Drums** are four-key grooves. From the lowest key up: kick, snare (and toms), closed hat or ride, open hat or crash. Hold C1, D1, F#1 and A#1 (MIDI notes 36, 38, 42 and 46) to play a General MIDI kit, or hold any chord to play the rhythm across it.
- **Guitar** holds strums and picking patterns. Three or four keys work best; the picking patterns take their bass notes an octave below the chord.

## Connecting it

Minim is an instrument with a MIDI output, because that is the form every host can route.

- **Ableton Live:** put Minim on a MIDI track. On the track with your synth, set **MIDI From** to Minim's track and the box below it to **Minim**, then set Monitor to **In**. Play the Minim track.
- **Bitwig, Reaper, Cubase, FL Studio:** route the plug-in's MIDI output to the instrument track in the same way.
- **Logic** does not pass on MIDI from an Audio Unit instrument, so the AU is of little use there yet.
- **Standalone:** choose a MIDI output in its audio settings.

Switched off (the On box), keys pass straight through.

## Build and test

```sh
cmake -B build -DMINIM_JUCE_PATH=$HOME/work/vst-2026/chordblueprint/external/JUCE   # or leave the path out and JUCE 8.0.9 is fetched
cmake --build build -j8
ctest --test-dir build --output-on-failure
```

Add `-DMINIM_INSTALL=ON` to copy the plug-ins to `~/Library/Audio/Plug-Ins` after each build.

The player has no JUCE in it, so its tests build alone in a few seconds:

```sh
clang++ -std=c++17 -O2 -Icore tests/engine_tests.cpp -o /tmp/minim_et && /tmp/minim_et
```

`tools/compare_tenet.cpp` plays every pattern in Tenet's own engine and in Minim and compares them note for note. It needs a Tenet checkout and takes about three minutes.

## Known limits in 0.3

- It passes its own tests, pluginval (macOS on Apple silicon and Intel, and Windows) and `auval`, but has had little playing in a real DAW so far.
- Rise assumes 4/4.
- No user pattern files: your grid is saved with the project.

## Licences

Minim is MIT. [JUCE](https://juce.com) has its own licence: check which applies before distributing binaries. Familjen Grotesk is under the SIL Open Font Licence (`assets/OFL-FamiljenGrotesk.txt`).
