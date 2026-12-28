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
| Target lock | Locks on to the enemy nearest the reticle, and your shots go to it. Orange mark: your lasers reach it; yellow: not yet (too far, or too far aside). Hold ZL (LT or L2; another button if you like), or press on and press off, or automatic (shots lean toward what you aim at; holding the button keeps the lock on one enemy). While locked, a flick of the right stick left or right picks the next target | off |
| Steering help | While locked, push the left stick toward the enemy and the ship settles on it. It never turns without your push and never against it, adds nothing when you push elsewhere, lets go when something is in the way, and passes the enemy if you keep pushing well past it. 0: no help. Not in the cockpit view | 60 % |
| Shot bending, lock range | How close to the target you must aim for your lasers to turn toward it (0: they go straight ahead), and from how far a target can be locked | 10 degrees, 100 % |
| Enemy parts | On bosses, and on the few enemies that have them, the lock takes one part at a time: an arm, a hatch, a core. Gray: nothing hurts that part right now. Yellow up close: only a bomb does. Off: the whole boss, by whichever part is open | on |
| Slow motion | Click the right stick (or another button, held or pressed) to slow the game down, with its speed, its length and how fast its meter refills. Hits and kills refill it too. Below a quarter the meter is red, and slow motion can't start | off; 45 %, 4 seconds |
| Kill cam | When you shoot an enemy down in slow motion, another camera shows it, slower still, with black bars, a deep hit and the enemy in focus. Sometimes (about one kill in three, never two close together), often, or on every kill. Star Wolf's ships always get one, bosses never: they have their own scenes. Your ship waits where it is and nothing can hurt it, until a second after you are back; the slow motion meter waits too. Any button other than fire skips it | off |
| Camera, length, blurred background | Behind your laser all the way to the enemy (with a target lock, from some distance), or waiting at the enemy, or some of each. Two to five seconds | some of each, normal, on |
| Breakable parts | On the enemy you lock on to, in slow motion or always: red marks what kills it, yellow what cripples it. Flick the right stick left or right to pick a part, then shoot. The ships of the Star Wolf team have two wings that break, and engines that take more damage. Bosses show the parts that can be hurt right now | off |
| Hits to break a wing, turning lost, engine damage | For the Star Wolf team only. A charged shot or a bomb counts as three hits. A broken wing smokes; the ship turns slower and no longer rolls or loops. While the engines are picked, a shot does more damage than elsewhere, but never the last point: that one is the game's | 3; 40 %; 150 % |
| Fighter spin-outs | Your shot on the wing of an ordinary fighter shoots it down at once: it rolls toward the lost wing, trailing smoke, then explodes as the game has it. Picked wing: only the wing you picked while locked on. Any wing hit: every laser that lands on a wing. Star Wolf's ships, your wingmen, friends and bosses are left alone | off |
| Wing size, wings come off | How much of a fighter counts as wing: larger, more spin-outs. And whether the wing that was hit disappears, on the fighters built for it (so far the three-winged fighter seen in Corneria) | 50 %; no |
| Cockpit view: live screens | In the game's view from the pilot's seat (press minus, View or Create while flying the Arwing; X with the game's N64 buttons), the dashboard's three screens show what your ship is doing. Left: shield, wings, boost, the laser's charge and strength, bombs, gold rings, kills. Middle: the target, or slow motion. Right: a radar with your field of view, and your wingmen's shields. The game's own wing display and map make room, in this view only | off |
| Dashboard height, only the cockpit's gauges | How far the dashboard is raised, since the game leaves half of its screens below the picture; and whether the game's shield, boost, ring and bomb gauges go too, in this view only. High can cover the foot of a boss's health bar | raised; no |
| Targeting array | In the cockpit view, a pane of glass beside the reticle shows the locked target as it turns, its distance, the part you aim at, and the health of bosses and aces. It needs the target lock, so it does nothing with the mouse controls | off |
| Detailed interior (test) | The interior made for the cutscenes, in place of the simple one | off |
| Button icons | The buttons named in the game's texts look like those of the controller you hold: PlayStation, Xbox or Nintendo Switch, with your remapping. Or always one of the three, or the game's own icons whatever your mapping | match my controller |
| Mission timer | The game's own timer, hidden on the console. Next start | off |
| Black bars in cutscenes | Off: the cutscenes fill the height of the screen | on |
| Developers' hidden menu | The Eclipse Debug menu: press minus on the main menu (mission select, unlocks) or in the pause menu (cheats). It writes to your save: copy your save folder first | off |

The control options work only while you fly: menus and cutscenes get the controller as it is (a rapid fire button still
held when a menu opens does nothing until you let go). The buttons of the target lock and of slow motion no longer do what
they did before: with ZL (L2), tilt and roll left with L (L1). While the lock button is held, the right stick makes no U-turn or somersault, even
with nothing left to lock on to; their own buttons still do. With the runtime's mouse controls on, the game takes other
controls from the first movement of the mouse until its window loses focus: rapid fire, the target lock and the right stick's
moves do nothing meanwhile. The target lock and slow motion turn themselves off while someone on another machine flies too;
turn rapid fire off before an online match.

## Build and install

It needs a SpaceAnimalsRecomp with the "hud" extension (`recomp/runtime/plugin/sar_hud.h`), and update 1.2.0 of the
game. From the root of the repository:

```
gcc -std=c11 -O2 -Wall -Wextra -Wno-missing-field-initializers -shared -I recomp/runtime -o starfox-extras.dll tools/plugin/starfox-extras/starfox_extras.c
gcc -std=c11 -O2 -Wall -Wextra -Wno-missing-field-initializers -shared -fPIC -I recomp/runtime -o libstarfox-extras.so tools/plugin/starfox-extras/starfox_extras.c -lm
```

Put `mod.json` and `hooks.txt` in `mods/starfox-extras/` and the library in `mods/starfox-extras/plugin/`, then turn the mod on
in the MODS page (or add `starfox-extras` to `mods =` in `recomp.ini`). Because of `hooks.txt` the start screen rebuilds a small
part of the game, once: explosions, trails and flames then slow down with the rest in slow motion. Leave that file out and no
rebuild is needed; everything else works the same.

`essais/` has seven test programs that need neither the game nor its files: `essai_visee.c` for the math (with a model of each
vehicle), `essai_jeu.c`, which runs the whole mod against a stand-in for the engine, `essai_cockpit.c`, which does the same for
the cockpit view, `essai_casse.c` for the parts that break, `essai_vrille.c` for the fighters hit on a wing, `essai_film.c` for the kill cam (it can save the shots as pictures, drawn with boxes), and `essai_tableau.c`, which draws the cockpit's instruments and can save them as pictures. The first lines
of each say how to build it.

## How it works

The game's scripts are called through pointers, so `override_address` sees them without a `hooks.txt` (the one line in it is for
the explosions in slow motion, below):

- `shot_hit` of `global_mission_state`: the game counts a shot of the player's that hit. The mod runs the original, and
  shows the marker when the count went up.
- the per-frame update of `target_reticle`: the mod runs the original, then asks the engine where the far frame of the
  reticle is on screen. It also reads there whether the player is flying, with the game's own conditions: outside
  flight (menus, pause, loading, cutscenes) the controller is left alone.
- the HUD's hit counter reads `enemies_killed`: when it goes up, an enemy went down.

The target lock (`cibles.h` finds the enemies and their parts, `visee.h` is the math, `combat.h` ties both to the game):

- at each step of the reticle, the mod asks the engine for every `enemy_base` in the level, and keeps those that can be hurt:
  a table by class says which bosses and enemies have parts, where, and when each is open.
- an enemy behind a wall or a hill is not picked. That is the game's own test, the ray it casts before a charged shot locks on.
  When a pillar passes in front of the locked enemy the lock holds for 40 steps. A boss is never hidden, since it could be
  hidden by itself. If rays say that everything is hidden, the mod does without them.
- the steering help changes `move_input_adjusted` just before the vehicle's own update reads it: the game still flies the
  ship, with its own speeds and limits. In this game the stick gives the angle of the ship to its path (in open areas, how fast
  it turns), so the mod knows which stick points at the target. When the player's push goes that way, the mod adds or takes away
  what is missing, never more than the push itself: at rest it does nothing, and it can't turn the ship around. Someone who
  pushes much further than the target is held on it for 0.4 s when the ship arrives there from the side, and not at all when it
  was already ahead or when the ship had settled on it, so that dodging stays free. A light push away from an enemy straight
  ahead moves the ship too, once it has gone to the same side for about half a second.
- the Landmaster gets the same help for its turret and for its body. With a wall ahead, only the turret keeps it.
- the help must not steer into things. At each step the mod looks a bit more than a second of flight ahead, along the way to the
  target: rays along the middle and all around the hull, two of them in a spiral so that the edge of a thin plate can't slip
  between the others, for walls, arches, rocks and the ground, and the boxes of all loose objects nearby with their speed for
  mines, asteroids, debris and other enemies. The submarine turns slowly and looks twice as far ahead in time. If something is
  there, or where rays can't be cast, the player steers alone. The help also fades when the target is close.
- the ship can also turn with the target by itself, going around what is in the way, but only in a test build (`-DSUIVRE=2` on
  the compiler's command line; `-DSUIVRE=0` leaves the left stick alone). In long test flights with nobody steering it avoided
  walls, rocks and mines, but in the last three the ship still touched the body of a long enemy once, and twice a creature that
  bursts when it dies.
- asteroids and door latches are only picked when the player presses right on one and no enemy is near.
- the lasers go straight in this game, so the mod turns them as they leave, never by more than the option allows. Charged
  shots and bombs know how to home: they get the target itself.
- ordinary fighters have no part of their own to hurt (a wing takes the same damage as the rest): the lock takes the whole ship,
  unless "Fighter spin-outs" is on (see below).

The parts that break (`casse.h`):

- the Star Wolf team's ships have one collision box, and the game doesn't say where a shot went in. So a hit counts for the part
  the player has picked when the shot lands: the mod reads the hit the game has just counted, and only those of the player on
  the locked ship. When the mod locks by itself, no part is picked.
- the mod runs around the update of the script `wolf`, for the four ships of the team only (the same script flies others). With
  a wing broken it clears what starts a roll or a loop (a shot coming in, the game's own lock on the ship, the swerve) and holds
  the turning speed under the one the script asks for. The turn back toward the fight stays, and a move already begun ends.
- the smoke is the one the game leaves behind a ship that goes down. The game ties it to the middle of the ship; the mod ties it
  to the tip of the wing, and lets go when the ship goes down.
- a ship whose life goes up again starts a new fight, with its wings back. Nothing is saved.
- the model doesn't change: the wing smokes, but stays in place.
- on bosses, nothing is written: the marks only show the parts `cibles.h` knows. Red is for the part that carries the boss's own
  life in this phase of the fight.

Fighter spin-outs (`vrille.h`):

- when a shot hits an enemy, one handler of the game (`apply_projectile_damage`) notes it: how much it takes, whose it is, what
  kind, and where it landed. The enemy's next step counts it. The mod runs that handler, then looks at where the shot landed in
  the ship's own axes: from a certain distance to its right or left (the wing size option) it is a wing. Only the player's lasers
  count there, since a charged shot or a bomb bursts all around. A wing picked with the target lock counts whatever the shot and
  wherever it lands.
- to pick a wing, the lock offers two zones on a fighter it already holds, 32 units to the left and right of its middle, when
  the option is on and under the same conditions as the parts of Star Wolf's ships ("Show the parts", in slow motion if it says
  so, and never while the mod locks by itself). Each wing is marked in red, from 14 to 46 units from the middle: one size for
  all fighters, whatever their model. A picked wing has no life gauge, and stays picked when slow motion ends.
- on a wing, the mod lowers the ship's life to what that shot takes: never higher than it was, and the damage stays the game's.
  So the game itself shoots the ship down at its next step, with its own fall, explosion, score and mission count.
- a ship that goes down rolls or tumbles, as the game draws it. The mod asks for the roll, toward the wing that was hit. Which of
  the game's two values rolls which way is checked on the first fighter that falls: the mod watches its entity turn, and if the
  other wing went down it turns the rule around, for that ship at once and for every later one. A line in the log says which.
- the fighters of the scripts `wolf` and `kt_enemy` sometimes burst the moment they are shot down: those get a short fall first.
- the ships that fall are followed at each step of the player's own ship, kill cam or not, and at no other vehicle's step.
- the smoke is the game's own, as for Star Wolf: the mod ties it to the wing, and lets go when the ship is gone.
- "Wings come off" shrinks the bone of that wing to nothing on the ship's animated model, the way the game hides parts of
  Andross. Only the three-winged fighter is known to have such bones; `RECOMP_EXTRAS_WINGS=all` tries it on every fighter, to find
  the others in test flights. The model is the animated one nearest to the ship, within 60 units; should the game hold more of
  them than the mod's list (4096), none is taken rather than another ship's, and the log says so.
- which enemies are ordinary fighters is a list: by kind for those on rails, the others of the script `wolf` in Fortuna, Bolse and
  Sector Z, and the enemy side in Katina. With `RECOMP_EXTRAS_LOG=1`, each hit of the player on one of them is written to the log,
  and each kind that is not in the list, once. Nothing happens while someone on another machine flies too.

The kill cam (`film.h` ties it to the game, `prises.h` places the camera):

- a shot at the locked enemy that takes the rest of its life, counting the shots still on their way, starts it as it leaves: the
  camera can then follow it. Any other kill by the player in slow motion (a charged shot, a bomb, an enemy that wasn't locked)
  starts it as the enemy goes down.
- the game's camera is not touched. While it draws, the mod gives the engine a second view with a higher priority, and stops when
  it is done. On the way back that view glides to the game's own, or cuts when it would have to turn around.
- before each shot, rays check that nothing stands between the camera and the enemy. If no place is good, there is no kill cam;
  if something comes in the way later, it ends.
- the player's ship waits: its own update (flight, shots, shield, camera) doesn't run, and the game's own invincibility is on, until
  60 steps after. In the cockpit view the game shows the ship from outside meanwhile. All of it is given back at the end, and as soon as
  a pause, a cutscene, another ship or a loading screen interrupts.
- buttons already held stay held. Others pressed meanwhile are not passed to the game, except fire and pause.
- the rest of the level goes on, much slower: nothing in the game knows that a film is on.
- the laser it follows keeps turning toward the enemy, so that it doesn't miss.

The cockpit view (`cockpit.h` reads the game and changes its models, `tableau.h` draws):

- the game's cockpit is a model of its own, placed around the camera. Its three screens play a loop of pictures that has nothing
  to do with the ship. The mod darkens them through their materials, and draws its instruments over them.
- the cockpit turns with the ship, and the camera a little later; bumps shake it too. So at each step the mod takes the rotation
  of both, and puts the corners of each screen through the same perspective as the game does. Between two steps it slides from
  one to the next, as the engine does with the picture.
- the values are read from the ship's own state 60 times a second, the radar and the wingmen 10 times. The radar shows what the
  target lock can see: enemies, bosses, friends, items, and the border of an open area. The outline of a target is made of its collision boxes.
- when a teammate talks, the game shows it where the middle screen is: that screen fades out meanwhile.
- nothing changes for the wingmen, the other vehicles, the view from outside, or while someone else flies too. When the view
  ends, or the option is turned off, the mod gives the models, their lights and the gauges back as they were. During a cutscene
  or a camera shot the game hides its own gauges, so the mod waits for the end of it.
- the detailed interior is part of the ship's own model. The mod shows that model in place of the cockpit, a little higher, at
  the level of detail the cutscenes ask for (the others are hollow), and makes the glass of its canopy clear: as made for the
  cutscenes, with dark edges, it holds back a quarter to over half of the light. The camera draws from closer meanwhile, or the
  dashboard would be cut away. It is placed in the world, not around the camera, so far from the middle of a long level its
  edges may shimmer: hence a test.
- the ship never turns by itself in this view.

Slow motion is the engine's own `sim.speed_factor`. The game still moves in steps of 1/60 s, with fewer of them, and the
picture is interpolated between them. The sound keeps its speed. Explosions and sparks get their time from the engine, not from
the scripts: the mod gives them that of the game, if the game was built with `hooks.txt`. The speed goes back to 1 as soon as no ship is flying, and when no script has run for 0.6 s
(a loading screen, for instance).

The button icons: the game only comes with those of the Switch. The mod draws the others itself when it starts (`icones.h`;
nothing comes from the game or from another maker's files), hands them to the game in place of pictures it never shows
on a PC (the buttons of a Nintendo 64 controller and of a single Joy-Con), then changes which picture each button name
leads to when the controller or its mapping changes. A button without an icon of its own (a paddle, Guide, the microphone
button) shows three dots. A GameCube controller or a single Joy-Con gets the Xbox letters, which don't all match. The
settings pages that show a whole Switch controller stay as they are.

The first instructions of each function are compared before anything is replaced: another build of the game loses the
option, never the game. `RECOMP_EXTRAS_LOG=1` writes hits, kills, targets, shots and the reticle's position to the log. `RECOMP_EXTRAS_COCKPIT` leaves parts of the cockpit view out, for tests: 1 the game's gauges,
2 the dark screens, 4 the camera's exact place; add them up for several. `RECOMP_EXTRAS_SET="20:cockpit_height=2,35:cockpit_height=1"`
changes options that many seconds after the start, without saving them, to compare them in one test flight. In that list, `level`
is the level of detail of the ship's model behind the detailed interior: 4 when it is left out, the only one that holds it. `RECOMP_EXTRAS_FILM`
(or `film_without`) leaves parts of the kill cam out: 1 the wait, 2 the invincibility, 4 hiding the gauges, 8 the blur, 16 the rush
at the start, 32 the way out of the cockpit, 64 guiding the laser, 128 hiding the reticle; `film_lens`, `film_soft`, `film_rush` and
`film_away` are the strength of its effects and how far the camera stands, in hundredths.

The hidden menu's "Hangar" button stays hidden: it loads a level that isn't in the game, and never ends.

The hidden menu comes from pull request 101 of SpaceAnimalsRecomp (Freddy Diaz), the option for the black bars from
DavidEscalante's fork for macOS; both GPL-3.0, like this mod.
