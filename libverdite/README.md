# libverdite

The game-agnostic C++ library that the decomp-based Verdite ports will share,
the successor to the C# Verdite Core. It grows here, inside Verdite1, and moves
to its own subtree once a second game uses it (see `docs/verdite-port.md`, "libverdite: the C++ core"). The C# Verdite Core
(`Voicedrew11/verdite-core`) stays with the recompiled builds.

**Nothing here knows a game.** No `kf/...` include, no decomp header, no game
address, env var prefix or settings key: the game hands those in. A change
here is its own commit.

| file | what |
|---|---|
| `include/verdite/agent.h`, `src/agent.cpp` | the state beacon (a JSON line a second on stdout) and the command channel (TCP on 127.0.0.1, one request per line, one JSON line back, run on the game thread) |
| `include/verdite/crash.h`, `src/crash.cpp`, `src/crash_helper.cpp` | crash reports: on a fatal signal, an unhandled Windows exception or `std::terminate`, a report with the stack named to functions and lines (captured raw in the handler, named by the same binary started again as a helper, with cpptrace), the game's sections, the last events and copies of its files; soft faults the game survives (`docs/CRASH_REPORTS.md`) |
| `include/verdite/disc_image.h`, `src/disc_image.cpp` | a CD image's data track as flat bytes, stored plain (`.bin`, `.iso`) or as a CHD (MAME's compressed format, through libchdr in `third_party/libchdr`); a CHD of a raw track reads back byte for byte as its `.bin`. Test images from `tools/make_disc_fixtures.py` in `tests/data/disc/` |
| `include/verdite/discord.h`, `src/discord.cpp` | Discord Rich Presence over the Discord app's local IPC (Unix socket or named pipe), no SDK: a thread of its own connects, retries and sends the latest activity, paced so a counting value does not flood Discord |
| `include/verdite/memory_card.h`, `src/memory_card.cpp` | PlayStation memory card images (the raw 128 KB `.mcd`/`.mcr` dump, the C# builds' `carda.sav`): the files on a card by name, read along their block chains, and a formatted card written from files |
| `include/verdite/mod_saved.h`, `src/mod_saved.cpp` | the mods a save was made with, as JSON beside the save, and how they differ from the mods running now (missing, added, another version), so a game can warn before it loads the save; decoding checks every shape of the text |
| `include/verdite/menu_model.h`, `src/menu_model.cpp` | moving about a menu of tabs of rows by pad, keys and pointer: the focus, a row's open list, binding slots, and the sound cue each input leaves (holyland's player menu model); a page's `data-action` presses read by `menu_press` and `menu_hover` |
| `include/verdite/mods.h`, `src/mods.cpp` | Lua 5.4 mods with live reload: discovery and `mod.json`, a sandboxed state per mod (no `io`, `os`, C modules or bytecode; `require` and `mod.fs` only in the mod's folder), an instruction budget per call and a memory cap that stop a mod even when it catches the error, `config` stored where the game keeps settings, and the game's API as tables of functions and fields, from which the editors' `---@meta` definitions file is written (`docs/MODDING.md`) |
| `include/verdite/option_menu.h`, `src/option_menu.cpp` | the option table as a menu: its pages as tabs, sections as headings and rows, written as RML for a document, the document's presses given back to a `MenuModel`; binding rows through the game's `BindingSlots` |
| `include/verdite/places.h`, `src/places.cpp` | place names over a floor's grid of cells, spread from named seed cells through walkable cells |
| `include/verdite/rml_text.h`, `src/rml_text.cpp` | text escaped for RML |
| `include/verdite/setup.h`, `src/setup.cpp` | the first-run setup: a welcome with presets, pages of groups (one choice per tier: Original, Balanced, Modern) and options over the option table, and a summary; nothing is set until Finish, and only as ordinary settings. A platform draws it by implementing `SetupScreen`; another language drives it as JSON and text commands |
| `include/verdite/touch.h`, `src/touch.cpp` | on-screen controls for a touch screen: a layout as a table of sticks, buttons, D-pads, look areas and taps, each finger kept on the control it landed on, read back as a gamepad is |
| `include/verdite/ui.h`, `ui_canvas.h`, `ui_frame.h`, `src/ui*.cpp` | the interface over the game, on RmlUi (`third_party/rmlui`, FreeType): documents from the game's carried files and its mods' folders (never read from outside them), fonts, carried alpha masks drawn as images (`.alpha`, holyland's format: logos, ornaments), input from pointer, finger and text keys, presses read back as Actions, and two canvases of free shapes and text; each frame recorded as triangles (`ui::Frame`) for the renderer backend. Built as `verdite_ui`, apart from `verdite`, so nothing else links RmlUi. Shared fonts in `res/fonts/` (the menu's Cabin, OFL; holyland's Mincho, IPA licence; Kenney input prompts, CC0) |
| `include/verdite/ui_keycaps.h`, `src/ui_keycaps.cpp`, `src/keycap_*` | the keyboard's keys and the mouse's buttons as pictures in the interface's documents (holyland's black keys, lit as plastic, real keyboards' widths), drawn by the Screen the first time a document shows one; labels in Barlow Semi Condensed (OFL, `third_party/barlow`), baked by `tools/make_keycap_letters.py` |

Tests are in `tests/` (doctest), built as `verdite_tests` when doctest is installed (the nix
shell has it) and run with `ctest --preset linux`. New logic here comes with tests.

Built as the `verdite` CMake target (`libverdite.a`); it needs the C++ standard library, the
platform's sockets (and, for Discord, its named pipes), cpptrace (crash reports), libchdr (CHD
images), Lua 5.4 (`third_party/lua`, compiled as C++ so its errors unwind C++ frames) and cJSON.
