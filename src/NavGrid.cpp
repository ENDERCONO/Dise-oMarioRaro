#include "Pathfinding.h"

#include <algorithm>
#include <cmath>
#include <queue>

void NavGrid::Set(const std::vector<uint8_t>& c, int w, int h, int tw, int th)
{
	cells = c;
	width = w;
	height = h;
	tileW = tw > 0 ? tw : 32;
	tileH = th > 0 ? th : 32;

	const size_t n = (size_t)w * (size_t)h;
	if (cells.size() != n) cells.assign(n, NAV_FREE);

	gScore.assign(n, 0.0f);
	parent.assign(n, -1);
	seenStamp.assign(n, 0);
	closedStamp.assign(n, 0);
	stamp = 0;
}

void NavGrid::SetLimits(int maxExp, int maxFall)
{
	if (maxExp > 0) maxExpansions = maxExp;
	if (maxFall > 0) maxFallTiles = maxFall;
}

bool NavGrid::IsSolid(int x, int y) const
{
	if (!InBounds(x, y)) return true;
	return cells[(size_t)y * width + x] == NAV_SOLID;
}

bool NavGrid::IsHazard(int x, int y) const
{
	if (!InBounds(x, y)) return false;
	return cells[(size_t)y * width + x] == NAV_HAZARD;
}

bool NavGrid::IsWalkable(int x, int y) const
{
	if (!InBounds(x, y)) return false;
	return cells[(size_t)y * width + x] == NAV_FREE;
}

bool NavGrid::IsStandable(int x, int y) const
{
	return IsWalkable(x, y) && IsSolid(x, y + 1);
}

bool NavGrid::IsFlyable(int x, int y) const
{
	if (!InBounds(x, y)) return false;
	return cells[(size_t)y * width + x] != NAV_SOLID;
}

Cell NavGrid::WorldToCell(float px, float py) const
{
	Cell c;
	c.x = (int)std::floor(px / (float)tileW);
	c.y = (int)std::floor(py / (float)tileH);
	return c;
}

Vector2D NavGrid::CellToWorld(const Cell& c) const
{
	return Vector2D((c.x + 0.5f) * (float)tileW, (c.y + 0.5f) * (float)tileH);
}

bool NavGrid::FindStandableBelow(const Cell& c, int maxRows, Cell& out) const
{
	for (int r = 0; r <= maxRows; ++r)
	{
		const int y = c.y + r;
		if (!InBounds(c.x, y)) return false;
		if (IsSolid(c.x, y)) return false;          // something solid in the way (or we started inside it)
		if (IsHazard(c.x, y)) return false;         // would fall onto spikes / into a pit
		if (IsSolid(c.x, y + 1)) { out = { c.x, y }; return true; }
	}
	return false;
}

bool NavGrid::HasLineOfSight(const Vector2D& a, const Vector2D& b) const
{
	if (!IsValid()) return true;

	const float dx = b.getX() - a.getX();
	const float dy = b.getY() - a.getY();
	const float dist = std::sqrt(dx * dx + dy * dy);
	const float sample = (float)std::min(tileW, tileH) * 0.5f;   // never skips over a whole tile
	const int steps = (int)(dist / sample) + 1;

	for (int i = 1; i < steps; ++i)
	{
		const float t = (float)i / (float)steps;
		const Cell c = WorldToCell(a.getX() + dx * t, a.getY() + dy * t);
		if (IsSolid(c.x, c.y)) return false;
	}
	return true;
}

bool NavGrid::FindPath(const Cell& from, const Cell& to, NavMode mode, std::vector<Cell>& out, int* expanded) const
{
	out.clear();
	if (expanded) *expanded = 0;
	if (!IsValid()) return false;

	const bool walk = (mode == NavMode::WALK);
	auto usable = [&](int x, int y) { return walk ? IsStandable(x, y) : IsFlyable(x, y); };

	if (!usable(from.x, from.y) || !usable(to.x, to.y)) return false;
	if (from == to) { out.push_back(from); return true; }

	// A fresh stamp makes every entry of the scratch arrays "unseen" at once
	++stamp;
	if (stamp == 0)   // wrapped around: wipe once
	{
		std::fill(seenStamp.begin(), seenStamp.end(), 0u);
		std::fill(closedStamp.begin(), closedStamp.end(), 0u);
		stamp = 1;
	}

	struct QNode { float f; int idx; };
	struct Cmp { bool operator()(const QNode& a, const QNode& b) const { return a.f > b.f; } };
	std::priority_queue<QNode, std::vector<QNode>, Cmp> open;

	// Heuristics that never overestimate, so the path found is the cheapest.
	//  WALK: cost >= 1 per column crossed, falling costs extra -> |dx| is safe.
	//  FLY : octile distance (straight 1, diagonal 1.414).
	auto heuristic = [&](int x, int y) -> float
	{
		const float dx = (float)std::abs(x - to.x);
		const float dy = (float)std::abs(y - to.y);
		if (walk) return dx;
		return (dx + dy) + (1.41421356f - 2.0f) * std::min(dx, dy);
	};

	const int startIdx = from.y * width + from.x;
	const int goalIdx = to.y * width + to.x;

	gScore[startIdx] = 0.0f;
	parent[startIdx] = -1;
	seenStamp[startIdx] = stamp;
	open.push({ heuristic(from.x, from.y), startIdx });

	int visited = 0;
	bool found = false;

	auto relax = [&](int cx, int cy, int nx, int ny, float cost)
	{
		const int nIdx = ny * width + nx;
		if (closedStamp[nIdx] == stamp) return;
		const float g = gScore[cy * width + cx] + cost;
		if (seenStamp[nIdx] != stamp || g < gScore[nIdx])
		{
			seenStamp[nIdx] = stamp;
			gScore[nIdx] = g;
			parent[nIdx] = cy * width + cx;
			open.push({ g + heuristic(nx, ny), nIdx });
		}
	};

	while (!open.empty())
	{
		const QNode top = open.top();
		open.pop();

		if (closedStamp[top.idx] == stamp) continue;   // stale queue entry
		closedStamp[top.idx] = stamp;

		if (top.idx == goalIdx) { found = true; break; }
		if (++visited > maxExpansions) break;

		const int cx = top.idx % width;
		const int cy = top.idx / width;

		if (walk)
		{
			for (int dir = -1; dir <= 1; dir += 2)
			{
				const int nx = cx + dir;
				if (!IsWalkable(nx, cy)) continue;      // wall, spikes, or the map edge

				if (IsSolid(nx, cy + 1))
				{
					relax(cx, cy, nx, cy, 1.0f);        // plain step on the same level
				}
				else
				{
					// Nothing underneath: walk off the edge and fall to the first floor
					int r = cy + 1;
					bool landed = false;
					while (r - cy <= maxFallTiles)
					{
						if (!IsWalkable(nx, r)) break;  // spikes, pit or the map edge: not a safe fall
						if (IsSolid(nx, r + 1)) { landed = true; break; }
						++r;
					}
					if (landed) relax(cx, cy, nx, r, 1.0f + 0.5f * (float)(r - cy));
				}
			}
		}
		else
		{
			for (int dy = -1; dy <= 1; ++dy)
			{
				for (int dx = -1; dx <= 1; ++dx)
				{
					if (dx == 0 && dy == 0) continue;
					const int nx = cx + dx;
					const int ny = cy + dy;
					if (!IsFlyable(nx, ny)) continue;

					const bool diagonal = (dx != 0 && dy != 0);
					// No cutting corners: both neighbours the diagonal squeezes past must be open
					if (diagonal && (!IsFlyable(cx + dx, cy) || !IsFlyable(cx, cy + dy))) continue;

					relax(cx, cy, nx, ny, diagonal ? 1.41421356f : 1.0f);
				}
			}
		}
	}

	if (expanded) *expanded = visited;
	if (!found) return false;

	// Walk the parent links back from the goal
	for (int idx = goalIdx; idx != -1; idx = parent[idx])
		out.push_back({ idx % width, idx / width });
	std::reverse(out.begin(), out.end());
	return true;
}
