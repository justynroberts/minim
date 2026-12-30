# Architecture

- `core/` is the whole arpeggiator, header-only C++17, no JUCE. `plugin/` wraps it. `tests/` covers both without a DAW.
- `core/Params.h` defines every parameter once. The JUCE layout, the player's `params[]` array and the named patterns all come from that table.
- `core/Arp.h` is `Player`: keys in, `MidiEvent`s out. It never allocates. `run(from, to)` jumps from one event to the next (a step start or a gate end) and gives each its sample offset, so the result does not depend on the host's block size.
- While the host plays, steps come from the song position (ppq) handed to `beginBlock`. Stopped, the position runs on, and the first key of a new chord starts the pattern at step 1.
- `core/Patterns.h` is the factory list: 123 grids written as text, plus one entry for each fixed sequence in `core/Phrases.h`. The host's program number is a place in this list, so each release adds after everything the last one had, grids and sequences alike. `core/Generate.h` writes new grids from a style and a seed.
- A pattern is recognised by what it sets (`matchPattern`), not by an index, so the list can be reordered. A fixed sequence is stored by its place in `phrases()`, so that list is add-to-the-end only.
- `plugin/Processor.cpp` splits each block at the incoming MIDI events, feeds the player, and swaps the host's MIDI buffer for what the player made. Anything that is not a note passes through. The audio output is always silent.
- The window reads the player through three atomics (`dispStep`, `dispOut`, `dispChord`) and draws notes with the same functions the player uses (`phraseNotes`, `patternTop`, `foldUnder`).
- Parameter IDs, `PLUGIN_CODE` (`Mnim`), the maker code (`Fntl`) and the bundle ID never change.
- `<plugin tests> --snapshots <folder>` writes pictures of the window in twenty-six states.
- The browser is two lists: `GroupList` (Favourites, My patterns, All, then each group) and `PatternList` (what that choice holds, or what the search finds in every group). The arrows walk whatever `PatternList` is showing. A pattern chosen elsewhere (the host's program, a session) brings its own group into view.
- Favourites are pattern names, one per line, in `Fintonlabs/Minim/favourites.txt` under the user's application data folder, so every project and every copy shares them. The file is read again before each change, so two open copies do not overwrite each other. The group the list was left on is a property of the saved state (`group`), not a parameter. Tests point `MinimProcessor::favouritesFile()` at a temporary file: never let one touch the real one.
- The player's own sequence is an ordinary `Phrase`, chosen by `sequence` = `kOwnPhrase` (511, the last place, which no factory sequence may take). Its steps are text in the saved state (`own`), not parameters. `core/Own.h` holds everything about it that needs no window: text both ways, edits to a step, a grid turned into a sequence, and `renderClip`.
- The message thread swaps `own` as a shared pointer under a lock. The audio thread copies it into room set aside in the `Player`, and only ever tries the lock. Never let it allocate or free there.
- `plugin/StepEditor.cpp` shows whenever the player's own sequence is chosen: there is no editing mode to leave. A gesture is one undo step. Loading a pattern is one too, so unsaved steps can be got back.
- Saved patterns are files in `Fintonlabs/Minim/Patterns`, next to the favourites, so pointing `favouritesFile()` elsewhere moves both. Their indexes follow the factory patterns' and change whenever the folder is read (`savedVersion`): never keep one. They are not host programs.
- A dragged clip is played by a real `Player` at 1920 Hz and 120 bpm, where one sample is one tick, so it cannot differ from what is heard.
