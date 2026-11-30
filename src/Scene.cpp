#include "Engine.h"
#include "Input.h"
#include "Audio.h"
#include "Render.h"
#include "Scene.h"
#include "Log.h"
#include "EntityManager.h"
#include "Player.h"
#include "Entity.h"
#include "Item.h"
#include "Map.h"
#include "Enemy.h"
#include "Textures.h"
#include "Pathfinding.h"
#include "pugixml.hpp"

#include "Physics.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace {
	// A dark translucent box with lines of text on it (screen space)
	void DrawTextBlock(int x, int y, const std::vector<std::string>& lines, Uint8 r, Uint8 g, Uint8 b)
	{
		Render* render = Engine::GetInstance().render.get();
		const int lineH = 18, pad = 6;
		int maxChars = 0;
		for (const auto& l : lines) maxChars = std::max(maxChars, (int)l.size());

		SDL_Rect box = { x - pad, y - pad, maxChars * 16 + pad * 2, (int)lines.size() * lineH + pad * 2 };
		render->DrawRectangle(box, 0, 0, 0, 170, true, false);

		for (size_t i = 0; i < lines.size(); ++i)
			render->DrawDebugText(lines[i].c_str(), x, y + (int)i * lineH, r, g, b);
	}
}

Scene::Scene() : Module()
{
	name = "scene";
}

// Destructor
Scene::~Scene()
{
}

// Called before render is available
bool Scene::Awake()
{
	LOG("Loading Scene");
	bool ret = true;

	// L04: TODO 3a: Instantiate the player through the entity manager
	player = std::dynamic_pointer_cast<Player>(Engine::GetInstance().entityManager->CreateEntity(EntityType::PLAYER));

	// L10: TODO 4: Hand the player its <player> config.xml section
	// ..
	player->SetParameters(Engine::GetInstance().entityManager->configParameters.child("player"));

	// L08: TODO 4: Create an item through the entity manager
	
	return ret;
}

// Called before the first frame
bool Scene::Start()
{
	Engine& engine = Engine::GetInstance();

	// Sounds for killing an enemy and reaching a checkpoint (<scene><fx .../> in config.xml)
	pugi::xml_node fx = configParameters.child("fx");
	killFxId = engine.audio->LoadFx(fx.attribute("kill").as_string());
	checkpointFxId = engine.audio->LoadFx(fx.attribute("checkpoint").as_string());

	pugi::xml_node flag = configParameters.child("checkpoint");
	flagTexture = engine.textures->Load(flag.attribute("texture").as_string());
	flagCapturedTexture = engine.textures->Load(flag.attribute("capturedTexture").as_string());
	flagFrames = flag.attribute("frames").as_int(3);
	flagFrameW = flag.attribute("frameWidth").as_int(38);
	flagFrameH = flag.attribute("frameHeight").as_int(56);
	flagFrameTime = flag.attribute("frameTime").as_float(0.15f);

	if (!LoadLevel(1)) return false;

	// Navigation grid from the map's own layer, then the enemies the map places
	engine.pathfinding->BuildFromMap();
	SpawnEnemies();
	return true;
}

// Creates one enemy per object of the map's "Enemies" layer, through EntityManager
void Scene::SpawnEnemies()
{
	Engine& engine = Engine::GetInstance();

	for (const EnemySpawn& spawn : engine.map->enemySpawns)
	{
		EntityType type;
		const char* section;
		if (spawn.type == "WalkingEnemy") { type = EntityType::WALKING_ENEMY; section = "walkingenemy"; }
		else if (spawn.type == "FlyingEnemy") { type = EntityType::FLYING_ENEMY; section = "flyingenemy"; }
		else { LOG("Map: unknown enemy type '%s' (object %d), skipped", spawn.type.c_str(), spawn.id); continue; }

		std::shared_ptr<Enemy> enemy = std::dynamic_pointer_cast<Enemy>(engine.entityManager->CreateEntity(type));
		if (!enemy) continue;

		enemy->spawnId = spawn.id;
		enemy->position = spawn.pos;
		if (type == EntityType::WALKING_ENEMY)
		{
			// The Tiled point is the centre of the cell the walker stands in: put its feet on that
			// cell's floor so a tall body does not start sunk into the ground
			const int hitH = engine.entityManager->configParameters.child(section).child("hitbox").attribute("height").as_int(26);
			enemy->position.setY(spawn.pos.getY() + 16.0f - hitH * 0.5f);
		}
		enemy->SetParameters(engine.entityManager->configParameters.child(section));
	}
}

std::vector<std::shared_ptr<Enemy>> Scene::GetEnemies() const
{
	std::vector<std::shared_ptr<Enemy>> result;
	for (const auto& e : Engine::GetInstance().entityManager->entities)
	{
		if (e->type != EntityType::WALKING_ENEMY && e->type != EntityType::FLYING_ENEMY) continue;
		std::shared_ptr<Enemy> enemy = std::dynamic_pointer_cast<Enemy>(e);
		if (enemy) result.push_back(enemy);
	}
	return result;
}

void Scene::OnEnemyKilled()
{
	Engine::GetInstance().audio->PlayFx(killFxId);
}

// ---------------------------------------------------------------------------
// Checkpoints
// ---------------------------------------------------------------------------
Vector2D Scene::GetRespawnPoint() const
{
	if (lastCheckpoint >= 0) return checkpointRespawn;
	return Engine::GetInstance().map->spawnPoint;
}

void Scene::OnCheckpointReached(int index)
{
	Map* map = Engine::GetInstance().map.get();
	if (index < 0 || index >= (int)map->checkpoints.size()) return;
	if (index == lastCheckpoint) return;   // respawning inside it must not save again

	const CheckpointDef& cp = map->checkpoints[index];
	lastCheckpoint = index;
	checkpointRespawn = Vector2D(cp.pos.getX() + cp.w * 0.5f, cp.pos.getY() + cp.h - player->hitH * 0.5f - 2.0f);

	if (checkpointActive.size() != map->checkpoints.size()) checkpointActive.assign(map->checkpoints.size(), false);
	checkpointActive[index] = true;

	Engine::GetInstance().audio->PlayFx(checkpointFxId);
	SaveGame();
	ShowMessage("CHECKPOINT - game saved");
	LOG("Checkpoint %d reached", index);
}

void Scene::DrawCheckpoints()
{
	Render* render = Engine::GetInstance().render.get();
	const Map* map = Engine::GetInstance().map.get();

	for (size_t i = 0; i < map->checkpoints.size(); ++i)
	{
		const CheckpointDef& cp = map->checkpoints[i];
		const bool active = i < checkpointActive.size() && checkpointActive[i];
		const int px = (int)cp.pos.getX() + cp.w / 2;
		const int top = (int)cp.pos.getY() + cp.h - 64;

		if (flagTexture != nullptr)
		{
			// Both flags are 3-frame animations: red while waiting, green once reached
			int frame = 0;
			if (flagFrames > 0) frame = (int)(flagTimer / flagFrameTime) % flagFrames;
			SDL_Rect section = { frame * flagFrameW, 0, flagFrameW, flagFrameH };
			SDL_Texture* tex = (active && flagCapturedTexture != nullptr) ? flagCapturedTexture : flagTexture;
			render->DrawTexture(tex, px - flagFrameW / 2, (int)cp.pos.getY() + cp.h - flagFrameH, &section);
			continue;
		}

		SDL_Rect pole = { px - 2, top, 4, 64 };
		render->DrawRectangle(pole, 220, 220, 220, 255, true);
		SDL_Rect flag = { px + 2, top + 2, 26, 16 };
		if (active) render->DrawRectangle(flag, 60, 220, 90, 255, true);
		else render->DrawRectangle(flag, 200, 60, 60, 255, true);
	}
}

// ---------------------------------------------------------------------------
// Save / load. One file, written next to the exe. Enemies are matched by the id
// of their Tiled object, so the file can say which are dead.
// ---------------------------------------------------------------------------
bool Scene::SaveGame()
{
	pugi::xml_document doc;
	pugi::xml_node root = doc.append_child("savegame");
	root.append_attribute("level") = currentLevel;

	pugi::xml_node p = root.append_child("player");
	p.append_attribute("x") = player->position.getX();
	p.append_attribute("y") = player->position.getY();

	pugi::xml_node cp = root.append_child("checkpoint");
	cp.append_attribute("last") = lastCheckpoint;
	cp.append_attribute("respawnX") = checkpointRespawn.getX();
	cp.append_attribute("respawnY") = checkpointRespawn.getY();
	for (size_t i = 0; i < checkpointActive.size(); ++i)
		if (checkpointActive[i]) cp.append_child("activated").append_attribute("index") = (int)i;

	pugi::xml_node enemies = root.append_child("enemies");
	for (const auto& e : GetEnemies())
	{
		pugi::xml_node n = enemies.append_child("enemy");
		n.append_attribute("id") = e->spawnId;
		n.append_attribute("type") = e->GetTypeName();
		n.append_attribute("x") = e->position.getX();
		n.append_attribute("y") = e->position.getY();
		n.append_attribute("facing") = e->GetFacing();
		n.append_attribute("dead") = e->IsDead();
	}

	if (!doc.save_file(saveFile))
	{
		LOG("Could not write %s", saveFile);
		ShowMessage("Could not save the game");
		return false;
	}
	LOG("Game saved to %s", saveFile);
	return true;
}

bool Scene::LoadGame()
{
	pugi::xml_document doc;
	if (!doc.load_file(saveFile))
	{
		ShowMessage("No saved game found");
		return false;
	}
	pugi::xml_node root = doc.child("savegame");
	if (!root || root.attribute("level").as_int() != currentLevel)
	{
		ShowMessage("Saved game does not match this level");
		return false;
	}

	pugi::xml_node p = root.child("player");
	player->TeleportTo(Vector2D(p.attribute("x").as_float(), p.attribute("y").as_float()));

	pugi::xml_node cp = root.child("checkpoint");
	lastCheckpoint = cp.attribute("last").as_int(-1);
	checkpointRespawn = Vector2D(cp.attribute("respawnX").as_float(), cp.attribute("respawnY").as_float());
	checkpointActive.assign(Engine::GetInstance().map->checkpoints.size(), false);
	for (pugi::xml_node a = cp.child("activated"); a; a = a.next_sibling("activated"))
	{
		const int i = a.attribute("index").as_int(-1);
		if (i >= 0 && i < (int)checkpointActive.size()) checkpointActive[i] = true;
	}

	// Every enemy goes back exactly as saved: alive ones at their saved position
	// (even if they died since), dead ones dead (even if they were alive since)
	const auto enemies = GetEnemies();
	for (pugi::xml_node n = root.child("enemies").child("enemy"); n; n = n.next_sibling("enemy"))
	{
		const int id = n.attribute("id").as_int(-1);
		for (const auto& e : enemies)
		{
			if (e->spawnId != id) continue;
			if (n.attribute("dead").as_bool()) e->SetDeadFromSave();
			else e->Revive(Vector2D(n.attribute("x").as_float(), n.attribute("y").as_float()), n.attribute("facing").as_float(1.0f));
			break;
		}
	}

	ShowMessage("Game loaded");
	LOG("Game loaded from %s", saveFile);
	return true;
}

void Scene::ShowMessage(const std::string& text, float seconds)
{
	messageText = text;
	messageTimer = seconds;
}

void Scene::DrawMessage()
{
	if (messageTimer <= 0.0f) return;
	DrawTextBlock(440, 660, { messageText }, 255, 255, 255);
}

// Loads level <id> as described in config.xml: map path/file and music.
// Returns false (and stops the game) if the level or its map is missing.
bool Scene::LoadLevel(int id)
{
	Engine& engine = Engine::GetInstance();

	for (pugi::xml_node level = configParameters.child("level"); level; level = level.next_sibling("level"))
	{
		if (level.attribute("id").as_int() != id) continue;

		// L06: TODO 7: Load the map through the map module
		if (!engine.map->Load(level.attribute("path").as_string(), level.attribute("file").as_string()))
			return false;

		const char* music = level.attribute("music").as_string();
		if (music[0] != '\0') engine.audio->PlayMusic(music);

		currentLevel = id;
		if (player) player->Respawn();
		LOG("Level %d loaded", id);
		return true;
	}

	LOG("ERROR: level %d not found in config.xml <scene>", id);
	return false;
}

void Scene::UnloadLevel()
{
	Engine::GetInstance().map->UnLoad();
	currentLevel = 0;
}

// Called each loop iteration
bool Scene::PreUpdate()
{
	return true;
}

// Called each loop iteration
bool Scene::Update(float dt)
{
	// L03: TODO 3: Make the camera movement independent of framerate.
	//   - Declare a camSpeed of 200.0f (pixels per second).
	//   - Multiply camSpeed by dt before adding/subtracting it below.
	//   - camera.x / camera.y are float (SDL_FRect), so just assign the result.
	float camSpeed = 200.0f;

	if (messageTimer > 0.0f) messageTimer -= dt;
	flagTimer += dt;

	if (Engine::GetInstance().input->GetKey(SDL_SCANCODE_F5) == KEY_DOWN)
	{
		if (SaveGame()) ShowMessage("Game saved");
	}
	if (Engine::GetInstance().input->GetKey(SDL_SCANCODE_F6) == KEY_DOWN) LoadGame();





	if (Engine::GetInstance().input->GetKey(SDL_SCANCODE_UP) == KEY_REPEAT)
		Engine::GetInstance().render->camera.y -= camSpeed * dt;

	if (Engine::GetInstance().input->GetKey(SDL_SCANCODE_DOWN) == KEY_REPEAT)
		Engine::GetInstance().render->camera.y += camSpeed * dt;

	if (Engine::GetInstance().input->GetKey(SDL_SCANCODE_LEFT) == KEY_REPEAT)
		Engine::GetInstance().render->camera.x -= camSpeed * dt;

	if (Engine::GetInstance().input->GetKey(SDL_SCANCODE_RIGHT) == KEY_REPEAT)
		Engine::GetInstance().render->camera.x += camSpeed * dt;

	return true;
}

void Scene::DrawDebugOverlay()
{
	Engine& engine = Engine::GetInstance();

	if (engine.input->GetKey(SDL_SCANCODE_H) == KEY_DOWN) showHelp = !showHelp;

	std::vector<std::string> status;
	if (player && player->godMode) status.push_back("GOD MODE (F10)");
	if (engine.IsCapped30()) status.push_back("30 FPS CAP (F11)");

	int y = 12;
	if (!status.empty()) {
		DrawTextBlock(12, y, status, 255, 220, 0);
		y += (int)status.size() * 18 + 20;
	}

	if (engine.physics->IsDebug() && player) {
		std::vector<std::string> info = player->GetDebugLines();
		info.insert(info.begin(), "DEBUG VIEW (F9)");
		DrawTextBlock(12, y, info, 120, 255, 160);
		y += (int)info.size() * 18 + 20;

		// Enemies + the cost of pathfinding (what the release notes quote)
		int alive = 0, chasing = 0;
		const auto enemies = GetEnemies();
		for (const auto& e : enemies)
		{
			if (!e->IsDead()) ++alive;
			if (e->GetState() == Enemy::State::CHASE) ++chasing;
		}
		const Pathfinding* pf = engine.pathfinding.get();
		char b1[64], b2[64], b3[64], b4[64];
		snprintf(b1, sizeof(b1), "Enemies %d/%d  chasing %d", alive, (int)enemies.size(), chasing);
		snprintf(b2, sizeof(b2), "Paths/frame %d (max %d) denied %d", pf->LastFramePaths(), pf->MaxPathsPerFrame(), pf->LastFrameDenied());
		snprintf(b3, sizeof(b3), "A* nodes %d  %.3f ms", pf->LastFrameExpanded(), pf->LastFrameMs());
		snprintf(b4, sizeof(b4), "Peak %.3f ms  avg/search %.3f ms", pf->PeakFrameMs(), pf->AverageSearchMs());
		DrawTextBlock(12, y, { b1, b2, b3, b4 }, 255, 200, 120);
	}

	if (showHelp) {
		DrawTextBlock(700, 12, {
			"H        Help",
			"F5       Save game",
			"F6       Load last save",
			"F9       Colliders + info",
			"F10      God mode",
			"F11      30 FPS cap",
			"A / D    Move",
			"W / Space Jump",
			"S        Fly down (god mode only)",
			"Shift/E  Dash",
			"Esc      Quit" }, 255, 255, 255);
	}
	else {
		DrawTextBlock(1060, 12, { "H: help" }, 200, 200, 200);
	}
}

// Called each loop iteration
bool Scene::PostUpdate()
{
	bool ret = true;

	DrawCheckpoints();
	DrawDebugOverlay();
	DrawMessage();

	if (Engine::GetInstance().input->GetKey(SDL_SCANCODE_ESCAPE) == KEY_DOWN)
		ret = false;

	return ret;
}

// Called before quitting
bool Scene::CleanUp()
{
	LOG("Freeing scene");

	if (flagTexture != nullptr)
	{
		Engine::GetInstance().textures->UnLoad(flagTexture);
		flagTexture = nullptr;
	}
	if (flagCapturedTexture != nullptr)
	{
		Engine::GetInstance().textures->UnLoad(flagCapturedTexture);
		flagCapturedTexture = nullptr;
	}

	return true;
}