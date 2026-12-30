# Final Fantasy V for 3DS

> **Version 1.0.** Final Fantasy V (Super Famicom, with the RPGe English translation) running natively on New 3DS / New 2DS XL. Not an emulator: the game's 65816 code is recompiled to C and runs on a small SNES runtime made for the 3DS.

![cover](images/cover.png)

## Support

Donations are very much appreciated, but never required: ☕ [ko-fi.com/mercuryuwu](https://ko-fi.com/mercuryuwu)

## Download

- [Download 1.0 from Releases](../../releases/latest) (`.cia` for FBI and `.3dsx` for the Homebrew Launcher), or [directly from this repo](downloads/FinalFantasyV-3DS-v1.0.zip).

**No game is included.** You need your own Final Fantasy V ROM, dumped from your own cartridge and patched with the RPGe English translation 1.1. Please don't ask for ROMs or post them in issues.

## Install
Your New 3DS / New 2DS XL needs custom firmware (Luma3DS).
1. Install `FinalFantasyV.cia` with FBI, or start `FinalFantasyV.3dsx` from the Homebrew Launcher.
2. Put your ROM (.sfc/.smc, any name) in `/3ds/FinalFantasyV/` (or `/roms/snes/`). It must be the English RPGe 1.1 version (2.5 MB, CRC32 `17444605`); the plain Japanese ROM is not accepted.

## The bottom screen
- **Map:** where you are, with the party beside it: faces, level, HP, MP and status. In battles it shows the enemies and their HP. Tap the map to zoom.
- **Where to go:** the next step for the whole story, with one small red dot on the person, place or way out. You are the white dot. When the guide is not sure it shows only the text.
- **Items:** everything you carry.
- **Save:** save and load in 3 slots, and the screen size (Original / 4:3 / Full).
- **Speed:** 1x, 2x or 4x.

**START skips dialogue** while people talk. It never answers a question for you.

## Controls

The buttons are the same as on the Super Nintendo. The Circle Pad works like the D-Pad.

| 3DS | Does |
|---|---|
| D-Pad / Circle Pad | Walk, move the cursor |
| A / B / X / Y / L / R | The same buttons as on the SNES |
| START | START; skips dialogue while people talk |
| SELECT | SELECT |
| Touch screen | Map, items, save states, screen size, speed |

## In this version
- The guide shows just one small red dot on the map; the box below says what to do there.
- The map appears at once and the dot right after it; the guide no longer holds up the map.
- Wrong ways fixed: a test player that follows only the guide went through the story from the start to the last area. It cannot lose battles and leaves out side quests, so please report anything that points the wrong way.
- Cleaner maps: only the place you are in, larger, with water, sky and roofs drawn as in the game.

## Source code

The code and build notes are in [`source/`](source/) (see `BUILD.txt` there). No game code or data is included: the build recompiles your own ROM.

## Report a bug

Open a [bug report](../../issues/new?template=bug_report.yml) with your 3DS model, the app version and the log file `/3ds/FinalFantasyV/log.txt` or a photo of the screen.

## More 3DS ports

- [Harvest Moon 64 (N64)](https://github.com/MercuryUwU/harvest-moon-64-3ds)
- [40 Winks (N64)](https://github.com/MercuryUwU/40-winks-3ds)
- [AeroGauge (N64)](https://github.com/MercuryUwU/aerogauge-3ds)
- [The New Tetris (N64)](https://github.com/MercuryUwU/the-new-tetris-3ds)
- [GoldenEye 007 (N64)](https://github.com/MercuryUwU/goldeneye-007-3ds)
- [Beetle Adventure Racing! (N64)](https://github.com/MercuryUwU/beetle-adventure-racing-3ds)
- [Ogre Battle 64: Person of Lordly Caliber (N64)](https://github.com/MercuryUwU/ogre-battle-64-3ds)
- [Quest 64 (N64)](https://github.com/MercuryUwU/quest-64-3ds)
- [Blast Corps (N64)](https://github.com/MercuryUwU/blast-corps-3ds)
- [Hybrid Heaven (N64)](https://github.com/MercuryUwU/hybrid-heaven-3ds)
- [Chase H.Q. II (Genesis)](https://github.com/MercuryUwU/chase-hq-2-3ds)
- [007 The World Is Not Enough (N64)](https://github.com/MercuryUwU/007-the-world-is-not-enough-3ds)
- [1080 Snowboarding (N64)](https://github.com/MercuryUwU/1080-snowboarding-3ds)
- [Super Robot Taisen 64 (N64)](https://github.com/MercuryUwU/super-robot-taisen-64-3ds)
- [Final Fantasy (NES)](https://github.com/MercuryUwU/final-fantasy-3ds)
- **Final Fantasy V (SNES)** ⬅ this repo
- [Sonic The Hedgehog (Genesis)](https://github.com/MercuryUwU/sonic-the-hedgehog-3ds)
- [Sonic The Hedgehog 2 (Genesis)](https://github.com/MercuryUwU/sonic-the-hedgehog-2-3ds)
- [Digimon Rumble Arena (PS1)](https://github.com/MercuryUwU/digimon-rumble-arena-3ds)

## Credits and licenses

- 3DS port and testing: [MercuryUwU](https://github.com/MercuryUwU)
- English translation: RPGe (not included)
- [LakeSnes](https://github.com/angelo-wf/LakeSnes) sound and reference picture code by angelo-wf (MIT)
- OpenDSP by Cellenseres (BSD-2)
- DejaVu Sans Bold font (Bitstream Vera license)
- [devkitPro](https://github.com/devkitPro), libctru, citro2d and citro3d
- Icon and banner: made from the cover of the original 1992 release

This project is MIT (see LICENSE); third-party parts keep their own licenses.

Final Fantasy is a trademark of its owners. This is a free fan project, not made, approved or supported by Nintendo, Square Enix or RPGe. **No ROMs or game files are included or shared here.**
