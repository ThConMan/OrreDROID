# OrreDROID

Pokémon Colosseum and Pokémon XD: Gale of Darkness on Android, with everything Orre Launcher adds on the PC. It's the Android version of [OrreiOS](https://github.com/ThConMan/OrreiOS): the same launcher pages, the same touch controls and the same saves, in an APK.

<p>
  <img src="images/launcher.png" width="24%" alt="The launcher's Play page">
  <img src="images/generations.png" width="24%" alt="Choosing which later generations to add">
  <img src="images/title.png" width="24%" alt="Colosseum's title screen with the touch controls">
  <img src="images/editor.png" width="24%" alt="The touch control editor">
</p>

## What's in it

- The real Orre Launcher pages: Play, Settings, Saves, Pokédex, the randomizer, and the extra Pokémon from generations 4 through 7.
- Touch controls you can rearrange however you like, including the size and place of the game screen. Upright and sideways each keep their own layout.
- Auto saves in slots of their own that never write over yours.
- MENU goes back to the launcher without quitting the game. Android's Back button pauses the game too.
- Controllers work. With one connected, or on a handheld with its own controls (AYN Thor and Odin, Retroid, AYANEO, Anbernic), the game starts without the touch controls. Touch the screen to bring them back.
- Your discs and saves can live on an SD card. Pick where in the launcher's Storage page, and OrreDROID moves them for you.
- 30, 60 or 120 fps, or Unlimited.
- On Qualcomm chips, a choice of graphics driver: your device's own, or Mesa's Turnip, which comes with the app. The AYN Thor and Odin 2 use Turnip on their own. The launcher's Driver page asks what is wrong and tries the next one, can download other Turnip versions that suit the chip, and can add your own from a zip file.

## What you need

- Android 13 or newer on a 64-bit ARM phone.
- Vulkan 1.1. Most phones from the last few years have it.
- Your own copy of the games as `.iso` files: Colosseum (USA, GC6E01) and XD (USA, GXXE01). No game files come with the app.
- About 1.4 GB of space for each game you import.

## Installing

1. Download the latest `OrreDROID-x.x.apk` from Releases.
2. Open it on your phone and allow installs from that app when Android asks.
3. Open OrreDROID, tap Play and pick your disc.

Updates install over the old version and keep your saves.

The Battle Revolution and Ultra Sun models can't be made on a phone. Make them with Orre Launcher on a PC from your own games, then import them in the app. [How to add the 3D models](docs/MODELS.md) shows each step.

If your phone can't load the launcher, OrreDROID opens a plain one instead, with Play, Replace disc image and Export game log for each game. The games themselves are the same.

## If something breaks

Use Export game log in the launcher and attach the file to an issue, with what you were doing when it happened.

## Good to know

- OrreDROID is new. If something doesn't work on your phone, an issue with the game log helps a lot.
- If you move your games to an SD card, keep the card in. Without it, OrreDROID waits for you to put it back (or lets you switch to phone storage).
- Unlimited frame rate makes the phone warm and drains the battery faster.
- Uninstalling the app deletes your saves.

## Building it yourself

This repository is OrreDROID's full source: the game port, the renderer, the launcher's phone side and the Android app. The Android build steps are in [android/README.md](android/README.md). The PC port it grew from is described in [docs/PC-PORT.md](docs/PC-PORT.md), and the notes for working on the game code are in [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

No game code or data is in here. The build uses the [pkmn-colosseum](https://github.com/dougchansan/pkmn-colosseum) decompilation, and the app reads everything else from your own discs.

## License

MIT (see [LICENSE](LICENSE)). Folders with a license file of their own keep that license instead: ext/mgba (MPL 2.0), ext/inter (SIL Open Font License), ext/dolphin_sdk (CC0), ext/port_headers (MIT) and ext/adrenotools (BSD 2-Clause) and tools/pbr2pkx (GPL 3.0). The APK also carries Mesa's Turnip driver (MIT), in the [build by K11MCH1](https://github.com/K11MCH1/AdrenoToolsDrivers); its notice is in [android/licenses](android/licenses). No game code or data is included.

## Credits

The games' PC port and Orre Launcher are by the [Orre Launcher](https://github.com/chasem-dev/orre-launcher) developers: chasem-dev, Chrestopher, ikevik, Count-Sheep and everyone else in the history. OrreDROID is built on their work and on OrreiOS, and its source is published at their developer's request.

**Thanks to jorenmartijn**, whose Orre Bug Tracker inspired the log search and statuses we use to sort through your bug reports.

Not affiliated with Nintendo, Game Freak, Creatures or The Pokémon Company.
