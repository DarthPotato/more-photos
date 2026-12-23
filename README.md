# More Photos

Keep up to **63 camera photos each for Lucia and Jason** in GTA VI story mode. Use the regular Camera and Gallery. Both characters have their own list. The limit can be lower if other saves have left extra files in the shared photo folder.

**0.4.0 beta** · [Download the zip](https://github.com/DarthPotato/more-photos/releases/tag/v0.4.0) · [Source](https://github.com/DarthPotato/more-photos)

## Install

1. Close the game. Make a copy of your launcher's data folder somewhere safe, including both `7952987A/saves` and `7952987A/storage`.
2. Use the Xbox Series 1.0.2.1 build on PC with [VISE 0.9.7](https://github.com/letilav0/VISE/releases/tag/v0.9.7), its matching profiles and the bundled ViceHook bridge. Standalone ViceHook lacks the per-save API. Start with an existing story save. Avoid other mods that change Gallery capacity.
3. Tell the mod where your saves are, unless your launcher already does. Find your launcher's data folder: the one that contains `7952987A`. For larp it's normally `%LOCALAPPDATA%\larp\data`. Open Command Prompt and run this with your own folder, then restart the launcher:

   ```
   setx LARP_DATA_DIR "%LOCALAPPDATA%\larp\data"
   ```

   It must be the folder your launcher really uses. With the wrong one, extra photos won't be saved.
4. Extract **MorePhotos.asi** into VISE's `plugins` folder. Keep only one copy. Restart the game and load your save.
5. Open Gallery → My Photos. Check that your pictures are there before taking more. Save the game after leaving Camera. On first use, try a fresh manual slot and reload it.

If you used the old 0.3 test version with more than 32 photos on one character, keep a separate backup and use a clean stock save for this beta. It does not import old mod formats or add unlisted files automatically.

## What was tested

On larp-more-better 0.8.1 with VISE 0.9.7, on a copy of a real save: 126 photos (63 each) in one save, all 63 of Lucia's loaded in the Gallery, a new photo taken and saved, a list of 125 back after a restart, and no photo overwritten at the limit. Not tested: deleting photos in the Gallery at the limit, Jason's Gallery with this version, and VODKA. That's why it's a beta.

## Storage and removal

On first supported startup the plugin copies saves and storage into `MorePhotos-backup-v1` under the data folder. It leaves that snapshot alone on later runs. Keep a separate recent backup too. Your pictures are files shared by several slots. Deleting one can affect older saves.

The ordinary save keeps up to 32 photos per person. VISE saves the full list of IDs with that slot. Keep both saves and storage together when moving to another PC. The file index can start evicting unlisted files at 255. Each photo needs two files, so the plugin stops early when the folder is crowded. Avoid accepting an overwrite prompt at capacity.

To uninstall, close the game and remove `MorePhotos.asi`. Only the stock subset will be visible. Saving without the plugin can lose the extra list. To undo a problem, close the game, move the current saves and storage to a safe place, and restore both folders from the same backup under `7952987A`. This rolls back progress to the backup date.

If the count is wrong or photos are missing, exit without saving and check `vise.log` for `[MorePhotos]`. A missing or stale list, mismatched files or unavailable storage can prevent capture. Do not hot reload. The plugin stays loaded until exit.

By DarthPotato, built with Claude (Anthropic's AI) and Codex (OpenAI).

## Build

Run `build.bat` from a Visual Studio 2022 x64 developer prompt. The output is `build/MorePhotos.asi`. To run the local tests, set `MOREPHOTOS_TEST_IMAGE` to your own matching executable and pass the path to a VISE v0.9.7 source checkout as the first argument to build.bat. The tests use selected routines from that image with simulated thumbnail decoding, script arrays and save provider.

The SDK folder includes ViceHook and VISE headers with their licenses. This is an independent mod, unaffiliated with Rockstar Games or Take-Two.
