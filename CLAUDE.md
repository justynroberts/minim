# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

Minim: a pattern arpeggiator plug-in (JUCE 8.0.9, CMake, C++17) by Fintonlabs. It is an instrument that makes no sound: keys go in, the pattern's notes go out as MIDI for other plug-ins. The player and the first 223 of its 366 patterns were lifted from Tenet's pattern page (`~/work/vst-2026/tenet`). The folder is `tenetarp`; the product is Minim.

Load the `vst-plugin` skill before changing anything, and `uncodixfy` plus `house-style` before touching the window. Read `ARCHITECTURE.md` and `DESIGN.md` first.

## Commands

```sh
# the player alone, no JUCE, a few seconds: do the work here first
clang++ -std=c++17 -O2 -Wall -Wextra -Icore tests/engine_tests.cpp -o /tmp/minim_et && /tmp/minim_et

# the plug-in (the first build compiles JUCE and takes minutes: run it in the background)
cmake -B build -DMINIM_JUCE_PATH=$HOME/work/vst-2026/chordblueprint/external/JUCE
cmake --build build -j8
ctest --test-dir build --output-on-failure

# one suite, showing only failures (each check prints "ok:" or "FAIL:", and the last line counts them)
build/minim_engine_tests | grep -v '^ok'
build/minim_plugin_tests_artefacts/Release/minim_plugin_tests | grep -v '^ok'

# pictures of the real window in thirty-four states, then read them
build/minim_plugin_tests_artefacts/Release/minim_plugin_tests --snapshots build/shots

# after any change to the player or the patterns: note-for-note against Tenet's own engine (four shares at once, about a minute on an idle Mac)
clang++ -std=c++17 -O2 -I$HOME/work/vst-2026/tenet/core tools/compare_tenet.cpp -o /tmp/minim_cmp && for i in 1 2 3 4; do /tmp/minim_cmp $i 4 & done; wait

# as a host loads it (auval tests the INSTALLED Audio Unit, so install first)
~/.claude/skills/vst-plugin/reference/validate-mac.sh ~/Library/Audio/Plug-Ins/VST3/Minim.vst3 aumu Mnim Fntl
```

`-DMINIM_INSTALL=ON` copies the plug-ins to `~/Library/Audio/Plug-Ins` on each build. Ableton keeps the old copy until it is quit and reopened.

This shell aliases `rm`, `cp` and `mv` to their interactive or verbose forms. Use `/bin/rm`, `/bin/cp`, `/bin/mv` in scripts or a command will wait for an answer for ever.

## How it fits together

- `core/Params.h` is the single table of parameters. `core/Arp.h` (`Player`) reads a plain `float params[kNumParams]`; `plugin/Processor.cpp` copies the host's values into it at the top of each block.
- `Player::run(from, to, out)` does not tick at a fixed rate. It jumps to the next step start or gate end and stamps each event with its sample, and the processor calls it between incoming MIDI events. Block size must never change the output: there is a test for that, to the sample.
- A named pattern only sets the parameters its `sets()` allows. Latch, style, key, range, On and the output settings are the player's and are never touched by choosing a pattern. A fixed sequence also leaves the grid alone, so the user's grid survives a visit to one.
- The host's programs are the factory patterns. A repeated program change must do nothing (hosts re-send it after loading a session), and one arriving off the message thread is queued.
- Thru: with On switched off, keys pass straight through, and a key that went through still ends after On is switched back.

## Rules that are easy to break

- Patterns: neutral names (no other product, band or song), no transcribed tunes, and no two that play the same notes. An engine test finds repeats by playing them. Host program numbers are places in `namedPatterns()`, so add at the end.
- Never rename a parameter ID or reorder a choice list or `phrases()`. Add to the end. New parameters get the next `ParameterID` version in `Processor::layout()`.
- `PLUGIN_CODE Mnim`, maker `Fntl` and `com.fintonlabs.minim` are for ever.
- Every note-on needs its note-off on the same channel. `MidiOut` keeps room for the offs; the random test in `engine_tests.cpp` hunts for hanging notes.
- `kOwnPhrase` (511) is the player's own sequence: the factory list must stay below it. The text written by `core/Own.h` is in people's projects and files, so it must always read back.
- `inSlot()` says what a slot holds: a new parameter that belongs to a pattern has to be in `sets()`, and nothing else may be. A slot with a plain grid has no steps to write, and once lost its whole contents on saving for that reason.
- Sound and window must share one function for anything drawn (`phraseStepAt`, `controlAt`, `phraseNotes`, `patternTop`, `foldUnder`).
- In the shared installer since Audio by Fintonlabs 1.6.0 (2026-12-29): a new Minim version needs its line in the installer's `products.json` and a new feed. Its section on audio.apps.fintonlabs.com (`~/work/portfolio/audio`) states pattern counts, features and a quick start, so a release may need an edit there; pushing that repo does not deploy it. Never publish a release unless asked in that message.
- 0.4.0 and 0.5.0 were released on 2026-12-30, before anyone had reported using the step editor, saving, Drag MIDI, slots or the lanes in a DAW. pluginval sets random values, so run it several times: one pass proves little.
- The step editor's `lane` is the one that is open: `laneAt` for any value lane is a place in that one strip, so a test has to open the lane first.
- If the plug-in tests end without their count line they crashed: check the exit code, not only for FAIL.
- The user tried 0.1.0 on 2026-12-29 and said it "works great" (which host was not said). Anything changed since then is unheard until they try it again: say so in reports.
