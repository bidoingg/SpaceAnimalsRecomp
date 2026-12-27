# Star Fox Extras

A mod for SpaceAnimalsRecomp and a worked example of the plugin API: hit markers and a few options that answer common
wishes about the game. Everything is set in **F1 > Mods > Options** (or on the start screen's MODS page) and takes
effect at once, except where noted. The start screen has no preview of the marker; the game's menu does.

| Option | What it does | At first |
|---|---|---|
| Hit marker | A mark on the reticle when one of your shots does damage: Arwing wings, lock-on corners or a classic X | on |
| Mark kills | A bigger orange mark with its own sound when an enemy goes down | on |
| Sound | The sound of a hit and of a kill: a plasma punch, a quick double tap or a shield hit, all low and short (made by the mod in `sons.h`: nothing comes from this or another game). In the game's menu, each plays when you pick it | plasma punch |
| Sound volume | How loud it is. 0: no sound | 60 % |
| Controller kick | A short rumble with each hit, stronger with a kill | medium |
| Rapid fire | Holding a button keeps firing for you: 5 or 7.5 times a second, or as fast as the game allows (8.5) | on ZR, as fast as the game allows |
| Moves on the right stick | Up: boost. Down: brake. Left: U-turn (in open areas). Right: somersault | on |
| Left stick curve | As in the game, precise, linear or lively | as in the game |
| Button icons | The buttons named in the game's texts look like those of the controller you hold: PlayStation, Xbox or Nintendo Switch, with your remapping. Or always one of the three, or the game's own icons whatever your mapping | match my controller |
| Mission timer | The game's own timer, hidden on the console. Next start | off |
| Black bars in cutscenes | Off: the cutscenes fill the height of the screen | on |
| Developers' hidden menu | The Eclipse Debug menu: press minus on the main menu (mission select, unlocks) or in the pause menu (cheats). It writes to your save: copy your save folder first | off |

The control options work only while you fly: menus and cutscenes get the controller as it is (a rapid fire button still
held when a menu opens does nothing until you let go). With the runtime's mouse controls on, the game takes other
controls from the first movement of the mouse until its window loses focus: rapid fire and the right stick's moves do nothing
meanwhile. Turn rapid fire off before an online match.

## Build and install

It needs a SpaceAnimalsRecomp with the "hud" extension (`recomp/runtime/plugin/sar_hud.h`), and update 1.2.0 of the
game. From the root of the repository:

```
gcc -std=c11 -O2 -Wall -Wextra -Wno-missing-field-initializers -shared -I recomp/runtime -o starfox-extras.dll tools/plugin/starfox-extras/starfox_extras.c
gcc -std=c11 -O2 -Wall -Wextra -Wno-missing-field-initializers -shared -fPIC -I recomp/runtime -o libstarfox-extras.so tools/plugin/starfox-extras/starfox_extras.c -lm
```

Put `mod.json` in `mods/starfox-extras/` and the library in `mods/starfox-extras/plugin/`, then turn the mod on in the
MODS page (or add `starfox-extras` to `mods =` in `recomp.ini`). No rebuild of the game is needed.

## How it works

The game's scripts are called through pointers, so `override_address` sees them without a `hooks.txt`:

- `shot_hit` of `global_mission_state`: the game counts a shot of the player's that hit. The mod runs the original, and
  shows the marker when the count went up.
- the per-frame update of `target_reticle`: the mod runs the original, then asks the engine where the far frame of the
  reticle is on screen. It also reads there whether the player is flying, with the game's own conditions: outside
  flight (menus, pause, loading, cutscenes) the controller is left alone.
- the HUD's hit counter reads `enemies_killed`: when it goes up, an enemy went down.

The button icons: the game only comes with those of the Switch. The mod draws the others itself when it starts (`icones.h`;
nothing comes from the game or from another maker's files), hands them to the game in place of pictures it never shows
on a PC (the buttons of a Nintendo 64 controller and of a single Joy-Con), then changes which picture each button name
leads to when the controller or its mapping changes. A button without an icon of its own (a paddle, Guide, the microphone
button) shows three dots. A GameCube controller or a single Joy-Con gets the Xbox letters, which don't all match. The
settings pages that show a whole Switch controller stay as they are.

The first instructions of each function are compared before anything is replaced: another build of the game loses the
option, never the game. `RECOMP_EXTRAS_LOG=1` writes hits, kills and the reticle's position to the log.

The hidden menu's "Hangar" button stays hidden: it loads a level that isn't in the game, and never ends.

The hidden menu comes from pull request 101 of SpaceAnimalsRecomp (Freddy Diaz), the option for the black bars from
DavidEscalante's fork for macOS; both GPL-3.0, like this mod.
