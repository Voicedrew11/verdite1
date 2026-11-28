# Modding

Mods are Lua 5.4 scripts that the game loads, and reloads, while it runs. The
workflow follows [Verdite2](https://github.com/Voicedrew11/verdite2): edit a
file, save it, and the running game picks it up.

This page documents API 2.0. What it promises is under [Stability](#stability), and how it was
reached under [API 1.0](#api-10). The host (discovery, reload, the
sandbox, budgets, `config`, `save`, `mod.*`, events) is libverdite's
`verdite/mods.h`; KF1's tables are rows in `port/ext/mods.cpp`.

## Where mods live

`mods/<folder>/` in the user folder (F1 → Mods → **Open mods folder**):
`%APPDATA%\Verdite\Verdite1` on Windows,
`~/.local/share/Verdite/Verdite1` on Linux.

On Android the user folder is the app's private storage, which no file manager reaches, so a mod
comes in as a `.zip`: Settings → Mods → **Install mod...** (any platform with a file dialog). The
archive holds one mod, `mod.json` or `main.lua` at its top or in a single folder there; it is
installed as `mods/<id>`, or the folder's or the archive's name without an `id`, and starts off.
An earlier copy of that folder moves to `mods_removed`. Every path is checked before anything is
written (`verdite/mod_archive.h`): none may leave the folder or be a name Windows refuses.
Android and Windows unzip with libarchive, Linux and the Mac with `bsdtar`, and iOS, whose
folder Files reaches, not at all. `KF_TEST_INSTALL_MOD=<archive>` installs one at start, as if
picked, for a test with no dialog.

```
mods/mymod/mod.json
mods/mymod/main.lua
```

`mod.json`:

```json
{
  "id": "mymod",
  "name": "My Mod",
  "version": "1.0",
  "author": "you",
  "api_version": "2.0",
  "description": "Shown on the Mods page.",
  "entry": "main.lua"
}
```

Only `main.lua` is required, or an `assets/` folder
([Replacing disc files](#replacing-disc-files)); `id` defaults to the folder name and `entry` to
`main.lua`. `api_version` is the API the mod was written for: a mod asking for another major version,
or a newer minor one, fails when it loads and says why; one that does not say always tries to run. `"default_enabled": true` starts a mod enabled the first time the
game sees it; after that its switch is
stored like any other. `"enhancement": true` marks a mod that changes the game
from the original: Classic mode holds it, loaded but with no callback or event
until Classic mode is off, and the Mods page (F1 → Mods) says "Off in Classic mode.". A held
mod's `kf.play` and `kf.game` values do not apply. `require("other")` loads `other.lua` from the same folder
(`require("lib.util")` loads `lib/util.lua` or `lib/util/init.lua`). Two
folders with the same `id`: the second is listed with an error and never runs.

## Editor support

At start the game writes `mods/kf.d.lua`, a Lua Language Server `---@meta`
file listing every callback, table, function and field with its type, made
from the same tables as the bindings. The example mods carry a `.luarc.json`
pointing at it (`"workspace.library": ["../kf.d.lua"]`); VS Code's Lua
extension, Neovim and others then complete names and flag mistakes.

## Live reload

* The game scans the mods folder twice a second. A new folder appears in the
  Mods page (F1 → Mods) immediately; mods start **disabled**, like Verdite2.
* Saving any `.lua` file or `mod.json`, or changing a file under `assets/`, in an enabled mod reloads it: `on_unload`
  runs, the Lua state is discarded, and the mod starts fresh.
* An error stops only that mod, as does going over its budget (below). The message and stack trace go to `kf.log` in the
  user folder (and the terminal) and appear under the mod on the Mods page. Fix the file and
  save; it reloads on its own.
* The enabled flag and `config` are stored in `settings.json` next to the mods folder;
  `save` is stored with each save slot (below).

## A mod's menu

A mod can have its settings in the game's own menus, drawn in the menu font and stepped with a pad, by listing
them in `mod.json`:

```json
"menu": [
  {"key": "noclip", "label": "NOCLIP", "japanese": "かべぬけ", "type": "toggle", "default": false},
  {"key": "speed", "label": "SPEED", "type": "number", "min": 0.25, "max": 8, "step": 0.25, "default": 1},
  {"key": "mode", "label": "MODE", "type": "choice", "default": "a",
   "choices": [{"value": "a", "label": "EASY"}, {"value": "b", "label": "HARD"}]}
]
```

They show in three places: the title's **MODS** page (Confirm on the mod opens a page with its switch and these
rows; a mod with no menu is switched by Confirm), a page of the pause menu's settings while the mod runs, and F1's
settings. The agent channel names them `mods.<id>.<key>`.

Each value lives in the mod's [`config`](#config) under `key`: before the script runs, a key with no value gets the
row's `default`, so `config.speed` is never nil. The menus change the table while the mod runs, and there is no event
for it, so read `config.speed` where you use it rather than copying it at load. A pause-menu change the player
discards is set back the same way.

`default` may be left out: off, `min`, or the first choice. A label is capitals and digits, as the menu font spells them
(lower case is raised), at most 16 bytes, which reach the value's box; `japanese` is optional, at most 16 kana, and the Japanese menus use it. A menu has at most 32
rows, a number at most 256 steps, a choice 2 to 16 values of one type. A mod.json breaking any of this fails the mod when it
loads, and the error names the row. What a menu cannot do (buttons, readouts, editors) goes on a page of the mod's
own ([`ui`](#ui)).

## Saves and the mods they were made with

Every save keeps the list of mods running when it was made (id, name and version) beside it: `slot1.modlist.json` to
`slot3.modlist.json`, `quick.modlist.json`, `aside.modlist.json`. CONTINUE shows how many a slot has. Loading a save
whose mods differ from those running now asks first, naming each mod as **OFF NOW** (in the save, not running),
**NEW** (running, not in the save) or **CHANGED** (another version):

- CONTINUE goes to a page with LOAD ANYWAY and BACK, the cursor on BACK.
- The pause menu's LOAD says so under the slots, and Confirm loads while Back does not.
- F4's first press says so, and a second within five seconds loads.

A save from before the list says nothing, and nothing is asked. A mod held by Classic mode counts as running. Getting
back into a set-aside game after coop is not asked about: it is the player's own game returning.

## Coop

Mods do not run in coop. With a mod on, the title's COOP asks first, saying so (ENTER or BACK), and F1's Online page says it too. While the coop world is in play every mod is paused:
no callbacks, no events, and `kf.play`, `kf.game` and `kf.rules` values are not
applied, so the game plays as if no mod were set. The Mods page says so and disables its
switches and Reload all. Leaving
the room resumes the mods where they were; their enabled flags are untouched. A
mod's `save` table belongs to the single-player game and comes back with it.

## Callbacks

Define any of these as globals:

| function | when |
|---|---|
| `on_load()` | after the script runs, on every (re)load |
| `on_update()` | once per game update, when the game hands over its picture (gameplay, menus, cutscenes); not per displayed frame, which smoothing makes more frequent. Read and change game state here. `on_frame()`, its 0.1 name, still works |
| `on_draw()` | every presented frame, for drawing over the game with `ui.draw_*`, or writing a page's parts |
| `on_between_updates()` | between two world updates, where no menu or script holds the game; the only place a [`kf.call`](#kfcall) that changes state may run. It does not run in menus, cutscenes, at the title or while the game is paused |
| `on_unload()` | before a reload or when the mod is disabled |

The game is paused while the F1 menu is open (Settings → Interface), so
`on_update` does not run then; `on_draw` still does.

### Events

The game raises these. A global function of the same name gets one table of
the event's fields. Handlers run inline, at the point in the game where the
thing happens, on the game's thread, so they see the state the game is about to
use. A writable integer may be changed within its range, and a writable
boolean to `true` or `false`; any other value is an error that stops the mod,
as a `kf.player` write is. An event with a writable `cancel` is cancelled when
a handler leaves it `true`; a later mod sees it cancelled and may set it back.
The events are listed in `kf.d.lua` too.

| event | fields | when |
|---|---|---|
| `on_damage` | `target` string, `"player"` or `"actor"`; `actor` integer, the actor's slot (-1 for the player); `kind` integer, the actor's definition id (-1 for the player); `amount` integer, writable 0 to 65535, the HP lost (0 for none); `by_player` boolean, the player made the blow (false for the player's own damage); `cause` string, `"blow"`, `"poison"` or `"equipment"` | the player or an actor loses HP. A `"blow"` is any hit that takes HP, including the pitfall's spikes (a poison hole only poisons, and its poison's ticks are `"poison"`); `"poison"` is the poisoned player's tick, 1 HP every 20 updates; `"equipment"` is worn armour's drain, 1 HP each time its interval comes round (of the armour, only the Blood Mask drains: every 30 updates). A fall deep enough to kill loses no HP: it raises only `on_death`. `amount` is the loss before `kf.play.invincible` ignores it. |
| `on_kill` | `actor`, `kind`, `experience` integer, writable 0 to 32767 (the EXP the player gets; 0 unless the player made the kill, and writes are then ignored), `by_player` boolean | a blow kills an actor |
| `on_drop` | `actor`, `kind`; `gold` integer, writable 0 to 65535 (0 for none); `item` integer, writable -1, 0 to 79, or a mod's item, the item that falls (-1 for none; any other id leaves the game's own) | a dying actor reaches the point of its death animation where it drops (one with no death animation drops nothing), once per death, after the game's own rolls: `gold` and `item` are what the game would drop, and what the handlers leave is what falls. A placed monster's `item` is its placement's item (-1 when it has none), which always falls; a respawning monster's is its kind's item when the drop roll passed, -1 when it failed. An item set where the game dropped none falls as a kind's drop does. Item 39, the gold coin, falls as nothing: give gold with `gold`. The floor 5 boss and the transforming floor 4 monster drop nothing, so raise no event. |
| `on_level_up` | `level` integer, the new level | the player reaches a level |
| `on_use_item` | `item` integer, the item id; `used` boolean, writable, false | the player chose a mod's item in the Use list. `used` true closes the menus, as a used item does; false stays in the list. Taking it from the pack is the handler's. |
| `on_item_pickup` | `item` integer, the item id; `cancel` boolean, writable | the player chooses to take an item from the ground or a container and has room for it, before it goes into the pack (`kf.items.count` does not count it yet). Cancelled, it is as if the player had chosen Cancel: the item stays where it lies and can be taken again. |
| `on_map_load` | `floor` integer (1 to 5, or a mod's), `map_variant` integer | a floor's map loads, including a reload of the same floor |
| `on_floor_change` | `from` integer, `to` integer | the floor loaded differs from the last one loaded (`from` is 0 before any) |
| `on_dialogue` | `floor`, `character`, `stage`, `page` integers | a dialogue page is shown |
| `on_shop` | `bank` integer, the shop's stock bank; `cancel` boolean, writable | a shop is about to open, after the shopkeeper's dialogue. Cancelled, the shop does not open, and the shopkeeper goes back to standing. |
| `on_death` | none | the player dies, before the revival or restart |
| `on_save` | `slot` integer: 1 to 3 the game's slots, 4 the quick save, 5 the game set aside in coop | the game is saved, after its save data is written: a change to `save` in this handler goes into the next save |
| `on_load_game` | `slot` integer, as `on_save` | a save is loaded, after its save data is read |
| `on_ui_action` | `document`, `name`, `value`, `kind` strings | a press on one of this mod's own pages, or Enter in its text field; only that mod hears it ([`ui`](#ui)) |

## The sandbox and the budget

A mod gets Lua's `base`, `coroutine`, `table`, `string`, `math` and `utf8`
libraries, without:

- `io` and `os`: files go through `mod.fs`, time through `mod.time()`;
- `package`, C modules and `package.loadlib`: `require` is the host's own;
- `string.dump` and bytecode: `load` reads text only, as do `loadfile` and
  `dofile`, which reach only the mod's folder;
- `debug`, except `debug.traceback`.

`print` writes to the console as `mod.log` does.

Each callback, and the script's first run, may execute 100 million Lua
instructions; each mod may hold 64 MiB. Going over either stops the mod with
an error, even when the mod catches it with `pcall`, so a loop that never ends
or a table that never stops growing cannot hang or exhaust the game.

## `mod`

Given by the host to every mod, in every game.

| call | returns |
|---|---|
| `mod.id`, `mod.api_version` | the mod's id; the API version |
| `mod.log(...)` | prints `[id] ...` to the console |
| `mod.time()` | seconds since the game started |
| `mod.save_config()` | saves `config` when the callback returns |
| `mod.raise(event, [fields])` | raises an event of this mod's ([Other mods](#other-mods)); returns the fields as the subscribers left them |
| `mod.fs.read(path)` | the file's bytes, or `nil, reason` |
| `mod.fs.write(path, text)` | `true`, or `nil, reason`; makes the folders; not `.lua` files, `mod.json` or `assets/`, which would reload the mod |
| `mod.fs.exists(path)` | boolean |
| `mod.fs.list([folder])` | the names in a folder, sorted, folders ending in `/` |
| `mod.assets.set(disc_path, file)` | the mod's `file` replaces the disc's from its next load; a refused file is an error ([Replacing disc files](#replacing-disc-files)) |
| `mod.assets.clear(disc_path)` | this mod no longer replaces it, from its next load, even a file in `assets/` until the mod reloads |

Paths are relative to the mod's folder; `..`, an absolute path or a link that
leads outside it is refused.

## Replacing disc files

A mod's `assets/` folder holds files that replace the disc's, under the disc's
paths, so `mods/quiet/assets/KF/B1/SND0.SEQ` replaces the disc's `KF/B1/SND0.SEQ`.
A mod may be nothing else: a folder with `assets/` needs no `mod.json` or
`main.lua`. The disc's own files are never changed.

| kind | what it is |
|---|---|
| `.TIM` | textures and pictures |
| `KF/TIM/M001.`–`M009.`, `M101.`–`M115.`, `M999.`, `E0.`–`E3.` | pictures the disc names without `.TIM`: the spells' pages, the memory card's and quit's messages, the boxed system screens. Windows drops a name's trailing dot, so in `assets/` these may be `KF/TIM/M001` or `E0` |
| `.SEQ` | music, in the game's sequence format (it plays through the floor's sound bank) |
| `.TMD` | item models (`KF/ITEM1/I001.TMD`) |
| `KF/B0/MIX3.#6`, `#7`; `KF/B0/MIX9.#7`, `#8`; `KF/COM/MIX.TIM#5` | one picture inside a file of several: the opening's and ending's scroll pages, and the page of notification banners (below) |

Each file is checked when the mod loads, with the game's own parse, and held in
memory. A bad one fails the whole mod with a reason on the Mods page, as a Lua
error does; the game goes on. It is refused if it is not one of the kinds above,
the disc has no file at its path, it is empty or larger than the disc's file (the
game reads these into buffers made for the disc's sizes), it fails the check, or it
is a link.

- A replacement applies the next time the game loads that file: a texture loaded
  already stays until then, and `KF/COM/MIX.TIM` is kept for the whole run (but see
  its banners' page, below).
- When two mods replace a file, the last in the listed order wins.
- A replacement applies in both languages, and its size is checked against the
  language being played.
- None apply in a coop room, or from a mod Classic mode holds.

`mod.assets.set` and `mod.assets.clear` change this from Lua. `set` raises an error
with the same reasons.

**A picture inside a file.** Some files are several TIMs one after another, and a mod may
replace a few of their pictures on their own, named by the file and the picture's number
from 0: `KF/B0/MIX3.#6` and `#7` (the opening's scroll), `KF/B0/MIX9.#7` and `#8` (the
ending's), and `KF/COM/MIX.TIM#5` (the notification banners: LEVEL UP, LOCKED, ...). The
replacement is one TIM of the disc picture's colour depth and size in words, with a palette
exactly when the disc's has one (no wider and no taller), and no more bytes than the disc's picture. It
goes where the disc's picture goes, palette and all, whatever positions its own header
says, so a mod need not know where the game keeps it. The files' other pictures are textures
the scenes' models are mapped onto, and are not offered. The banners' page is uploaded again
during play whenever it changes (a mod sets or clears it, a language switch, coop pausing
the mods), since the game loads `KF/COM/MIX.TIM` only once.

What cannot be replaced yet, and why:

- **`.MIM`** (weapon and monster models). The game asks a model for animation clips
  by numbers in its code, and stops with an error if the file has fewer, which a
  check of the file's own bytes cannot see. Allowing it would mean comparing the
  file against the disc's.
- **`.DAT`** (the floors' monster models, sound banks, maps, menu text). Each is a
  container of many things read in a fixed order, and the game trusts values in it.
- **Larger textures, and PNG.** A `.TIM` lands in the PS1's 1024x512 texture store,
  so it is no sharper than the disc's. High-resolution textures are their own step.

## Other mods

Each mod has its own Lua state, so mods share no tables. They reach each other by copies, which is
what keeps one mod's bug out of another's data.

**Exports.** A mod puts what others may reach in the global `exports`; another reads it with
`mods.get(id)`:

```lua
-- in the mod "bestiary"
exports.version = 2
function exports.kills(kind) return save.kills[kind] or 0 end

-- in another mod
local bestiary = mods.get("bestiary")
if bestiary then
  local kills, why = bestiary.kills(3)
end
```

`mods.get(id)` is nil unless that mod is running; a mod that is disabled, failed, or held by Classic
mode is not. Ask when you use it, not as your script starts: mods load one at a time, so the
other may not have loaded yet. A table you keep stays good across the other mod's reloads, since
each read and call looks the name up again. It cannot be written or walked with `pairs`; both are errors.

- **A value** read from it is a copy: `nil`, booleans, numbers, strings, and tables of them. Changing the copy
  changes nothing in the other mod, and a table reached twice arrives as two tables. A read of a mod gone is nil.
- **A function** must be at the top level of `exports`. It gets copies of its arguments and returns copies.
  If the mod is gone, has no such function, errs, or the calls nest over 16 deep, you get `nil` and the
  reason instead of its results.
- **What cannot cross** is an error in the mod holding it: a function, a coroutine, a table as a key, tables
  nested over 16 deep (a table holding itself comes to this), or over the memory cap in all. So a function
  passed as an argument stops the caller, and one left inside an exported table or returned stops the exporter.
  To be called back, subscribe to an event.

**Events.** A mod raises events of its own, and any mod may listen:

```lua
-- in the mod "arena"
local out = mod.raise("wave_starts", { wave = 3, monsters = 10 })

-- in another mod
mods.on("arena", "wave_starts", function(e) e.monsters = e.monsters + 2 end)
```

Subscribers run in the listed order, each with a copy of the fields as the one before it left them,
and `mod.raise` returns the last of these, as the game's own events let a handler change a
field. `fields` may be left out; there is no check of what they hold, which is for the two mods to agree on.
`mods.on(source, event, nil)` removes a handler. A subscription needs no running source, and lasts through
its reloads; it goes with the subscriber's own state, so subscribe where your script runs. Raised while
calls between mods are already 16 deep, an event reaches nobody.

**Failure and budget.** An error stops the mod it happens in, not the one that called it, and an event's
subscriber that errs leaves the fields as they were. The called mod has its own budget for an outermost call,
so it stops only if that one call runs away; if it comes back, what it spent is charged to its caller, so a
caller that keeps calling goes over its own. A function called directly from `on_between_updates` may run a `kf.call` that
changes the game, as the caller could.

## `config`

A table that persists per mod. Values may be numbers, booleans, strings or
nested tables with string keys. It is saved when the game's menu changes one of the mod's menu rows, when the mod
unloads, or when a callback that called `mod.save_config()` (or `kf.save_config()`) returns.

```lua
config.speed = config.speed or 1.5          -- default on first run
function on_ui_action(e)
  if e.name == "faster" then
    config.speed = math.min(config.speed + 0.5, 3)
    mod.save_config()
  end
end
```

## `save`

A table kept with each save slot, in the game's save folder: `slot1.mods.json`,
`slot2.mods.json` and `slot3.mods.json` beside the slots, `quick.mods.json`
beside the quick save, and `aside.mods.json` beside the game set aside in coop.
Its values are those of `config`, and each mod has its own part, by id.

It is written when the game saves, and read when a save loads, before
`on_load_game`. It is cleared when a new game starts, including the restart
after a death without the Dragon King grass fruit; a revival keeps it. A mod that
is disabled keeps its part in the save, and gets it back when enabled.

A load replaces the table, so read `save.x` each time rather than keeping the
table in a local:

```lua
function on_kill(kill)
  if kill.by_player then
    save.kills = save.kills or {}
    save.kills[tostring(kill.kind)] = (save.kills[tostring(kill.kind)] or 0) + 1
  end
end
```

## `kf`

| call | returns |
|---|---|
| `kf.log(...)` | prints `[id] ...` to the console and `kf.log` |
| `kf.context()` | `"opening"`, `"gameplay"`, `"menu"` or `"scripted"` |
| `kf.frame()` | presented-frame counter |
| `kf.language()` | `"en"` or `"ja"`: the language the game's text is in now; it changes when the player switches in Configuration |
| `kf.time()` | seconds since start |
| `kf.key_down(name)` / `kf.key_pressed(name)` | SDL key names: `"F5"`, `"G"`, `"Left Shift"`; `pressed` is true on the first frame only. Both are false while a menu is open or a text field on a mod's page has the keyboard. |
| `kf.action_down(name)` / `kf.action_pressed(name)` | an action held by any of its keys, pad buttons or touch controls (below); `pressed` is true on the first update in `on_update`, the first drawn frame in `on_draw`. Both are false while a menu is open or a text field on a mod's page has the keyboard. |
| `kf.action_hold(name, on)` | while `on` is true, the game sees the action held, as if its key were down |
| `kf.action_press(name)` | the game's next button read sees the action held, and the one after released: one press |
| `kf.action_block(name, on)` | while `on` is true, the game does not see the action from the player's keys, pad or touch; a blocked movement or look direction also stops that direction of the stick and the mouse |
| `kf.view()` | `x, y, w, h` of the whole game picture in window points (wider than 4:3 in widescreen); a point is a pixel on an unscaled display, and every `ui` drawing call uses the same units |
| `kf.view_original()` | `x, y, w, h` of the original 320×240 area, centred in the picture |
| `kf.player.<field>` | read/write player state (below) |
| `kf.player_fields()` | list of field names |
| `kf.warp(floor [, cell_x, cell_z [, yaw]])` | queued, see below; `floor` is 1 to 5, or a floor of a mod that is running |
| `kf.equipped(slot)` | the item id worn in `"weapon"`, `"head"`, `"body"`, `"arm"`, `"leg"`, `"shield"` or `"accessory"`, or nil |
| `kf.equip(slot [, item])` | queued, see below |
| `kf.move_player(x, y, z)` | moves the player now, world units; `y` nil keeps the height. See Position below |
| `kf.save_config()` | as `mod.save_config()` |
| `kf.api_version` | the API's version: `"2.0"` |

The actions are `forward`, `backward`, `strafe_left`, `strafe_right`,
`turn_left`, `turn_right`, `look_up`, `look_down`, `attack`, `magic`,
`interact`, `inventory`, `pause`, `pause_or_back`, `confirm`, `back`, `run`
(by default Shift, the left stick's click, the touch Run button), `quick_save`,
`quick_load`, `compare_language` and `full_map` (by default M, the touch Map
button). `run` and `full_map` mean nothing to the game: they are there for mods.
An action's press in `on_draw` is seen while the game is paused, so a mod that
pauses can unpause on one. The player can rebind the actions in F1 > Settings >
Controls, so read an action rather than its default key; `kf.key_*` hotkeys are
not checked against the bindings, and a mod's hotkey can share a key with one.

`kf.action_down` and `kf.action_pressed` read the player's own controls,
without any mod's holds or blocks, so a mod can block `attack` and still read
the attack key. The holds and blocks of all mods add up, a hold wins over a
block, and a mod's go when it unloads or fails, and in coop. A blocked
`quick_save` or `quick_load` does nothing; a pressed one acts as the key does.

On a touch screen, `run` and `full_map` have no button until a mod reads them with
`kf.action_down` or `kf.action_pressed`, since the game itself gives them no meaning. The button
then stays until the game exits.

`kf.player` fields (integers): `hp max_hp mp max_mp gold experience next_level_experience
level physical_power magic base_physical_power base_magic
physical_power_training magic_training magic_charge status_flags
cutting_attack striking_attack piercing_attack holy_attack fire_attack
cutting_defense striking_defense piercing_defense poison_resistance
magic_defense fire_defense curse_timer darkness_timer poison_timer
slowed_timer`, plus read-only `floor`. Writes go straight into the game's
`player_state`; the game may recompute derived stats later. A value outside
the field's range (a negative `gold`, an `hp` over 65535) is an error, not
truncated. `status_flags` is bits: 1 curse, 2 darkness, 4 poison, 8 slowed,
16 fire defense boost.

Position: `x`, `y`, `z` are read-only world units, 2000 per cell; `y` is the
eye height. `cell_x`, `cell_z` and `map_variant` are read-only, and so is
`highest_floor`. `yaw` (0–4095, wraps) and `pitch` (−191..191) are read/write.

`kf.move_player(x, y, z)` is the way to set the position, since `x`, `y` and `z`
are read-only. It moves the player at once, so it works from `on_update` and
`on_draw`. `x` and `z` are world units on the map (0 to the map's width and depth
less one), and a blocked cell is allowed; off the map is an error. `y` is the eye
height, an integer from −200000 to 200000, or nil to keep the height the player has.
With a height the player stands at it until the floor pulls them down, unless
`kf.play.fly` is on. `kf.world.standing_y(cell_x, cell_z)` gives the eye height
of a player standing on a cell, for a `y` that stands the player there.

### `kf.warp`

`kf.warp(floor [, cell_x, cell_z [, yaw]])` is queued and runs between game
updates. To another floor it loads that floor (floor 5 by its entry), then
moves the player to the cell; with none given, to a mod's floor's entry cell, or the first open cell of a disc's floor. On
the same floor it only moves. A floor outside 1–5, a cell off the map, or a
blocked cell on the current floor is an error at the call; a cell on another
floor that turns out blocked once it loads falls back to the first open cell.

### `kf.world`

| field | notes |
|---|---|
| `floor`, `map_variant` | read-only |
| `cell_blocked(x, z)` | boolean; true off the map, so a mod can look past the edge |
| `floor1_passage_opened`, `floor1_revival_enabled`, `floor5_character_arrived`, `floor5_weapon_transformed`, `floor5_boss_encounter_started`, `floor5_boss_defeated` | story flags, booleans, read/write |
| `floor3_revealed_pieces` | story flag, integer 0–4, read/write |
| `standing_y(cell_x, cell_z)` | the eye height of a player standing on that cell (the floor's height less the camera's); an error off the map |

### `kf.actors`

The monsters on the floor. A slot is *listed* when it holds an actor that is not disabled. Every call
on an unlisted slot is an error, except `get`, which returns nil. The calls work in gameplay or a
menu with a floor loaded, and are an error anywhere else.

| call | returns |
|---|---|
| `kf.actors.list()` | the listed actors, in slot order: `{slot, kind, hp, x, y, z, yaw, cell_x, cell_z, action}` |
| `kf.actors.get(slot)` | that table, or nil |
| `kf.actors.kinds()` | the kinds placed on this floor: `{kind, hp, experience, gold, drop_item}`, `drop_item` -1 for none. Works in `on_map_load` too, where a mod chooses a base for a new kind |
| `kf.actors.set_hp(slot, hp)` | HP 1 to 65535; not on an actor that is dying (kill takes one down) |
| `kf.actors.move(slot, x, z [, yaw])` | to a world position in an open cell, at the floor's height |
| `kf.actors.kill(slot)` | dies as the game kills: its death animation and drops play; no experience, no `on_kill` |
| `kf.actors.remove(slot)` | vanishes with no death and no drop; its slot and cell are free again |
| `kf.actors.spawn(kind, x, z [, yaw])` | the new slot, or nil when the pool is full; a kind not placed on this floor is an error |

`kind` is the monster's definition id; it means a different monster on each floor. `action` is
`"idle"`, `"wander"`, `"pursue"`, `"retreat"`, `"attack"`, `"hurt"`, `"dying"` or `"other"`. Positions
are world units, 2000 to a cell; `yaw` is 0 to 4095.

A killed monster stays listed, as `"dying"`, after its death animation: the game keeps it on the floor
until the player is out of range, and `remove` takes it out. A monster that has not woken reads hp 0,
and wakes at its definition's full HP, which overrides `set_hp`.

```lua
local kinds = kf.actors.kinds()
if #kinds > 0 then kf.actors.spawn(kinds[1].kind, kf.player.x, kf.player.z + 4000) end
```

### `kf.items`

The player's pack: each item id, 0 to 79 and a mod's from 160 ([`kf.content`](#kfcontent)), holds up to a stack of 99.

| call | returns |
|---|---|
| `kf.items.count(item)` | how many the pack holds |
| `kf.items.give(item, n)` | adds `n` of a named item, up to a stack; the new count |
| `kf.items.take(item, n)` | takes `n`, down to 0; the new count |
| `kf.items.drop(item, x, z)` | lays a named item at a world position in an open cell, falling as a monster's drop does; not item 39, the gold coin |
| `kf.items.name(item)` | the item's English name, or nil for an id with none |
| `kf.items.description(item)` | what it does, as the item menu says in English (`"Heals 25 HP."`), or nil |
| `kf.items.slot(item)` | the equipment slot the item fits (`"weapon"`, `"head"`, `"body"`, `"shield"`, `"arm"`, `"leg"`, `"accessory"`), or nil; nil too for an id outside 0 to 79 |

`give` and `take` take a named item and `n` of at least 1; a larger `n` is held to a stack.

### Equipment and magic

`kf.equip(slot [, item])` wears a carried item that fits the slot (a helm in `"head"`, a shield in
`"shield"`), or takes it off when `item` is nil. It is queued like `kf.warp`: `kf.equipped` shows the
change from the next update. The pack keeps the item's count, as the equipment menu does. Full Plate
takes the arm and leg armour off, as the menu does. The slots, in the order coop keeps them, are
`"weapon"`, `"head"`, `"body"`, `"shield"`, `"arm"`, `"leg"` and `"accessory"`.

`kf.magic.learned(spell)` and `kf.magic.set_learned(spell, learned)` take a spell from 0 to 8, in the
game's order (the spell menu lists 4 to 8). Unlearning the selected spell deselects it, as the menu does.

`kf.magic.selected()` is the spell selected, 0 to 8, or nil for none. `kf.magic.select(spell)` selects a
learned spell at once, as the spell menu does, and is an error for one not learned; `select()` or
`select(nil)` deselects.

### `kf.automap`

The floor as the automap sees it, published once per update, and what the
player has seen of it. Cells are one unit: x grows east, z north, and cell
(x, z) spans x to x+1. Read-only.

| field or call | returns |
|---|---|
| `floor` | 1 to 5; 0 when no floor is loaded |
| `owns_map` | boolean: the Keeper's or the Magician's map is in the pack |
| `serial` | counts up on every publish |
| `player_x`, `player_z` | numbers, in cells |
| `player_yaw` | radians: 0 faces north, increasing turns west |
| `cell(x, z)` | `"void"` (nothing built), `"wall"`, `"floor"`, a diagonal half (`"half_x_ge_z"`, `"half_sum_le"`, `"half_z_ge_x"`, `"half_sum_ge"`, named by where the walkable half is in the cell's own 0..1 x and z), `"door"`, `"door_open"`, `"chasm"` (walkable, but only by a fatal fall), `"harp_bridge"` (lowered), `"harp_bridge_raised"` |
| `hazard(x, z)` | `"none"`, `"pit"`, `"poison"` or `"bottomless"` |
| `seen(x, z)` | boolean: seen on this floor; kept with each save slot and the quick save, forgotten by a new game |
| `markers()` | a list of `{kind, label, items, x, z}`, at points in cells |

Off the map a cell is `"void"`, with no hazard, and not seen, so a drawing loop
can look past the edge. A marker's `kind` is `"door"`, `"locked_door"`,
`"warp"`, `"save_point"`, `"fountain"`, `"npc"`, `"item"`, `"chest"`, `"enemy"`
or `"harp_bridge"` (the middle of one). `label` is the warp's destination (1–5
a floor, 10 a teleport on the same floor, 11 the way out), 1 for a full
fountain, the person's character id, or a lock's link for a locked door or
chest (255 when open; below 128, the item id of the key it takes). `items` is
an item's id, a chest's contents or an enemy's drop. Items, chests and enemies
are listed whether or not they have been seen: a map that shows them is
cheating.

### `kf.online`

`kf.online.players()` lists the other players in the online room as
`{floor, x, z, yaw}`, in cells and radians as `kf.automap`. Empty offline.

### `kf.game`

| field | notes |
|---|---|
| `speed` | number, 0.25–8: game time at that multiple of real time |
| `paused` | boolean. `on_update` does not run while paused, so unpause from `on_draw` |
| `music_while_paused` | boolean: while this mod pauses, the music plays on. Another mod's pause without it stops the music |
| `mouse` | boolean: the mod takes the mouse. The cursor shows, and the game gets no mouse input (no look, no attack) |

### `kf.play`

| field | notes |
|---|---|
| `noclip` | boolean: walls do not stop the player; height still follows the floor |
| `invincible` | boolean: HP losses are ignored, so no death; a fatal fall or drop and a fatal floor do not kill either |
| `peaceful` | boolean: enemies never attack the player |
| `move_speed`, `turn_speed` | number, 0.25–8 |
| `top_speed` | number, 0.25–8: the walking speed limit, as a sprint or run would raise it (1.6 is the usual value). Not while slowed |
| `fly` | boolean: the player's height stays where it is. No falls, no pit or fatal-drop death, and the height is not pulled to the floor; walls still block unless `noclip` is on. Move up and down with `kf.move_player` |
| `no_look_lead` | boolean: the picture shows the view as the game's updates leave it, and does not show the mouse's turn ahead of them. For a mod that eases the view itself, which writes `kf.player.yaw` and `pitch` in `kf.hook.after.player_update`, before the update's camera is taken; the lead and easing together judder |

Each mod's `kf.play` and `kf.game` values are its own; the game combines them.
A switch is on when any mod turns it on, speeds multiply, and the product is
held to 0.25–8. A mod's values are dropped when it unloads, reloads or fails.

### `kf.rules`

KF1 keeps its rules as tables: each floor's monster definitions, the level
growth table, the shops' prices, and the weapon and armour records (the only
regeneration there is). So a rule is a value a mod sets, not a function the game
calls. The game keeps its own numbers and lays each running mod's values over
them; per field, the mod later in load order (the Mods page's order, by name)
wins. A mod's values are laid when the callback that set them returns, and again
each time the game reloads a table (a floor's definitions at every map load, the
prices when the language changes). They come off, and the game's numbers come
back, when the mod is disabled, reloads, fails or calls `kf.rules.clear()`, and
while the mods are paused in coop. Damage stays `on_damage`'s and drops
`on_drop`'s; a rule changes the numbers those events start from.

| call | |
|---|---|
| `kf.rules.set_monster(floor, kind, values)` | a monster kind's numbers on a floor (1 to 5 or a mod's; `kind` 0 to 31, as `kf.actors` names it) |
| `kf.rules.set_level(level, values)` | what reaching a level gives, 1 to 40 |
| `kf.rules.set_price(item, shop, values)` | an item's prices (0 to 79, or a mod's) in a shop: its stock bank as `on_shop` reports it, 1 or 2 |
| `kf.rules.set_regen(item, values)` | a weapon's (0 to 12) or armour's (13 to 38) intervals; accessories have none |
| `kf.rules.clear()` | drops the calling mod's values |
| `kf.rules.original_monster(floor, kind)` | the game's own numbers, shaped like `set_monster`'s values; nil unless that floor is the one loaded |
| `kf.rules.original_level(level)`, `original_price(item, shop)`, `original_regen(item)` | the same for the other tables; nil before the game has loaded the table |

Every field of `values` is optional. A second call for the same record merges
its fields over the mod's earlier ones. A field that does not exist, a value
that is not an integer or one outside the field's range is an error at the
call. `kf.actors.kinds()` shows the numbers in play, rules laid; scale from
`original_*`, so a factor applied again never compounds.

`set_monster`:

| field | range | |
|---|---|---|
| `hp` | 1–65535 | the HP a monster wakes with; one already awake keeps its HP |
| `experience` | 0–32767 | the EXP the player's kill gives, before `on_kill` |
| `gold` | 0–65535 | the gold it drops is a random amount below this |
| `drop_item` | -1, 0–79, a mod's | the item a respawning monster drops when its roll passes (a placed one drops its placement's); -1 none. 39, the gold coin, is refused: set `gold` |
| `drop_chance` | 0–255 | the roll passes when a random 0–255 is at most this |
| `attack = {cutting, striking, piercing}` | 0–999 | its blows' attack |
| `defense = {cutting, striking, piercing, holy, fire}` | 0–999 | its defense against the player's blows and spells |

`set_level`:

| field | range | |
|---|---|---|
| `max_hp`, `max_mp` | 1–9999, 0–9999 | the maximums on reaching the level |
| `power_step`, `magic_step` | 0–999 | added to the base physical power and magic on reaching it |
| `experience` | 1–99999 | the total EXP at which the next level comes |

Level 1 is a new game's start: its maximums, the starting powers and the EXP
for level 2. Past level 40 each level adds the difference between levels 39
and 40, so keep those rising. A level's values change later level-ups only: the
maximums the player has, and the EXP for the next level, were fixed when the
last level came, and are the player's (kept in saves).

`set_price`: `buy` and `sell`, 0–65535, read when the player buys or sells and
when the shop's menu shows them.

`set_regen`: the updates between points, 0–65535, 0 for none. `hp_every`
(weapons and armour) regains 1 HP, `mp_every` (weapons) 1 MP, `hp_drain_every`
(armour) loses 1 HP, raising `on_damage` with cause `"equipment"`. A point comes
when the game's count of updates is a multiple of the interval.

The rule tables are never saved: a save holds the player and the world, so a
save made with a mod's rules loads with the game's numbers when the mod is off.
What the rules did stays, as a `kf.player` write does: the maximums and powers
gained at a level-up, the gold spent, the items dropped. In coop the rules come
off when the coop world comes into play, before its first update; a floor's
snapshot sent to another player carries the definitions, and the receiver keeps
its own.

```lua
-- Every floor's monsters at twice their HP: a floor's numbers are known while it is loaded.
function on_map_load(map)
  for kind = 0, 11 do
    local original = kf.rules.original_monster(map.floor, kind)
    if original and original.hp > 0 then
      kf.rules.set_monster(map.floor, kind, {hp = math.min(65535, original.hp * 2)})
    end
  end
end
```

### `kf.raw`

Every named global and struct field of the decomp, read and written by its
decomp name: `kf.raw.player_state.vitals.current_hp`, `kf.raw.item_stock[0][5]`.
It reaches what the curated tables above do not, at the price of stability:
the names are the decomp's and change when it renames them, and nothing here
is covered by the API's version. Prefer the curated tables where they reach.

| access | does |
|---|---|
| `kf.raw.<global>` | a struct or an array as a proxy; any other value as itself |
| `proxy.<field>`, `proxy[i]` | the same, one step down; arrays index from 0, as the game does |
| `proxy.<field> = v`, `proxy[i] = v` | writes one value: an integer, boolean, number or string |
| `#proxy` | an array's length |
| `pairs(proxy)` | a struct's fields in order, or an array's indices from 0 |
| `kf.raw.copy(proxy)` | the whole struct or array as a table, arrays keyed from 0 |
| `kf.raw.path(proxy)`, `tostring(proxy)` | `"player_state.vitals"` |

A proxy holds its path, not an address, and resolves it again from the global
on every access, so a mod may keep one (`local vitals = kf.raw.player_state.vitals`)
for as long as it likes. Every write is checked before it is stored: against
the field's type (an integer's width and sign, an enum's declared values, a
flags enum's bits, a string's length), its array's bounds, and the range the
game survives, from `port/ext/raw_layer.toml` (a map object's `cell_x` is 0 to
99, the grids' columns). Some fields are read-only, each with its reason in that
file and in `api.d.lua`: the equipped and selected ids, the player's position
and current floor, the model and animation choices, and others a write would
crash the game through. A wrong name, index, kind or range,
or a write to a read-only field, is an error that stops the mod, as a bad
`kf.player` write does. Assigning to a whole struct or array is an error.

Not reachable: raw pointers (reach what one points to through the global that
owns it), the allocators, and fields whose types the decomp's headers do not
describe; `api.d.lua` lists every global, field, range and enum, and the
generator's report (`build/<preset>/generated/raw_layer_report.txt`) lists
what is left out and why.

What a write does is the mod's to manage. The game may overwrite it at its
next update, or leave other state out of step with it. Raw writes and
`kf.rules` reach the same tables (monster definitions, level growth, prices,
equipment records); `kf.rules` lays its values again at the next map load,
over a raw write. Equipment changes through `kf.equip`, and the floor through
`kf.warp`, not through `kf.raw`.

Cost, measured headless: about 0.3 µs to read through the whole path from
`kf.raw` and 0.12 µs to read or write through a kept proxy, so 1,000 accesses
an update take well under a millisecond.

```lua
-- Refill HP when it falls below 10: a kept proxy, read and written every update.
local vitals = kf.raw.player_state.vitals
function on_update()
  if vitals.current_hp < 10 then vitals.current_hp = vitals.maximum_hp end
end
```

### `kf.call`

The game's own functions, called by their decomp names, every argument checked
before any game code runs. Like `kf.raw` it promises nothing: the names follow the
decomp's renames, and the curated tables are better where they reach.

```lua
function on_between_updates()
    kf.call.player_add_experience(100)
    local slot = kf.call.actor_pool_find_at_tile(10, 12)
    if slot >= 0 then
        kf.call.actor_apply_damage(slot, 50, 10, 0, 0, 0, 0, 4096, 0)
        kf.call.actor_prepare_charge_toward_player(slot)   -- on that actor
    end
    if want_shop then
        want_shop = false
        kf.call.menu_open_shop(1)                          -- returns when the player leaves it
    end
end
```

| crossing | as |
|---|---|
| an integer, enum or flags | an integer, within the parameter's range and the enum's values |
| a bool, float or fixed string | a boolean, number or string |
| a struct or array | a table with every field, arrays keyed from 0: what `kf.raw.copy` gives. It is copied |
| an actor, effect, map object, map event or floor item | its slot in the game's pool, an integer; a null returned is `nil` |
| the return value, then any out parameters | the call's results, in that order |

The game has functions that act on "the current actor" or "the current effect" and
take none. Here they take its slot as a first argument, `subject`, and the actor or
effect is current for that one call.

A call that changes state may run only directly in `on_between_updates`, on the
mod's main thread: not in `on_update`, `on_draw`, an event handler or a coroutine.
Elsewhere the game may be walking what the call changes, so a call there could
corrupt memory, and it is an error. Functions the definitions file marks "May be
called anywhere" (the math in `kf/lib/math.h` and `fixed_math.h`) change nothing and
can run from any callback. To act on an event, set a flag in its handler and call in
the next `on_between_updates`.

Functions the definitions file marks "Runs frames" (a shop, a dialogue page, a warp,
fading the music) return when they are done, which may be when the player presses
something. Every mod's `on_update` and `on_draw` go on running in those frames, the
caller's own included, and none of them can make a call that changes state. While
one runs, editing a mod's files or using the Mods page takes effect only after it
returns. If a mod errs in those frames it stops: another mod at once, the caller as
soon as the call returns.

A wrong count, type or range, a free slot, or a call at the wrong time is an error
that stops the mod. If a call raises an event and the mod's own handler errs, the
call's effect stays and the mod stops as soon as the call returns; catching it with
`pcall` does not save the mod. Each call costs 1,000 instructions of the callback's
budget, and everything nested in a callback spends that one budget. A call that runs
frames costs 1,000,000 instead, so a callback can make 100 of them, and its frames
have a whole budget each. A call measured 0.16 µs of its own, or 0.71 µs passing
tables both ways (the plain build, 2026-11-01).

What a call leaves out of step (HP above the maximum, a door open with no one
through it) is the mod's to manage. What it could corrupt memory with is held back.
`kf.d.lua` lists all 170 functions with their ranges. Held back, with each
reason in the build's `raw_layer_report.txt`: cutscenes, which reset the sound device
the world is using; what replaces the game or returns to the world loop (`player_update`,
`game_play`, the root menu); anything that draws, writes the player's files, or takes
a raw buffer; and any pointer to a struct not yet read to confirm it is one struct and
not an array. See [CALL_LAYER_PLAN.md](CALL_LAYER_PLAN.md).

### `kf.hook`

A mod's code before, after or in place of a game function, whoever calls it: the game
itself, a table of functions, another mod. Its names follow the decomp's as `kf.call`'s do,
and it promises nothing.

```lua
-- Twice the experience from everything.
kf.hook.before.player_add_experience(function(amount)
    return amount * 2
end)

-- Log every level's load.
kf.hook.after.map_load_floor(function(floor, variant)
    mod.log("floor " .. floor)
end)

-- A monster that never notices the player, unless its slot is even. It takes the current
-- actor's slot first, as kf.call does.
kf.hook.replace.actor_update_awareness(function(original, subject)
    if subject % 2 == 0 then original(subject) end
end)
```

Each takes a handler, or `nil` to remove this mod's. A mod has one handler of each kind on
a function, and may set them at any time; they go when the mod unloads.

| | the handler gets | the handler returns |
|---|---|---|
| `kf.hook.before.<f>` | what `kf.call.<f>` takes | nothing, or all of those to change them |
| `kf.hook.after.<f>` | what `kf.call.<f>` returns, then what `<f>` was given | ignored |
| `kf.hook.replace.<f>` | `original`, then what `kf.call.<f>` takes | what `kf.call.<f>` returns |

`original(...)` runs the next mod's replacement or the game's own function, as often as
the handler likes, and only while the handler runs and not in a coroutine. What a function
fills through a pointer is one of its returns, and a table.

**How far each can go.** `kf.d.lua` lists what each function has.

- **Every function whose signature crosses** can be watched, 270 of them, including what
  `kf.call` holds back: the world update, loading a floor, cutscenes.
- **Those `kf.call` can call** may have their arguments changed, since each argument's range
  has been read: 134 of them. A changed value is checked as a `kf.call` argument is.
- **Those whose return a caller can take from a mod** may be replaced, 112 of them: functions
  returning nothing, a bool, an enum or a pool's element. A function returning a plain number
  needs a range read first, in `port/ext/hook_layer.toml`. Returning `nil` for a pool's element
  is refused unless the file says its callers take it.

A value the handler hands back unchanged always passes, even where the game's own is out of
range. Math (`kf/lib/math.h`, `fixed_math.h`) has no hook points, nor do functions the headers
define inline, private to a `.cpp`, overloaded, or in a namespace; the report says which.

**Order.** Mods run in the listed order. `before` handlers run first to last, each seeing
what the last left. Replacements nest with the first outermost. `after` handlers run last to
first.

**Inside a handler.** It runs inline, inside whatever the game is doing, as an event's does:
it can read and write through `kf.raw` and the curated tables, and a `kf.call` that changes
state is an error. To act on it, set a flag for the next `on_between_updates`.

**When a mod errs** it stops, and the game goes on: with the next mod's replacement, or with
the game's own function unless the failing mod already ran it, in which case what it returned
stands. `pcall` does not save a mod from a handler's own bad values, which are a refused
argument or result.

**The budget.** A mod's handlers share one callback's budget per displayed frame, and each costs
1,000 instructions, so a hook on a function called thousands of times a frame stops the mod and
not the game. Handlers below one of the mod's own callbacks spend that callback's. A replacement
running frames through `original` costs 1,000,000, and its frames have their own, as a `kf.call`'s do.

**What is skipped.** A call the layer cannot describe runs the game's function with no hook: a
null pointer to a struct, an object outside its pool, or a call off the game's thread.

What a replacement leaves out of step (a door that never opens, a monster that never dies, a
game that waits forever for what the function did) is the mod's to manage. What it could corrupt
memory with is held back. See [HOOK_LAYER_PLAN.md](HOOK_LAYER_PLAN.md).

### `kf.content`

New things beside the disc's. Plan and limits: [CONTENT_LAYER_PLAN.md](CONTENT_LAYER_PLAN.md).

| call | returns |
|---|---|
| `kf.content.item(row)` | the item's id, 160 or above |
| `kf.content.monster(base)` | a new kind on the floor now loaded, a copy of `base` |
| `kf.content.floor(row)` | the floor's number, 6 or above, for `kf.warp` |

```lua
local ring, crypt

function on_load()
    ring = kf.content.item{
        key = "ember_ring",            -- the mod's own name for it; its id follows from this, from run to run
        name = "EMBER RING",           -- capitals, digits, spaces and ' - . : what the menus can spell, 22 at most
        japanese = "ひのゆびわ",         -- optional; the menus use name without it
        description = "Warm to the touch.",
        model_item = 48,               -- the disc item whose model it shows, in menus and on the ground, and falls as
        buy = 500, sell = 250,         -- optional, in both shops; or kf.rules.set_price
    }
    crypt = kf.content.floor{key = "crypt", folder = "floors/crypt", entry_x = 14, entry_z = 1}
end

function on_use_item(e)
    if e.item == ring then
        kf.player.hp = kf.player.max_hp
        kf.items.take(ring, 1)
        e.used = true
    end
end

function on_map_load(e)
    local kinds = kf.actors.kinds()                     -- kinds differ by floor, and a floor may have none
    if #kinds == 0 then return end
    local brute = kf.content.monster(kinds[1].kind)     -- again each load: a floor's kinds are that floor's
    kf.rules.set_monster(e.floor, brute, {hp = 400, drop_item = ring})
end
```

**Items.** A mod's item is listed in Use and Drop, can be bought and sold where a shop's stock bank holds it
(`kf.raw.item_stock[1][id]`), is picked up, lies on floors and is saved. `model_item` is its model, so its
look is a disc item's. There are 95 ids. Not yet: equipping one, and a model of its own.

**Saves.** An id is kept for its `key` in `mods/.content_ids`, and never given to another key. A mod's items in a
save stay when the mod is off, unlisted, and are there again when it is back; one on the ground shows as a Moonstone.
A save's `slot1.content` beside the card holds them, so the card stays the PlayStation's own bytes for the disc's
80 ids. The ids are this machine's: a save copied elsewhere with the same mods may name other items.

**Monsters.** A kind shares its base's model and clips, so it needs no check of its own and looks like its base.
Change its numbers with `kf.rules.set_monster`. A floor has 32 kinds, of which the disc's use the first 12. Kinds go
at the next floor load, so add them in `on_map_load`, in the same order each time to keep their numbers.
`kf.actors.spawn` makes them; a floor's own placements make the kinds its files hold.

**Floors.** A floor is a folder of the mod's with the disc floor's four files: `MIX.TIM`, `MIXA.DAT`, `MIXB.DAT` and
`SND0.SEQ`. `tools/mod_floor_from_disc.py KF/B1 mods/mine/floors/crypt` writes a start from one of the disc's (your
own copy; never ship it). There is no editor yet. Each is checked when `kf.content.floor` is called, with the reason
as the error, and held in memory; a file may be no larger than the disc's largest. The game has no way to get there
but `kf.warp`, so a mod makes its own way in and out, say from `on_update` when the player stands on a cell.

- It may hold 16 floors in all, and a floor may have no people, events, signs or inscriptions yet: their pictures and
  pages are disc files. `kf.automap` reads floor 0 there, so the map stays dark, and the Truth Mirror shows nothing.
- A floor's state is saved in the same side file. A save made on a mod's floor shows as damaged until its mod is back.
- A floor whose files change between saves starts afresh, and it cannot change while the player stands on it.
- None of this applies in coop, where mods are off and a mod's items and floors stay out of the room.

### `kf.audio`

The game's sounds and music, and a mod's own WAV files.

| call | notes |
|---|---|
| `kf.audio.play_effect(program, tone, note [, volume])` | a sound from the floor's bank: program 0-127, tone 0-15, note 0-127, volume 0-127 (default 127). Out of range is an error; an id the bank lacks is silent. The player's sound setting applies. |
| `kf.audio.play_effect_at(x, y, z, program, tone, note [, volume])` | the same at a world position, through the game's distance and pan; nothing 16000 or more from the listener on any axis |
| `kf.audio.play_music(index)` | the current floor's `SND<index>.SEQ`, index 0-2, cutting off what plays. An error with no sound bank loaded (the title, the opening) or while the game fades the music out. |
| `kf.audio.stop_music()` | stops the music at once. An error during a fade, as above. |
| `kf.audio.load(file)` → sound | a WAV from the mod's folder: PCM at 8 or 16 bits, 1 or 2 channels, 8000-96000 Hz. An error with the reason if it cannot. |
| `kf.audio.play(sound [, {volume, pan, loop}])` → voice or nil | volume 0-1, pan -1 (left) to 1 (right). nil when all 16 voices, shared by all mods, are busy |
| `kf.audio.stop(voice)`, `kf.audio.playing(voice)` → boolean | a voice that has ended does nothing, and is not playing |

A mod's sounds take at most 64 MB decoded, and are freed when it unloads. They follow
the game's master volume, keep playing while the game pauses with its music on, and
stop while mods are off (coop) or the mod is held. Only WAV: other formats would add a
decoder that reads strangers' files.

```lua
local bell
function on_load() bell = kf.audio.load("bell.wav") end
function on_level_up() kf.audio.play(bell, {volume = 0.8}) end
```

### `kf.scene`

Lines and markers in the world, as real faces of the game's picture: walls hide
them and smoothing moves them with the camera. For text at a point, use
`ui.world_to_screen` with `ui.draw_text`; the drawing is over everything, so walls do
not hide that.

| call | notes |
|---|---|
| `kf.scene.line(x1, y1, z1, x2, y2, z2 [, r, g, b, a [, width]])` | world units, y down; `width` above 0, at most 1024 (default 1) |
| `kf.scene.marker(x, y, z [, size [, r, g, b, a]])` | a square facing the camera; `size` above 0, at most 4096 (default 16) |

- Call them in `on_update` or an event; in `on_draw` they are an
  error. All shapes are cleared before each `on_update`, so draw them every update.
- The game builds a picture before `on_update` runs, so a shape shows in the next
  update's picture. Menus and transitions draw no world, so none shows there.
- Colours are 0-1, unlit and not fogged. The PS1 has no alpha: `a` below 1 adds the
  colour scaled by `a`, so a shape can brighten what is behind it, not darken it.
- A line is cut 16000 units from the view and at the camera; a marker past that is
  not drawn. Going over 4096 shapes in an update is an error, which stops the mod.

```lua
-- A marker in the next cell to the +z side of the player, who stands at the camera.
function on_update()
  local p = kf.player
  kf.scene.marker(p.x, p.y, p.z + 2000, 64, 1, 0.8, 0.2)
end
```

## `ui`

Two halves: drawing over the game in `on_draw`, and the mod's own pages, RmlUi documents from its folder, at any
time. Colours are 0–1 floats. Positions and sizes are the window's pixels, as `kf.view` gives them; mod drawing is not
affected by the interface scale.

### Drawing

Only inside `on_draw`. The shapes go on one of two canvases the interface draws each frame.

| call | notes |
|---|---|
| `ui.draw_text(x, y, s [, r, g, b, a [, size]])` | with a shadow; `size` in pixels (default 18) |
| `ui.draw_rect(x, y, w, h [, r, g, b, a [, filled]])` | filled unless `filled` is false (then a 1-pixel outline) |
| `ui.draw_line(x1, y1, x2, y2 [, r, g, b, a [, thickness]])` | thickness in pixels (default 1) |
| `ui.draw_circle(x, y, radius [, r, g, b, a [, filled [, thickness]]])` | filled unless `filled` is false |
| `ui.draw_polygon({x1, y1, x2, y2, ...} [, r, g, b, a [, filled [, thickness]]])` | 3 to 64 points; filled (the default) must be convex |
| `ui.push_clip(x, y, w, h)`, `ui.pop_clip()` | clips the layer's drawing; the end of `on_draw` pops any left |
| `ui.layer(name)` | `"foreground"` (the default each `on_draw`): over everything; `"background"`: over the picture, under the pages and menus |
| `ui.text_size(s [, size])` → w, h | pixels |
| `ui.mouse()` → x, y | window pixels |
| `ui.mouse_down(button)` → bool | 1 left, 2 right, 3 middle; false while a menu is open |
| `ui.mouse_wheel()` → steps | since the last drawn frame, up positive; 0 while a menu is open |
| `ui.game_to_screen(x, y)` → x, y | converts PS1 320×240 coordinates (the original area, where the game's HUD and menus are) |
| `ui.world_to_screen(x, y, z)` → x, y or nil, nil | a world point through the camera this frame shows; nil behind the camera or with no world drawn (menus) |

### A mod's pages

A page is an `.rml` file in the mod's folder, with its `.rcss` styles and images beside it, in
[RmlUi](https://mikke89.github.io/RmlUiDoc/)'s HTML and CSS. The menu font is named `Cabin` (regular and bold); `Mincho` is still loaded. A page is drawn over the
game and under the game's own menus; it takes the mouse where it covers the picture, so a full-screen page that
should let the game have the mouse gives its body `pointer-events: none` and its panels `pointer-events: auto`.
RmlUi has no default style sheet: every element is inline until a style says otherwise, and a scroll area's bar
needs a size (`scrollbarvertical { width: 6dp; }`) or it covers the area. `mods/debug/panel.rml` is a whole example.

| call | notes |
|---|---|
| `ui.load(path)` → page or nil | the page at `path` in the mod's folder (`"panel.rml"`, `"pages/map.rml"`), loaded hidden; nil when it does not load, and `kf.log` says why. The handle is the path. Call it in `on_load`: a reload drops the mod's pages |
| `ui.show(page)`, `ui.hide(page)`, `ui.shown(page)` → bool | mods' pages hide while mods are off (coop) and come back after |
| `ui.set_text(page, id, s)` | the element's content as plain text |
| `ui.set_rml(page, id, rml)` | the element's content as RML; nothing is rebuilt when it is the same as before, so a page can be written every frame and a text field in it keeps its typing |
| `ui.set_classes(page, id, classes)` | the element's `class`, space-separated |
| `ui.field(page, id)` → s, `ui.set_field(page, id, s)` | a text field's (`<input type="text">`) text. While a field has the keyboard, the keys do not reach the game or `kf.key_*` and `kf.action_*` |

A press on an element with `data-action="name"` (or inside one), and Enter in a field with `data-enter="name"`,
raise `on_ui_action` in that mod alone (its fields: `document`, the page as `ui.load` named it; `name`; `value`,
the element's `data-value` or `""`; `kind`, `"press"` or `"enter"`):

```lua
local page
function on_load()
  page = ui.load("panel.rml")   -- <div id="count"></div><button data-action="add" data-value="5">+5</button>
  ui.show(page)
end
function on_ui_action(e)
  if e.name == "add" then
    config.count = (config.count or 0) + tonumber(e.value)
    ui.set_text(page, "count", tostring(config.count))
  end
end
```

## Examples

`mods/debug` (`kf.play`, `kf.game`, `kf.warp`, bookmarks) and `examples/mods/crypt`
(`kf.content`, `kf.hook`, `kf.call`,
`kf.raw`, `exports` and `mod.raise`: a sigil, a floor, a kind of monster and what it drops; the floor comes from
your own disc by `tools/mod_floor_from_disc.py`, and without it the sigil rouses the monsters where you stand) in
this repository. `scripts/example_mod_crypt.py` plays the crypt through. Only `mods/` ships: the crypt
is an example to read and copy into a mods folder by hand, and since 2026-11-05 a copy the game gave
a player moves to `mods_removed`, as the other retired examples do. The
build puts `mods/` beside the executable (in an APK, `assets/bundled_mods`, read through SDL), and the game copies each one into the
mods folder the first time it sees it, disabled unless it says
`default_enabled`; `mods/.examples` lists those
already offered, so an example you delete stays deleted.

## API 1.0

Decided 2026-10-23: mods stay Lua 5.4. It is small, interpreted (so it runs on
the 3DS and the consoles that forbid a JIT), easy to sandbox, reloads on save,
and modders know it. Luau, WebAssembly, native DLLs and C# were weighed; Lua's
missing types are made up for by a definitions file (below).

### What a mod can reach

Inside the game, everything; outside it, nothing but the mod's own folder. The
API is not a short list of approved knobs: a curated layer covers the common
cases with stable names, and a raw layer reaches every named global the decomp
has, so no mod waits on the curated layer to grow. A mod is meant to be able
to change how the game works, not only its numbers: call the game's functions,
run its own code in place of them, and add content the disc does not have. The
one line the raw layer holds is memory safety (decided 2026-11-01): no value
from Lua reaches the game's memory unchecked, since mods come from strangers.

| area | what | |
|---|---|---|
| player | stats (today), position, facing, map and floor, equipment, inventory, magic, status | read/write |
| entities | the actors loaded on the map: kind, HP, position, state; spawn and remove | read/write |
| world | the current map, its cells, story flags and the automap in the curated tables; doors, chests and triggers through `kf.raw` and `kf.call` | read/write |
| game flow | pause, update rate (turbo, slow motion), warp, load a map, the screen shown (menu, shop, save point) | |
| events | `on_damage`, `on_kill`, `on_item_pickup`, `on_floor_change`, `on_map_load`, `on_level_up`, `on_dialogue`, `on_shop`, `on_save`, `on_load_game`, `on_death` | a handler may cancel or change the event where the game allows |
| rules | EXP to the next level, level-up gains, drops, shop prices, enemy stats, HP and MP regeneration (KF1 has no hit or dodge roll); damage through `on_damage` | values over the game's tables (today): each mod in load order may change a field |
| input | the pad, keys and mouse in the game's own terms (actions, not keycodes); press and block actions | |
| assets | `.TIM` textures, `.TMD` models and `.SEQ` music | drop files in the mod's `assets/` under the disc's paths, or swap them from Lua at run time |
| drawing | 2D over the picture, plus 3D in the world: lines, markers, text at a point | |
| audio | play the game's sound effects and music, or the mod's own | |
| saves | a `save` table stored with each save slot, beside the game's own | |
| other mods | `mods.get(id)` reads another mod's `exports` and calls its functions, by copies; mods raise their own events (0.17) | |
| functions | call any game function the decomp's headers declare; run a mod's code before, after or in place of one | arguments checked as raw writes are |
| content | new items, monster kinds, floors (`kf.content`): the game's fixed-size tables grown so a mod's rows fit beside the disc's. A floor starts as a copy of one of the player's own disc's | |
| raw | `kf.raw.<global>.<field>`: every named global and struct field in the decomp, typed and bounds-checked | unstable: follows the decomp's renames |

### What a mod cannot do

These limits keep the player's machine and the game process safe, which
matters because mods travel as zip files from strangers:

- No files outside its folder. `io` and `os` are replaced by `mod.fs`, which
  reads and writes only inside the mod's folder, and `mod.time()`.
- No processes, no native code: no `os.execute`, `io.popen`,
  `package.loadlib` or C modules.
- No sockets. Online play goes through the networking layer
  ([NETWORKING_PLAN.md](NETWORKING_PLAN.md)), which can carry a mod's messages.
- No `debug` library beyond `debug.traceback`: the rest escapes the sandbox.
- No pointers. Raw access copies values in and out of a named field, checked
  against the field's type and the array's bounds.
- A budget: each callback gets an instruction count (`lua_sethook`) and each
  mod a memory cap (its own allocator). Going over stops that mod with an
  error, as a Lua error does today, instead of hanging or exhausting the game.

The sandbox and the budgets ship in 0.2; `mod.fs` and `mod.time()` are there.

### Timing

- `on_update()` runs once per game update, where `on_frame` runs now
  (`on_frame` stays as its alias). Game state is read and written here. (0.2)
- `on_draw()` runs once per displayed frame, which smoothing makes more
  frequent than updates; it draws, it does not change game state.
- Events run inline, at the point in the game code where the thing happens,
  on the thread the game runs on, so a handler sees and changes state the game
  is about to use, with no locking.

### Types for editors

`mods/kf.d.lua` is a Lua Language Server `---@meta` file listing every call,
field and event with its type, generated from the same binding tables as the
C++. VS Code, Neovim and others then complete names and flag mistakes. The
example mods ship a `.luarc.json` pointing at it.

### Where the code goes

- `libverdite/include/verdite/mods.h`: the game-agnostic host. Discovery,
  `mod.json`, live reload, the sandbox and budgets, `config`, `save`, `ui`,
  `mod.fs`, the event registry and the binding-table types. KF2 and KF3 get
  modding by linking it.
- `port/ext/mods.cpp`: KF1's bindings only, as tables: a new field, event or
  rule is a new table entry.
- Game code calls the event and rule points through a small header in
  `work/include/kf/platform/`, as `screen.h` does for Discord.
- The raw layer's tables are generated from the decomp's headers at build
  time, so they follow the pin when it moves.

### Stability

`kf.api_version` follows semver from 1.0.

| | promise |
|---|---|
| `mod`, `mods`, `config`, `save`, `exports`, the callbacks and events, `ui`, and `kf` apart from the three below | Within a major version every name stays and keeps meaning what it does. New names raise the minor version. A name goes only in a new major version |
| `kf.raw`, `kf.call`, `kf.hook` | Nothing: their names are the decomp's, and follow its renames |

`mod.json`'s `api_version` is how a mod says what it needs ([Where mods live](#where-mods-live)). The limits
of `kf.content` (95 items, 32 kinds a floor, 16 floors) may grow. `on_frame`, `kf.log` and `kf.save_config`, older
names for `on_update`, `mod.log` and `mod.save_config`, are held like the rest. `docs/api_surface.txt` holds the stable
names, and `tools/api_surface.py` in `scripts/check.sh` fails on one that goes or comes without that file changing.

### Online play

A mod that changes play (state writes, rules, events it cancels) marks itself
`"gameplay": true` in `mod.json`. Coop requires both players to run the same
gameplay mods, compared by a hash; visual and HUD mods are free. Until then
mods are off in coop (decided 2026-10-31).

### Order

1. ~~Move the host into libverdite. Add the sandbox, budgets, `on_update`, and
   generation of the definitions file.~~ Done in 0.2 (2026-10-31). `ui` stays
   in `port/` (`port/ui/mod_ui.cpp`), bound as a table like the rest, since the interface is the platform's.
2. ~~Player position, world and game flow, then a debug mod (noclip, god mode,
   infinite MP, peaceful, speed, warp) in place of Verdite's debug menu.~~
   Done in 0.3 (2026-10-31): position, `kf.warp`, `kf.world`'s story flags,
   `kf.game`, `kf.play` and `mods/debug`. The automap's floor and seen cells
   are read-only in 0.7 (`kf.automap`); doors and chests are not reachable yet.
3. ~~Events and the per-save `save` table.~~ Done in 0.4 (2026-10-31): the
   events above and `save`. In 0.6 (2026-10-31): `on_damage` for poison and
   equipment drain, `on_drop`, and cancelling `on_item_pickup` and `on_shop`.
4. ~~Entities, items, equipment and magic, then rules.~~ Done in 0.5
   (2026-10-31): `kf.actors`, `kf.items`, `kf.equip`, `kf.magic`. Rules done in
   0.6 (2026-10-31): `kf.rules` and `mods/hardmode`.
5. ~~The generated raw layer.~~ Built in 0.9 (2026-11-01); its writes fuzzed
   clean the same day ([RAW_LAYER_PLAN.md](RAW_LAYER_PLAN.md), step 5).
6. ~~Asset overrides, audio, 3D drawing.~~ Done (2026-11-01): overrides in 0.10
   (`.TIM`, `.SEQ` and `.TMD`, [Replacing disc files](#replacing-disc-files)), `kf.audio`
   in 0.11, `kf.scene` and `ui.world_to_screen` in 0.12. Left for later: `.MIM` and
   `.DAT` replacement, high-resolution textures and PNG, audio files other than WAV,
   and lights in the world, which wait on dynamic lights in the renderer (Vulkan does
   not read the lights it is given today).
7. ~~Input actions: reading, pressing and blocking them. Reading done in 0.7
   (2026-10-31), with `kf.automap`, `kf.online`, the drawing calls,
   `kf.play.top_speed` and `kf.game.mouse` and `music_while_paused`, which
   the run and the map need to be mods.~~ Pressing and blocking done in 0.8
   (2026-11-01): `kf.action_hold`, `kf.action_press`, `kf.action_block`.
8. ~~Calling the game's functions: bindings generated from the same headers as
   the raw layer, each argument checked against its type and range.~~ Done: `kf.call`,
   126 functions in 0.13 (2026-11-01), 170 in 0.14 (2026-11-02) with functions
   that run frames and use a current object, its calls fuzzed clean
   ([CALL_LAYER_PLAN.md](CALL_LAYER_PLAN.md)). Left out: playing a cutscene during
   the world, which needs the world's sound and floor brought back after it.
9. ~~Hooking and replacing the game's functions: a mod's code before, after or
   in place of a game function. We compile the decomp, so the build can give
   each function a hook point; no patching at run time.~~ Done in 0.15 (2026-11-02):
   `kf.hook`, 270 hook points ([HOOK_LAYER_PLAN.md](HOOK_LAYER_PLAN.md)).
10. ~~Growing the game's tables for new content: more item ids than the disc's
    80, more monster kinds a floor, new floors, as patches that raise the
    capacities and keep the disc's rows where the game expects them.~~ Done in 0.16
    (2026-11-02): `kf.content`, 95 item ids, 32 kinds a floor, 16 floors
    ([CONTENT_LAYER_PLAN.md](CONTENT_LAYER_PLAN.md)). Left for later: items to equip,
    models of their own, and floors with people and signs.

11. ~~Mods reaching each other, from the table above.~~ Done in 0.17 (2026-11-02):
    `exports`, `mods.get`, `mod.raise` and `mods.on`, by copies ([Other mods](#other-mods)).

12. ~~Declare 1.0.~~ Done (2026-11-02): `mods/crypt` played the layers through, what it found is fixed, and the stable
    names are held ([Stability](#stability)). After 1.0, none of which breaks a mod: a way to make a floor other than
    copying the disc's, items to equip, models of an item's own, lights in the world, more kinds of file to replace, and
    gameplay mods in coop.

13. ~~Declare 1.1 (2026-11-04): a flying debug mod's needs. `kf.play.fly`,
    `kf.move_player`, `kf.world.standing_y`, invincibility over falls and drops,
    `kf.play.no_look_lead`, `kf.items.slot`, `kf.magic.selected` and `select`, and the ui's tabs, collapsing
    headers, scroll areas, text boxes and int boxes. The new names raise the minor version.~~

14. ~~Declare 1.2: `kf.language()`; the pictures the disc names without `.TIM`, and the opening's,
    ending's and banners' pictures inside their files, among the files a mod may replace. For mods
    that letter the game's text (the Text and Retranslation mods).~~

15. ~~Declare 2.0 (2026-11-28): the interface moved from Dear ImGui to RmlUi, so the `ui` widgets
    (`text`, `button`, `checkbox`, the sliders, `combo`, the text and int boxes, the headers, tabs,
    windows and scroll areas, `same_line`, `separator`, `spacing`, `tooltip`) and `on_settings` go.
    In their place a mod loads pages of its own (`ui.load`, `show`, `set_rml`...) and hears their
    presses as `on_ui_action`. The drawing calls stay, in the window's pixels. No mod for Verdite1
    used the widgets but the shipped debug mod, which was rewritten; a copy the game gave a player
    of an example written for 1.x is moved to `mods_removed/<name>-api1` and the new one copied.~~

### Open questions

- ~~How the raw layer is generated: libclang over the decomp's headers, or a
  listed subset.~~ Decided 2026-11-01: clang over the patched headers, with a
  short listed file of value ranges and aliases; everything is writable but
  raw pointers and the allocators ([RAW_LAYER_PLAN.md](RAW_LAYER_PLAN.md)).
- Asset formats. Decided 2026-11-01: a replaced file is in the disc's own format
  for now (`.TIM`, `.SEQ`, `.TMD`). Still open: PNG for textures, and how
  larger replacements sit in the Vulkan backend's texture layers (256x256 today).
- ~~Whether rules that run every update (regeneration) are worth an event per
  call, or are better as values a mod sets.~~ Decided 2026-10-31: values. KF1's
  rules are tables (regeneration is an interval on the equipment records), so a
  mod sets numbers and the game lays them over its own; damage stays an event.
