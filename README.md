# More Photos

A [ViceHook](https://github.com/0x000NULL/vicehook) plugin for GTA VI story mode: each character can keep **64**
photos instead of 32.

**Status: test build (0.2).** Tested in game: with the game's two save checks raised, photos past 32 are saved.
Being tested: the third check (the maximum the scripts and the gallery compare with), so the game stops saying the
storage is full. Made for GTA VI 1.0.2.1 (Xbox Series build) on PC under larp and its forks (VODKA,
larp-more-better). Not affiliated with Rockstar Games or Take-Two.

## Install

Needs **ViceHook 0.10.1 or newer** in your layer's mods folder
([releases](https://github.com/0x000NULL/vicehook/releases); Kerosene and ViceMenu installs already have it).

- **Easiest:** download `more-photos-0.2.0.zip` from this repo's Releases, then run ViceHook's installer with it (from
  ViceHook 0.14's release zip, in a command prompt in its folder): `install.bat -Mod path\to\more-photos-0.2.0.zip`. It puts
  the plugin into every launcher's mods folder it finds. `install.bat -RemoveMod more-photos` takes it out again.
- **By hand:** open the zip and copy `asi\MorePhotos.asi` into your layer's mods folder, next to `ViceHook.dll`.

"More Photos: up to 64 photos per character" shows when it's on. Back up your photos first (your layer's
`data\<id>\storage` folder: the `GA4*` and `GA8*` files).

To remove it, delete `MorePhotos.asi`. Photos past 32 stay on disk; without the plugin the game won't take new ones
until a character is back under 32.

## How it works

The game keeps every saved photo in one list of 128 entries (both characters) and caps each character at 32 in
three places of its code. The plugin finds them by their bytes in the loaded game and raises them to 64 in memory
(2 x 64 = the list's 128); nothing on disk changes. If the bytes aren't the ones it knows (another game build), it
changes nothing. Details: [gta6-mod-research](https://github.com/DarthPotato/gta6-mod-research) (Photo limit).

## Build

`build.bat` (MSVC 2022 Build Tools, x64) builds `build\MorePhotos.asi` from `src\morephotos.cpp` against the ViceHook
SDK in `sdk\`.

## License

MIT (LICENSE). The ViceHook SDK in `sdk\` is MIT (`sdk/LICENSE-ViceHook`); its `natives.h` is adapted from the GTA VI
NativeDB (CC BY 4.0), see `sdk/NOTICE-ViceHook.md`.
