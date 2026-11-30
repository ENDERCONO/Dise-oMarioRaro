#include "Pathfinding.h"
#include "Engine.h"
#include "Map.h"
#include "Log.h"

#include <algorithm>
#include <chrono>

Pathfinding::Pathfinding() : Module()
{
	name = "pathfinding";
}

Pathfinding::~Pathfinding()
{
}

bool Pathfinding::Awake()
{
	LOG("Loading Pathfinding");

	// <pathfinding> in config.xml. Every value has a fallback, so a missing node still runs.
	maxPathsPerFrame = std::max(1, configParameters.child("budget").attribute("maxPathsPerFrame").as_int(2));

	const int maxExpansions = configParameters.child("search").attribute("maxExpansions").as_int(3000);
	const int maxFallTiles = configParameters.child("search").attribute("maxFallTiles").as_int(40);
	grid.SetLimits(maxExpansions, maxFallTiles);

	return true;
}

// Start of every frame: the numbers of the frame that just ended become the
// ones the overlay shows, and this frame's budget starts fresh.
bool Pathfinding::PreUpdate()
{
	lastFramePaths = framePaths;
	lastFrameDenied = frameDenied;
	lastFrameExpanded = frameExpanded;
	lastFrameMs = frameMs;
	peakFrameMs = std::max(peakFrameMs, frameMs);

	framePaths = 0;
	frameDenied = 0;
	frameExpanded = 0;
	frameMs = 0.0f;

	return true;
}

bool Pathfinding::CleanUp()
{
	grid = NavGrid();
	return true;
}

bool Pathfinding::BuildFromMap()
{
	Map* map = Engine::GetInstance().map.get();

	std::vector<uint8_t> cells;
	int w = 0, h = 0;
	if (!map->BuildNavigationGrid(cells, w, h))
	{
		LOG("Pathfinding: the map is not loaded, no navigation grid");
		return false;
	}

	grid.Set(cells, w, h, map->GetTileWidth(), map->GetTileHeight());

	int solid = 0, hazard = 0;
	for (uint8_t c : cells)
	{
		if (c == NAV_SOLID) ++solid;
		else if (c == NAV_HAZARD) ++hazard;
	}
	LOG("Pathfinding: %dx%d navigation grid built from the map (%d solid, %d hazard cells)", w, h, solid, hazard);

	peakFrameMs = 0.0f;
	totalSearchMs = 0.0;
	totalSearches = 0;
	return true;
}

PathResult Pathfinding::RequestPath(const Cell& from, const Cell& to, NavMode mode, std::vector<Cell>& out)
{
	if (framePaths >= maxPathsPerFrame)
	{
		++frameDenied;
		return PathResult::NO_BUDGET;
	}

	using clock = std::chrono::steady_clock;
	const auto t0 = clock::now();

	int expanded = 0;
	const bool ok = grid.FindPath(from, to, mode, out, &expanded);

	const float ms = std::chrono::duration<float, std::milli>(clock::now() - t0).count();

	++framePaths;
	frameExpanded += expanded;
	frameMs += ms;
	totalSearchMs += ms;
	++totalSearches;

	return ok ? PathResult::OK : PathResult::NO_PATH;
}
