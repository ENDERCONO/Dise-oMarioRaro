#pragma once

#include "Module.h"
#include "Vector2D.h"
#include <SDL3/SDL_rect.h>
#include <string>
#include <vector>
#include <cstdint>

struct SDL_Texture;
class PhysBody;

// L09: TODO 5: Define properties struct
struct Properties
{
	struct Property
	{
		std::string name;
		bool value;
	};

	std::vector<Property> propertyList;

	// L09: TODO 7: Implement a method to get the value of a custom property
	const Property* GetProperty(const std::string& name) const
	{
		for (const auto& property : propertyList) {
			if (property.name == name) return &property;
		}
		return nullptr;
	}
};

// L07: TODO 1: Create a struct to hold information for a single map layer
struct MapLayer
{
	int id;
	std::string name;
	int width;
	int height;
	std::vector<int> tiles;

	// L09: TODO 5: Define properties 
	Properties properties;

	// L07: TODO 6: Return the gid at tile (i, j)
	unsigned int Get(int i, int j) const
	{
		return tiles[(j * width) + i];
	}
};

// L06: TODO 2: Create a struct to hold information for a TileSet
// Ignore Terrain Types and Tile Types for now, but we want the image!
struct TileSet
{
	int firstGid;
	std::string name;
	int tileWidth;
	int tileHeight;
	int spacing;
	int margin;
	int tileCount;
	int columns;
	SDL_Texture* texture;

	// L07: TODO 7: Return the source rect for this gid within the tileset image
	SDL_Rect GetRect(unsigned int gid) const
	{
		SDL_Rect rect = { 0 };

		int relativeIndex = gid - firstGid;
		rect.w = tileWidth;
		rect.h = tileHeight;
		rect.x = margin + (tileWidth + spacing) * (relativeIndex % columns);
		rect.y = margin + (tileHeight + spacing) * (relativeIndex / columns);

		return rect;
	}
};

// L06: TODO 1: Create a struct needed to hold the information of the <map> node
struct MapData
{
	int width;
	int height;
	int tileWidth;
	int tileHeight;
	std::vector<TileSet> tilesets;

	// L07: TODO 2: Add a vector of MapLayer to MapData
	std::vector<MapLayer> layers;
};

// An enemy placed in Tiled: a point object in the "Enemies" object layer.
// Its `type` field ("WalkingEnemy" / "FlyingEnemy") says which class to create.
struct EnemySpawn
{
	int id = 0;              // the Tiled object id, stable across runs: used by save/load
	std::string type;
	Vector2D pos;            // centre of the enemy, in pixels
};

// A checkpoint placed in Tiled: a rectangle object in the "Checkpoints" layer.
struct CheckpointDef
{
	int id = 0;
	Vector2D pos;            // top-left corner, in pixels
	int w = 32;
	int h = 96;
};

class Map : public Module
{
public:

	Map();

	// Destructor
	virtual ~Map();

	// Called before render is available
	bool Awake();

	// Called before the first frame
	bool Start();

	// Called before rendering, after all Updates
	bool PostUpdate();

	// Called before quitting
	bool CleanUp();

	// Load new map
	bool Load(std::string path, std::string mapFileName);

	//Unload map
	bool UnLoad();

	// L07: TODO 8: Translate tile coordinates (i, j) into world (pixel) coordinates
	Vector2D MapToWorld(int i, int j) const;

	// L09: TODO 2: Implement function to the Tileset based on a tile id
	const TileSet* GetTilesetFromTileId(int gid) const;

	// L09: TODO 6: Load a group of properties 
	bool LoadLayerProperties(pugi::xml_node& layerNode, Properties& properties);

	// L10: TODO 8: Return the map's total size in pixels (width/height in
	// tiles times tile size) -- used to clamp the camera to the map's edges
	Vector2D GetMapSizeInPixels();
	bool FindGroundBelow(float x, float y, float maxDist, float& groundY) const;

	// --- Pathfinding data: read from the map, never hardcoded ---
	// Fills one byte per tile (NavCellType: 0 free, 1 solid, 2 hazard) from the
	// tile layers whose "Navigation" property is true in Tiled. If no layer has
	// that property it falls back to the layers marked "Collision".
	bool BuildNavigationGrid(std::vector<uint8_t>& cells, int& w, int& h) const;

	int GetWidthInTiles() const { return mapData.width; }
	int GetHeightInTiles() const { return mapData.height; }
	int GetTileWidth() const { return mapData.tileWidth; }
	int GetTileHeight() const { return mapData.tileHeight; }

public:

	//Spawnpoint Location
	Vector2D spawnPoint;
	bool hasSpawn = false;

	// Objects read from the map's object layers
	std::vector<EnemySpawn> enemySpawns;        // layer "Enemies"
	std::vector<CheckpointDef> checkpoints;     // layer "Checkpoints"

	std::string mapFileName;
	std::string mapPath;

private:
	bool mapLoaded;

	// L06: TODO 1: Declare a MapData member to hold the parsed map
	MapData mapData;

	// L09: TODO 8: Create colliders from map metadata

	int colliderGid = 0;//platform
	int damageGid = 0;//damage / traps
	int pitGid = 0; // pit / void

	// Every collider built from the map, so UnLoad() can destroy them
	std::vector<PhysBody*> colliders;
};
