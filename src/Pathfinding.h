#pragma once

#include "Module.h"
#include "Vector2D.h"

#include <cstdint>
#include <vector>

// A tile coordinate (column x, row y) in the map grid.
struct Cell
{
	int x = 0;
	int y = 0;

	bool operator==(const Cell& o) const { return x == o.x && y == o.y; }
	bool operator!=(const Cell& o) const { return !(*this == o); }
};

// How an enemy moves through the grid.
enum class NavMode
{
	WALK,   // stands on solid tiles; moves sideways and falls down. Never climbs.
	FLY     // any non-solid tile, 8 directions
};

// What a single cell of the grid holds. Built from the Tiled layer(s) flagged
// "Navigation" (see Map::BuildNavigationGrid) -- nothing is hardcoded here.
enum NavCellType : uint8_t
{
	NAV_FREE = 0,
	NAV_SOLID = 1,
	NAV_HAZARD = 2   // spikes / pits: not solid, but a walker must never step on them
};

// ---------------------------------------------------------------------------
// NavGrid: the grid itself plus A* and line of sight. It knows nothing about
// the engine, so it can be tested on its own.
// ---------------------------------------------------------------------------
class NavGrid
{
public:
	void Set(const std::vector<uint8_t>& cells, int w, int h, int tileW, int tileH);
	void SetLimits(int maxExpansions, int maxFallTiles);

	bool IsValid() const { return width > 0 && height > 0; }
	int  Width() const { return width; }
	int  Height() const { return height; }
	int  TileW() const { return tileW; }
	int  TileH() const { return tileH; }

	bool InBounds(int x, int y) const { return x >= 0 && y >= 0 && x < width && y < height; }

	// Outside the map counts as solid, so nothing ever paths off the edge.
	bool IsSolid(int x, int y) const;
	bool IsHazard(int x, int y) const;

	// Empty and safe to occupy (in the map, not solid, not a hazard)
	bool IsWalkable(int x, int y) const;
	// Walkable AND with solid ground directly below: a place a walker can stand
	bool IsStandable(int x, int y) const;
	// Anything that is not solid: where a flyer can be
	bool IsFlyable(int x, int y) const;

	Cell     WorldToCell(float px, float py) const;
	Vector2D CellToWorld(const Cell& c) const;   // centre of the cell, in pixels

	// First standable cell at or below c in the same column, within maxRows.
	// Returns false when there is none (the column ends in a pit).
	bool FindStandableBelow(const Cell& c, int maxRows, Cell& out) const;

	// A*. Fills `out` with the cells from `from` to `to`, both included.
	// Returns false if there is no route (or the search limit was hit).
	// `expanded` (optional) receives the number of nodes the search visited.
	bool FindPath(const Cell& from, const Cell& to, NavMode mode, std::vector<Cell>& out, int* expanded = nullptr) const;

	// True if no solid tile lies on the straight line between two pixel points
	bool HasLineOfSight(const Vector2D& a, const Vector2D& b) const;

private:
	int width = 0;
	int height = 0;
	int tileW = 32;
	int tileH = 32;
	std::vector<uint8_t> cells;

	int maxExpansions = 3000;
	int maxFallTiles = 40;

	// Search scratch space. Allocated once and reused, so a path request never
	// allocates a map-sized array. `stamp` marks which entries belong to the
	// current search instead of clearing them.
	mutable std::vector<float>    gScore;
	mutable std::vector<int>      parent;
	mutable std::vector<uint32_t> seenStamp;
	mutable std::vector<uint32_t> closedStamp;
	mutable uint32_t stamp = 0;
};

enum class PathResult
{
	OK,
	NO_PATH,     // asked, but there is no route
	NO_BUDGET    // not asked: this frame's path budget is spent; ask again next frame
};

// ---------------------------------------------------------------------------
// Pathfinding: the module. Owns the grid, limits how many searches may run in
// one frame, and keeps the numbers the F9 overlay shows.
// ---------------------------------------------------------------------------
class Pathfinding : public Module
{
public:
	Pathfinding();
	virtual ~Pathfinding();

	bool Awake();
	bool PreUpdate();
	bool CleanUp();

	// Rebuilds the grid from the map that is currently loaded
	bool BuildFromMap();

	const NavGrid& Grid() const { return grid; }

	// Asks for a path, if this frame still has budget for one
	PathResult RequestPath(const Cell& from, const Cell& to, NavMode mode, std::vector<Cell>& out);

	// --- Stats for the debug overlay ---
	int   MaxPathsPerFrame() const { return maxPathsPerFrame; }
	int   LastFramePaths() const { return lastFramePaths; }
	int   LastFrameDenied() const { return lastFrameDenied; }
	int   LastFrameExpanded() const { return lastFrameExpanded; }
	float LastFrameMs() const { return lastFrameMs; }
	float PeakFrameMs() const { return peakFrameMs; }
	float AverageSearchMs() const { return totalSearches > 0 ? (float)(totalSearchMs / totalSearches) : 0.0f; }
	long long TotalSearches() const { return totalSearches; }

private:
	NavGrid grid;

	// config.xml <pathfinding>
	int maxPathsPerFrame = 2;

	// This frame
	int   framePaths = 0;
	int   frameDenied = 0;
	int   frameExpanded = 0;
	float frameMs = 0.0f;

	// Last completed frame (what the overlay prints)
	int   lastFramePaths = 0;
	int   lastFrameDenied = 0;
	int   lastFrameExpanded = 0;
	float lastFrameMs = 0.0f;

	float peakFrameMs = 0.0f;
	double totalSearchMs = 0.0;
	long long totalSearches = 0;
};
