# Quicksilver for PengVIn (a port of QuicksilverVI)

**This is a port, not our own mod.** The mod is **[QuicksilverVI](https://github.com/ApolloVulpez/QuicksilverVI) by ApolloVulpez**, version 0.3.0. The slow motion, the speed, the knockback and the effects are all their work. All credit goes to them, and the port is published with their permission. If you like the mod, support the author: **[ApolloVulpez on Ko-fi](https://ko-fi.com/apollovulpez)**.

The world slows down to 5 %, you keep moving. This port makes it run on Linux with [PengVIn](https://git.gtahub.st/pengvin-community).

- Original mod: https://github.com/ApolloVulpez/QuicksilverVI
- Original releases: https://github.com/ApolloVulpez/QuicksilverVI/releases

## Install

**With one click:** in PengVIn open **Mods → Browse → Sources**, paste `github.com/SilentProvider244/quicksilver-pengvin`, press **Add**, then **Install** the mod. PengVIn gets VISE too if it is missing. For all our mods at once use `github.com/SilentProvider244/pengvin-mods` instead (one of the two links is enough). If you unpacked the zip by hand before, remove that mod first.

**By hand:**

1. You need PengVIn 0.3.3 or newer. Install VISE from the mod list in PengVIn.
2. Download the zip from [Releases](https://github.com/SilentProvider244/quicksilver-pengvin/releases/latest) and unpack it into PengVIn's `mods` folder.
3. Switch **Quicksilver** on.

## Controls

| | Keyboard | Controller |
|---|---|---|
| Slow motion on / off | B | A + D-pad left |
| Faster / slower (you) | Numpad 3 / 1 | D-pad right / left |
| Normal speed (you) | Numpad 0 | D-pad down |
| Abilities on / off | Numpad 5 | R3 |
| World faster / slower | Numpad 9 / 7 | View + D-pad right / left |
| Run, tap to sprint | Shift | A / L3 |
| Jump | Space | X |

The keys are shown on screen when slow motion starts. Your speed and the abilities can only be changed while slow motion is on. The default keys differ from the original, because PengVIn uses some of those itself. All keys except run and jump can be changed in PengVIn's mod settings.

## Settings

Mass, electric trail, knockback, punches that throw cars and people, running on water, the speed display and the key overview. **Police react to Quicksilver** is on by default, as in the original; off means no wanted level while slow motion is on. The settings replace `quicksilver.ini`. English and German, following the game's language.

## What the port changes

`quicksilver.asi` is the author's file, unchanged. `libquicksilver.so` loads it, stands in for the Windows functions it needs, writes its changes to the game through PengVIn, and draws the speed display and the key overview in PengVIn's overlay. It also works together with our port of [Iron Man v2](https://github.com/SilentProvider244/iron-man-pengvin). After a crash the mod stays off for one start.

Please report problems with the port [here](https://github.com/SilentProvider244/quicksilver-pengvin/issues), not to the author of the mod.

## Credits and licence

- **ApolloVulpez**: QuicksilverVI, the whole mod. All rights reserved, see `LICENSE-Quicksilver.txt`.
- VISE (letilav0), MIT: `LICENSE-VISE.txt`.
- The port layer in `src/` is MIT, see `LICENSE`. The mod file itself is only in the release zip. `./build.sh PATH/TO/quicksilver` builds the library into an unpacked release.
