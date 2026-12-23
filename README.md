# More Photos

Up to **63 photos each for Lucia and Jason** in GTA VI story mode, in the game's own Gallery. The normal limit is 32. No extra app: use the phone's Camera and Gallery as always. The limit can be lower if other saves left many files in the shared photo folder.

**0.4.2 beta** · [Published releases](https://github.com/DarthPotato/more-photos/releases) · [Source](https://github.com/DarthPotato/more-photos)

**When Gallery is full, the camera stops saving new shots.** If the game offers to overwrite a photo, back out. To make room, delete a picture yourself in Gallery. Other saves share those files, so deleting a photo can remove it from older saves too.

## Changes in 0.4.2

- Loading an older save now skips pictures whose two files are both gone. Other pictures keep their order. The saved list stays intact until you take or delete a photo. If you expected a picture to be there, exit before making edits and check your backups.
- If a picture is incomplete or unreadable on load, the plugin blocks capture. If a new picture stays incomplete for 20 seconds, capture pauses and you get a warning. If the files arrive late, capture can resume.
- New Game can start an empty Gallery without resetting other mods' save data. The plugin also displays setup and restart warnings in game.

## Install

You need [VISE 0.9.7 or 0.9.8](https://github.com/letilav0/VISE/releases) and GTA VI 1.0.2.1. With ViceHook alone the mod does nothing. It's a beta, so copy your saves first: the folder that contains `7952987A` (normally `%LOCALAPPDATA%\larp\data`).

**With ViceMenu:**

1. Put `more-photos-0.4.2.zip` in your Downloads folder and leave it zipped.
2. In the game, open **ViceMenu > Mods > Install from a zip** and pick it.
3. Close the game completely and start it again. The mod can't switch on while a save is loaded.

**By hand:** close the game, open the zip and copy `asi\MorePhotos.asi` into VISE's `plugins` folder.

Then load your save and check that your photos are in the Gallery before you take new ones. If the count is wrong, quit without saving.

Don't reload your mods while playing (Scroll Lock, or installing another mod from the menu). If you did, restart the game before you take photos.

## If it doesn't switch on

The mod finds your data folder by itself, in the same places the launchers look. If your launcher keeps it somewhere else, tell the mod: open Command Prompt, run `setx LARP_DATA_DIR "D:\your\data"` with your folder, and restart the launcher. `vise.log` has a `[MorePhotos]` line that says what happened.

If you used the old 0.3 test version with more than 32 photos on one character, use a normal save for this beta. It doesn't read the old format.

## Testing

On Vodka 0.9.2 with VISE 0.9.8, the mod restored all 93 photos from a 0.4.1 save. Lucia's Gallery loaded all 50 thumbnails. New Game wrote an empty list to the autosave and left all 186 original photo files unchanged. The first new photo after a reset passed an offline save and reload test. That step still needs an in-game restart test.

In the recovery test on LMB, two missing photos left Jason with 41 visible pictures. All 41 thumbnails loaded. The last picture opened, and a new shot brought the count to 42 after restarting. Starting New Game from a save with 92 photos produced an empty, writable list and left all 184 original files unchanged. The offline tests also cover New Game, delayed files, unrelated mod data and incomplete pairs.

Earlier 0.4 builds were tested on the following setups.

- larp-more-better 0.8.1 with VISE 0.9.7, on a copy of a real save: 63 photos each in one save, all 63 of Lucia's loaded in the Gallery, a new photo taken and saved, the longer list back after a restart, and three capture attempts at capacity with all 252 photo files unchanged.
- VODKA 0.9.0 with VISE 0.9.7: installed from ViceMenu, data folder found by itself, 126 photos back from the save and all 63 loaded in the Gallery.
- Not tested: deleting photos in the Gallery at the limit, and Jason's full Gallery with this version.

## Storage and removal

On first supported startup the plugin copies saves and storage into `MorePhotos-backup-v1` under the data folder. It leaves that snapshot alone on later runs. Keep a separate recent backup too. Your pictures are files shared by several slots. Deleting one can affect older saves.

The ordinary save keeps up to 32 photos per person. VISE saves the full list of IDs with that slot. Keep both saves and storage together when moving to another PC. The file index can start evicting unlisted files at 255. Each photo needs two files, so the plugin stops early when the folder is crowded.

To uninstall, close the game and remove `MorePhotos.asi`. Only the stock subset will be visible. Saving without the plugin can lose the extra list. To undo a problem, close the game, move the current saves and storage to a safe place, and restore both folders from the same backup under `7952987A`. This rolls back progress to the backup date.

If the count is wrong or photos are missing, exit without saving and check `vise.log` for `[MorePhotos]`. A missing or stale list, mismatched files or unavailable storage can prevent capture. Do not hot reload. The plugin stays loaded until exit.

By DarthPotato and Claude.

## Build

Run `build.bat` from a Visual Studio 2022 x64 developer prompt. The output is `build/MorePhotos.asi`. To run the local tests, set `MOREPHOTOS_TEST_IMAGE` to your own matching executable and pass the path to a VISE v0.9.7 source checkout as the first argument to build.bat. The tests use selected routines from that image with simulated thumbnail decoding, script arrays and save provider.

The SDK folder includes ViceHook and VISE headers with their licenses. This is an independent mod, unaffiliated with Rockstar Games or Take-Two.
