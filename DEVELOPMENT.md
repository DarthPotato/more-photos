# Developing More Photos

A plugin (`MorePhotos.asi`) that lets the game's own camera and Gallery hold up to 63 photos per character instead of 32. The game's save still
gets at most 32 each; the full list of photo IDs goes into VISE's per-save data. For players: [README](README.md), [CHANGELOG](CHANGELOG.md).

State: 0.4.2 beta, for game build 1.0.2.1 only, with VISE 0.9.7 or 0.9.8. What was never tested is under "Known limits".

## Source map

| File | Job |
| --- | --- |
| `src/morephotos.cpp` | Start-up checks, the patch list (`prepare`), writing it (`commit`), thumbnail slots, load batches, limits, delete guard, log loop |
| `src/expanded.inl` | The bigger photo list, replaced import/export/clear/remove, VISE data, checks on load, New Game, camera texts, warnings |
| `src/overflow.h` | The stored format (`Payload`) and its reduction to the game's 32 per character (`project`) |
| `src/profile.inl` | Finds the data folder, makes the one-time backup |
| `src/test.inl` | Offline tests, compiled in with `TEST_GALLERY` instead of `DllMain` |
| `sdk/` | ViceHook and VISE headers, `ViceHook.lib`, licences |

The three `.inl`/`.h` parts are included into `morephotos.cpp`. It is one compile unit.

## How the game stores photos

Addresses are offsets from the program's base (`0x140000000` in a disassembler).

- The live list is at `0x78CCE70`: 128 rows of `{u32 id, u32 tag}`, row count at `0x78CDB80`, shared by both characters. **One photo is two rows**: tag
  `0x800+c` (square) and `0x400+c` (wide), `c` = `0x11` Jason, `0x12` Lucia. So 64 photos, 32 each. New photos go in front.
- On disk, each photo is two files in `storage`: `GA8<c>_<id>` (213,724 bytes) and `GA4<c>_<id>` (318,580 bytes). All save slots share them.
- The game indexes those files (count at `0x78CDB84`). From 255 files it looks for unlisted ones to delete.
- The story save holds the 128 rows in JSAV entry `0x996EC08E`. In memory that block is the rows plus a length (`SaveBlock`, `0x404` bytes).
- Thumbnails use 32 slots of 12 bytes at `0x78CE560`. A load job decodes at most 32 rows.
- Photo work is queued. The queue count is at `0x78CF0E8`. The plugin compares or rebuilds its list only while that is 0.

More on this: [gta6-mod-research](https://github.com/DarthPotato/gta6-mod-research), "Photo limit".

## What the plugin changes

There is no pattern search. All offsets are fixed for one build. `prepare` compares the original bytes at **every** place first; if one differs, nothing
is written and the mod stays off. `commit` then makes the pages writable, writes, and restores their protection.

| Offset | Change |
| --- | --- |
| `0x2885C30`, `0x2885C90` | Import and export of the save block: `importPhotos`, `exportPhotos` |
| `0x2895F60`, `0x28BE6D0` | Remove one row, clear the list: `removeRow`, `clearPhotos` |
| 15 places in `expandPlan` | Point at our list (`cache->photos`, 252 rows) instead of the game's 128 |
| `0x28BD959`, `0x2893B8F` | "List full" and insert checks, raised to 252 rows |
| `0x28C0AE8`, `0x28BD986`, `0x28C0D67` | The 32s in capture, free-slot search and the Gallery's list, raised to 63 |
| `0x2898DD0`, `0x28BE910`, `0x28BF280`, `0x58207F0` | Four loops unrolled for 32 slots (find, clear keys, release, reset), replaced by real loops |
| 7 places in `prepare`, `0x28BF659` | Point at our 126 slots, and search that many |
| `0x28BDECB`, `0x28BDF6C` | Load requests use our own array. The game's holds 32 and would overflow |
| `0x28BEC70` | Load job: `loadBatch` feeds the original decoder 32 rows at a time and waits for each |
| `0x3C0B9FE` | The maximum the scripts see: `capacity` |
| `0x28C0ADA` | Count used when a photo is taken: `captureCount`. Returns 63 to refuse |
| `0x3C1188E` | Delete call: `guardedErase` |
| `0x3C2EBA8` | Gallery list request: `readList`, which also notes that the Gallery is open |

**Why these numbers.** 63 each is 126 photos, 252 files, below the 255 where the game deletes. The slot count must fit a signed byte (127 at most) and the
insert check compares one byte, so rows must stay below 256. `limit()` also counts files that belong to other saves, so the real limit can be lower.

**Why it guards deletes.** At its limit the camera offers to overwrite, and that delete can run *before* the new photo is saved. At capacity the plugin
refuses deletes unless a loaded Gallery list is open. This is a guess from list requests and releases, not a real "Gallery is open" flag.

**Memory.** `Cache` is allocated within 2 GB below the game, because the patches use 32-bit distances. The plugin pins itself and never unloads, since the
game keeps pointers into it.

## Saving and loading

The stored name is `morephotos.gallery.v1`: a `Payload` with version 1, a count, and 126 pairs of ID and character. It is always 1016 bytes
(VISE allows 4096). It never holds pictures.

`phase` in the log: 0 waiting, 1 imported, 2 active, 3 fault.

1. **Load.** The game calls `importPhotos`: the 32-each list goes in, capture off. On a script tick `syncPhotos` gets the VISE data and checks that
   its first 32 each are exactly what this save holds. Only then does the full list go in.
   A save without VISE data keeps the game's own list.
2. **Missing files on load.** Both files gone, in a save with VISE data: that photo is skipped, and the stored list stays as it was until the next edit. One file
   missing or the wrong size: fault, capture off.
3. **New photo or delete.** When both files are complete, `setBlob` stores the full list first, then the matching 32-each block becomes `committed`.
   `exportPhotos` only ever writes `committed`, so an autosave can't catch half a photo. After 20 seconds without the files, capture stops
   with a warning, and resumes if they arrive.
4. **New Game from the pause menu** clears the list but loads no save. `startEmpty` waits until the list is empty, no photo work is queued and a playable
   character has been there for 3 seconds. Then it empties **only our own data**, and only if that is the list we cleared. It never calls VISE's
   reset, which would wipe other mods' data.

**Threads.** The replaced functions run on the game's threads, the rest on ViceHook's script thread. `stateLock` guards `session`. The game's own insert
function doesn't take it, so all code must cope with half a photo.

## Files and settings

There are no settings. `findRoot` uses `LARP_DATA_DIR` if set (a full path with a drive letter). Otherwise it looks at `data` beside the program and `%LOCALAPPDATA%\larp\data`, and exactly one must be in
use: the launcher holds its `7952987A\crashes.log` open. None or both: the mod stays off.

The first start copies `saves` and `storage` to `MorePhotos-backup-v1` in the data folder and ends with `complete.txt`. It is made as `MorePhotos-partial-*` and
renamed when complete. A failed try leaves that partial folder behind, and the mod stays off. Links and paths over 260 characters make it fail.

## Build

`build.bat` with Visual Studio 2022 C++ tools (x64). It uses `cl` from a developer prompt, or the Build Tools in their default folder. Output:
`build\MorePhotos.asi`. It uses the static runtime (`/MT`), so it needs only Windows and `ViceHook.dll`.

## Offline tests

Set `MOREPHOTOS_TEST_IMAGE` to your own 1.0.2.1 game program, then run `build.bat <VISE v0.9.7 source folder>`. It builds and runs `test.exe`. The test reads a few
pages of that file into memory, applies the real patch list, and runs the game's own list routines on made-up photos. VISE's real `save_blob.cpp` is linked in.
Decoder, script arrays and storage are stand-ins, so it says nothing about graphics, timing or the camera.

The checks are plain `assert`s, so never build the tests with `NDEBUG`.

It covers wrong game bytes, save and reload, Gallery order, 252 to 255 files, capture and delete past row 128, missing files, wrong or cut-off data, 63 + 63, the
20-second wait and New Game. Every line must say `PASS`.

- `test.exe --verify <payload>` checks a real list against the files in a data folder. It also makes the backup described above, so set `LARP_DATA_DIR` to
  a **copy** first. `--verify-missing` expects exactly two missing photos.
- If you patch a new code page, add it to the page list in `fixture()`.

## In-game checklist before a release

Use a copy of the whole data folder (`saves` **and** `storage`). Hash the photo files before and after.

- [ ] Log: `active`, then `phase=2 ... writable=1` with the right `savedPairs`. Try both VISE versions named in the README
- [ ] Gallery above 32: every thumbnail loads, the order is right, the last photo opens. Do it as Lucia **and** as Jason
- [ ] Take a photo, wait for the autosave, restart the game: it is still first, and all older files are unchanged
- [ ] At 63: the camera refuses. Back out of the overwrite prompt: no file changed
- [ ] Delete a photo in the Gallery, below the limit and at it. Save and restart
- [ ] New Game from the pause menu: empty list, take a photo, save, restart. Then load the old save: all its photos are back
- [ ] Remove one file of a pair in the copy: capture stays off and a warning shows. Remove both: the rest loads
- [ ] Install through ViceMenu while a save with photos is loaded: "restart the game" shows, and nothing is patched

## Launchers and script hosts

- **VISE is required.** It loads the plugin through its ViceHook bridge and has the per-save data and text calls. Plain ViceHook: the mod says so and stays off.
- The package's `vicemod.json` names only ViceHook (0.10.1) as needed, so an installer won't catch a missing VISE.
- ViceHook's own installer skips launchers that have VISE (seen with 0.30). Use ViceMenu, or copy the `.asi` to VISE's `plugins` folder.
- After an install from the menu the game must be restarted. Hot reload isn't supported.
- VISE needs its own profile files for 1.0.2.1 in its folder. A hand-made test copy without them doesn't get the photo list.
- In VODKA, a new mod profile starts with every mod off.
- A plugin that swaps the photo list at save load has no effect beside this one: More Photos replaces the function behind it.
- There is no Kerosene or ViceMenu page. Tested on larp-more-better 0.8.1 and VODKA 0.9.0 and 0.9.2; the README says what was seen on which.

**Performance:** never measured for this plugin. The loop runs every frame, and also compares the lists and goes through 126 slots. It calls no natives by ID.

## Known limits and never tested

- Deleting in the Gallery at the limit, Jason's full Gallery, and a restart after the first photo of a New Game.
- The first backup runs inside `DllMain`. A big or slow `storage` folder can hold up the start of the game.
- Only the presence of `vise_core.dll` is checked before patching. With a VISE too old for per-save data, the patches go in and capture stays blocked.
- The camera label and the "storage full" text are replaced in English for every language.
- Without the plugin the game knows 32 each. Saving then can drop the longer list. The files stay until the game's own clean-up.
- A failed VISE write, or a save that lands between the two steps, could leave the two lists different. The next load then refuses the long list.
- The "restart the game" check looks for listed photos or queued photo work. By the code, a loaded save without any photos gets past it.

## Traps

- **Raising the checks alone isn't enough.** 0.1 to 0.3 did that: photos were saved, but the Gallery showed 32. Without the bigger slot table, the batches
  and the separate request array, a longer list overruns the game's buffers.
- Never open a save with more than 32 rows per character in the normal block in an unmodded game. `project` exists to prevent that.
- Don't change `overflow::Max` or `Payload` under the same name. The size check would refuse every existing list. Use a new name and read the old one.
- Copying saves without `storage` (or the other way round) loses photos.
- The list can change while you check files. Look at the queue, the row count and the rows again right before writing, as `syncPhotos` does.
- The "restart the game" and "existing Gallery hook" checks in `DllMain` are what stops a second copy or a late load. Keep them first.

## Release

1. Set the version in `src/morephotos.cpp` (first line **and** the "active" log line), `README.md` (heading, zip name, tests) and `CHANGELOG.md`.
2. Build, run the offline tests, go through the checklist with the packaged `.asi`.
3. Package with the maintainer's packaging script. It refuses a plugin with private paths in it and writes `vicemod.json` and a `.sha256`. By hand:
   `more-photos-X.Y.Z.zip` with only `vicemod.json` (id `more-photos`, version, game build, needed ViceHook) and `asi/MorePhotos.asi`.
4. Unpack the zip and compare the `.asi` with your build. Tag `vX.Y.Z`. It has been a prerelease so far.

Never commit or ship saves, photos, stored lists or any part of the game program.

New game build: every offset, the time stamp in `DllMain` (1794606036) and in `test.inl`, and the page list must be redone.
The research page above has byte patterns for the first checks.

## Ideas dropped, and why

- **Albums, swapping sets of 32 in and out:** worked in tests. Not needed now that the real Gallery holds more.
- **120 photos shared by both characters:** an earlier test build with its own data name. Releases have 63 each.
- **More than 63 each:** 252 files is already next to the 255 mark, and the slot count would no longer fit its byte.
- **A longer list in the game's own save block:** an unmodded game could then load more rows than its buffers hold.
