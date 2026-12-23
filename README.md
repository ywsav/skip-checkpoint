<p align="center"><img src="docs/banner.png" alt="Skip Checkpoint: skip a part of a GTA VI mission from the pause menu" width="100%"></p>

# Skip Checkpoint

**Stuck on a part of a mission? Pause, pick Skip Checkpoint, keep playing.** GTA VI only offers its own skip after you fail the same part several times. This puts it in the pause menu.

💬 Join my Discord: https://discord.gg/Pkmt8JjHfd

> [!WARNING]
> **Beta.** Keep a manual save in a separate slot before you skip anything. See [what has been tested](#what-has-been-tested).

## What it does

- Adds a **Skip Checkpoint** button to the pause menu
- Uses **the game's own skip**, the same request the game's menus send, so the game moves you on by itself
- Asks you to pick it **twice**, so a slip does nothing
- Won't fire during cutscenes, fades, character switches or when you're dead, and only sends **one skip at a time**
- Sleeps until you use it: no scanning, and one quick check a frame while you play
- Changes **no game files and no game code**

## Install

1. Get `SkipCheckpoint.zip` from [Releases](../../releases).
2. Close the game and put `SkipCheckpoint.asi` and `SkipCheckpoint.ini` in your loader's folder:

| Your mod loader | Folder |
|---|---|
| **VISE** 0.5 or newer | `plugins`, next to your runner's `.exe` |
| **ViceHook** 0.28.1 or newer, without VISE | the `mods` folder ViceHook loads from |

3. Start the game. The log (`vise.log` or `ViceHook.log`) says `[SkipCheckpoint] 0.2.1 loaded`.

Got both loaders? Use the VISE folder. If the file ends up in both, the second copy turns itself off.

## Use

1. Pause during a mission.
2. Pick **Skip Checkpoint**, then pick it again within 8 seconds.
3. The menu closes and the game moves to the next part.

**On ViceHook** the first pick opens a small page. Go back, pick the button once more, then close the menu if it doesn't close by itself.

With an older VISE, or a full pause menu, the button can be under **VISE Plugins**.

## Settings

In `SkipCheckpoint.ini`, read when the game starts:

| Setting | Default | |
|---|---|---|
| `Confirm` | `1` | `0` skips on the first pick |
| `Hotkey` | empty | A key that does the same as the button, for example `F6` |

## Which runners work

The mod talks to the mod loader, not to the runner. VODKA, LARP, VIctory and their forks all start the same game build, **1.0.2.1**, so it's made to work on any of them that runs VISE or ViceHook. On any other game build it turns itself off and says so in the log.

### What has been tested

| | |
|---|---|
| Simulated game with current VISE, old VISE, ViceHook, and no pause rows | Passes, on every change |
| In the real game: VODKA with VISE 0.9.8 | **Works.** Four skips in a row in one mission (0.2.0, December 23, 2026) |
| In the real game: other runners, and ViceHook without VISE | Not confirmed yet |

Tried it? [Open an issue](../../issues) with your runner, your loader and the mission, working or not.

## Good to know

- Skipping past the **last** part of a mission is untested. Don't try it on a save you care about.
- A skipped part can leave you with a different car or outfit than if you had played it.
- Skipping an objective can cost you anything you would have picked up there.
- Offline story mode only.

## Remove

Close the game and delete `SkipCheckpoint.asi` and `SkipCheckpoint.ini`.

## Credits

- [Mission & Moments Replay](https://github.com/bwcon/vice-mission-replay) by bwcon worked out how a mission takes the skip request and where it reports its current part
- [VISE](https://github.com/letilav0/VISE) by letilav0 (MIT): the plugin interface, and how the pause menu is read and closed
- [ViceHook](https://github.com/0x000NULL/vicehook) (MIT): runs this on setups without VISE

## Build it yourself

```sh
pip install ziglang
./build.sh
```

Runs the tests and writes `dist/SkipCheckpoint.zip`. Needs Linux (or WSL), Python 3 and g++.

## Licence

> [!IMPORTANT]
> **Copyright (c) 2026 ywsav. All rights reserved.** The source code is public to read, but it is not under an open-source licence. The releases are free to download and use.

| You may | Not without written permission |
|---|---|
| Download it here and play with it for free | Re-upload, mirror or share it |
| Change its settings, read and build the code | Publish a changed, ported or renamed version |
| Show it in videos, streams and screenshots | Put it in another mod, pack or menu, or copy its code |

Full terms: [LICENSE](LICENSE). Parts from other projects keep their own licences: [THIRD_PARTY.txt](THIRD_PARTY.txt). To ask for permission, [open an issue](../../issues).

A fan project, not connected to or endorsed by Rockstar Games or Take-Two. It contains no game files.
