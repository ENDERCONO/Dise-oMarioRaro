# Platformer - Assignment 2 (Enemies, Pathfinding and Save State)

**Video Game Development (804237 DESVJ) · CITM UPC · 2026-27**

A platformer where the level is now hunted: walking and flying enemies notice you,
find their own way across the map to reach you, and the game can be saved and restored.

## How to play
Reach the end of the level. Jump on enemies to destroy them; touching them any other
way kills you. Touch a flag (checkpoint) to save automatically and set your respawn point.

| Key | Action |
|---|---|
| A / D | Move |
| W / Space | Jump (variable height) |
| Shift / E | Dash |
| Esc | Quit |

## Debug keys
| Key | Action |
|---|---|
| H | Show / hide the help menu |
| F5 | Save the current game state |
| F6 | Load the last saved state |
| F9 | Colliders, logic, enemy paths, perception ranges and pathfinding stats |
| F10 | God mode: fly (WASD), cannot be killed |
| F11 | Enable / disable the 30 fps cap |

## What is implemented
- **Walking enemy** (`WalkingEnemy`): patrols a platform, turns at ledges/walls; when it sees you it walks and **falls** down to lower platforms along an A* path. 10 in the level.
- **Flying enemy** (`FlyingEnemy`): patrols in the air; chases along an A* path through free tiles (8 directions, no corner cutting). 7 in the level.
- Both inherit from `Entity` (through the shared `Enemy` base) and are created, updated, drawn and cleaned up by `EntityManager`.
- **Perception**: patrol → chase inside the range, back to patrol when you get away (hysteresis) — **plus line of sight** (extra): a wall hides you.
- **Killing**: jump on an enemy → death animation + sound + player bounce.
- **Spawns from the map**: the `Enemies` object layer in `Mapa.tmx` (`type` = `WalkingEnemy` / `FlyingEnemy`).
- **Pathfinding** (`NavGrid` + `Pathfinding` module): grid built from the tile layer flagged `Navigation` in Tiled; path recalculated every 0.4 s while chasing; drawn live with **F9**.
- **Save / load**: F5 / F6 write `savegame.xml` next to the exe (player, checkpoint, every enemy's position and dead flag). The authored map in `Assets` is never touched.
- **Checkpoints**: `Checkpoints` object layer; autosave + sound + message + flag turns green; dying respawns at the last checkpoint passed (1 s spawn protection).
- **Audio**: fx for jump, dash, player death, enemy kill and checkpoint; level music with its volume set in config.xml.
- **Extra — pathfinding budget**: at most `maxPathsPerFrame` searches per frame (config.xml); the F9 overlay shows paths/frame, A* nodes and ms.
- **Extra — line-of-sight perception.**

## Editing the level
In Tiled: add point objects to `Enemies` (class `WalkingEnemy`/`FlyingEnemy`), rectangles to `Checkpoints`, and edit the `Collisions` layer — enemies' navigation follows it (`Navigation` property).

## Credits / licences
Code: see `LICENSE`. Enemy art and new sound fx are original placeholders (CC0), licence files next to the assets.
