# Changelog

## More Photos 0.4.2 beta

- Starting a new game now gives you an empty Gallery without clearing other mods' save data.
- If a photo is missing from an older save, the rest of the Gallery still loads in order.
- If only part of a photo is missing, the mod pauses capture and warns you. A new shot gets 20 seconds to finish saving before the warning appears.
- Added in-game warnings for setup problems and when a restart is needed.

**Updating from 0.4.1** is the same as installing. Back up saves and storage together. Install the ZIP with ViceMenu and restart the game, or close the game and replace MorePhotos.asi in the plugins folder. Check your Gallery before taking new shots. If the count looks wrong, exit without saving and check your backup.

Requires GTA VI 1.0.2.1 and VISE 0.9.7 or 0.9.8. The limit stays at up to 63 photos per character. At capacity, back out of any overwrite prompt and delete a photo manually to make room. Other saves share those files.

### Testing

On Vodka 0.9.2 with VISE 0.9.8, the mod restored all 93 photos from a 0.4.1 save. Lucia's Gallery loaded all 50 thumbnails. New Game wrote an empty list to the autosave and left all 186 original photo files unchanged. The first new photo after a reset passed an offline save and reload test. That step still needs an in-game restart test.
