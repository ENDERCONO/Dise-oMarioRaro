# Beta — Assignment 2 release notes
Game: a platformer with walking and flying enemies that path-find to the player, checkpoints, and save/load. See README.md for controls and the debug keys (H, F5, F6, F9, F10, F11).

Implemented: walking + flying enemies (own classes, via EntityManager), perception + line of sight, stomp kill with animation and sound, map-driven spawns, A* over a Tiled "Navigation" layer, live path drawing (F9), F5/F6 save/load of player + enemies + dead flags, checkpoints with autosave and respawn, jump/kill/checkpoint fx, music.

Extras: per-frame pathfinding budget; line-of-sight perception.

Pathfinding measurements (FILL IN from the F9 overlay on your machine, Release build, all enemies chasing):
- Paths per frame (max / observed): __ / __
- A* nodes per frame: __
- Peak ms per frame: __   Average ms per search: __
