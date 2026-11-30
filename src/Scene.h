#pragma once

#include "Module.h"
#include "Vector2D.h"
#include <memory>
#include <string>
#include <vector>

struct SDL_Texture;
class Player;
class Enemy;

class Scene : public Module
{
public:

	Scene();

	// Destructor
	virtual ~Scene();

	// Called before render is available
	bool Awake();

	// Called before the first frame
	bool Start();

	// Called before all Updates
	bool PreUpdate();

	// Called each loop iteration
	bool Update(float dt);

	// Called before all Updates
	bool PostUpdate();

	// Called before quitting
	bool CleanUp();

	Player* GetPlayer() const { return player.get(); }

	// --- Checkpoints ---
	// Where the player comes back after dying: the last checkpoint passed, else the map spawn
	Vector2D GetRespawnPoint() const;
	void OnCheckpointReached(int index);

	// --- Enemies ---
	void OnEnemyKilled();                                // plays the kill sound
	std::vector<std::shared_ptr<Enemy>> GetEnemies() const;

	// --- Save / load (F5 / F6, and automatically at a checkpoint) ---
	bool SaveGame();
	bool LoadGame();

	void ShowMessage(const std::string& text, float seconds = 2.5f);

private:
	void SpawnEnemies();
	void DrawCheckpoints();
	void DrawMessage();

	int lastCheckpoint = -1;                 // index into map->checkpoints, -1 = none yet
	Vector2D checkpointRespawn;
	std::vector<bool> checkpointActive;

	// Checkpoint flag: a strip of frames in one PNG (config.xml <scene><checkpoint .../>)
	SDL_Texture* flagTexture = nullptr;           // waiting: red flag waving
	SDL_Texture* flagCapturedTexture = nullptr;   // reached: green flag waving
	int flagFrames = 3;
	int flagFrameW = 38;
	int flagFrameH = 56;
	float flagFrameTime = 0.15f;
	float flagTimer = 0.0f;

	int killFxId = 0;
	int checkpointFxId = 0;

	std::string messageText;
	float messageTimer = 0.0f;

	// Saves go next to the executable, NEVER into Assets: the authored map stays untouched
	const char* saveFile = "savegame.xml";

	// L04: TODO 3a: Declare a player as a member of Scene.h
	std::shared_ptr<Player> player;

	bool LoadLevel(int id);
	void UnloadLevel();
	int currentLevel = 0;

	void DrawDebugOverlay();
	bool showHelp = false;   // H toggles the key list
};