# Beta - Assignment 2 release notes
Game: a platformer with walking and flying enemies that path-find to the player, checkpoints, and save/load.

How to play:
- A / D: move
- W or Space: jump
- Shift or E: dash
- Esc: quit

Debug keys:

- H: show / hide the help menu
- F5: save the game
- F6: load the last save
- F9: show colliders and pathfinding paths
- F10: god mode (fly around, cannot be killed)
- F11: enable / disable the 30 fps cap

Implemented: walking and flying enemies (own classes, created through EntityManager), perception with line of sight, stomp kill with animation and sound, enemy spawns read from the map, A* over a Tiled "Navigation" layer, live path drawing (F9), F5/F6 save and load of player, enemies and dead flags, checkpoints with autosave and respawn, sound effects for jump, kill, checkpoint, dash and player death, and background music with its volume read from config.xml.

Extras: per-frame pathfinding budget; line-of-sight perception.

Pathfinding measurements (Release build, F9 overlay, 15 of 17 enemies chasing at once, perception range raised to 20000 and line of sight off to force every enemy to chase): 
- Paths per frame (max / observed): 2 / 2 
- A* nodes per frame: 98 (2 searches in that frame) 
- Peak ms per frame: 1.087   Average ms per search: ~0.06 
- Frame rate: instantaneous FPS stayed at 60. The Avg FPS counter starts near 0 when the game opens and climbs to 60 as time passes. Searches denied by the budget in the frames I captured: 0

More details in README.md