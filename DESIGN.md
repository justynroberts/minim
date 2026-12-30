# Design

- **Palette (Graphite Pro, from the `uncodixfy` tables):** ground `#18181b`, raised `#27272a`, hairline `#3f3f46`, text `#fafafa`, quiet text `#a1a1aa`. Two colours carry meaning and nothing else uses them: violet `#a855f7` is what Minim plays, teal `#14b8a6` is what you hold.
- **Typeface:** Familjen Grotesk (SIL OFL, in `assets/`), regular and bold. Nothing smaller than 12 px at the design size.
- **Layout:** one fixed 1220 x 716 panel, scaled as a whole from 75% to 200%. A header with the pattern's name and its arrows, on the left a search box over two lists (the groups, then the patterns of the chosen group, so no list is long), a star on a pattern to keep it under Favourites, and on the right the grid, twelve labelled settings and two buttons in five columns, and the keyboard. Hairlines, no cards, no shadows, 5 px corners.
- **The one recognisable idea:** you always see the MIDI. The grid names the note each rung will send for the chord held now, a fixed sequence is drawn at the pitches it will send, and one keyboard shows the keys held in teal and the notes sent in violet.
- **Motion:** none. The playing step and the keyboard change state and nothing else moves, so there is nothing for a reduced-motion setting to switch off.
- **"Made by FintonLabs"** is behind the `i` button at the end of the header.
- **Differs from** Tenet (peat brown, mono type, ledger rows), Headcase (black, Barlow, contour map), ChordBlueprint (cyanotype), Sawhenge (slate), Struay (white and pastel), Dark Creatures (indigo) and Lothlorien (forest).
- **The step editor** takes the grid's place and one row of the settings. Same colours: violet notes, ivory loudness, teal names while a chord is held. The line at the foot of the window says what the chosen step sends, because 64 columns are too narrow for words. Naming a pattern happens in the row of buttons, not in a dialog.
