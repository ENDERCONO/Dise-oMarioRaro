#include "WalkingEnemy.h"
#include "Engine.h"
#include "Player.h"
#include "Physics.h"
#include "Pathfinding.h"
#include "Log.h"

#include <algorithm>
#include <cmath>

WalkingEnemy::WalkingEnemy() : Enemy(EntityType::WALKING_ENEMY)
{
	name = "WalkingEnemy";
}

WalkingEnemy::~WalkingEnemy()
{
}

void WalkingEnemy::LoadExtraParameters()
{
	gravityScale = parameters.child("movement").attribute("gravityScale").as_float(gravityScale);
	maxFallSpeed = parameters.child("movement").attribute("maxFallSpeed").as_float(maxFallSpeed);
}

void WalkingEnemy::CreateBody(int centerX, int centerY)
{
	Physics* physics = Engine::GetInstance().physics.get();

	// A capsule with fixed rotation, like the player: it does not tip over and
	// glides over the seams between tile colliders
	pbody = physics->CreateCapsule(centerX, centerY, hitW, hitH, bodyType::DYNAMIC);

	b2ShapeId shapes[4];
	const int shapeCount = b2Body_GetShapes(pbody->body, shapes, 4);
	for (int i = 0; i < shapeCount; ++i) b2Shape_SetFriction(shapes[i], 0.0f);   // velocity.x is set every frame
	b2Body_EnableSleep(pbody->body, false);
	b2Body_SetGravityScale(pbody->body, gravityScale);

	// Collides with the level only: it never shoves the player or other enemies.
	// Touching the player is handled in Enemy::CheckPlayerContact.
	physics->SetCollisionFilter(pbody, CAT_ENEMY, CAT_DEFAULT);
	physics->SetDebugColor(pbody, 0xFF9900);   // amber in the F9 view

	pbody->listener = this;
	pbody->ctype = ColliderType::ENEMY;
}

void WalkingEnemy::OnEnterPatrol()
{
	patrolDir = facing;
	patrolPause = 0.0f;
}

// The cell its feet are in. The 3 px lift keeps it from reading the cell below
// when the body sinks a fraction into the floor.
Cell WalkingEnemy::GetFeetCell() const
{
	const NavGrid& grid = Engine::GetInstance().pathfinding->Grid();
	return grid.WorldToCell(position.getX(), position.getY() + hitH * 0.5f - 3.0f);
}

bool WalkingEnemy::IsGrounded(const b2Vec2& velocity) const
{
	const NavGrid& grid = Engine::GetInstance().pathfinding->Grid();
	const Cell cell = GetFeetCell();
	return grid.IsSolid(cell.x, cell.y + 1) && std::fabs(velocity.y) < 0.6f;
}

// ---------------------------------------------------------------------------
// Patrol: walk until a wall or the end of the platform, turn round, repeat
// ---------------------------------------------------------------------------
void WalkingEnemy::UpdatePatrol(float dt)
{
	Physics* physics = Engine::GetInstance().physics.get();
	const NavGrid& grid = Engine::GetInstance().pathfinding->Grid();

	b2Vec2 v = physics->GetLinearVelocity(pbody);
	if (v.y > maxFallSpeed) v.y = maxFallSpeed;

	if (!IsGrounded(v))
	{
		v.x = 0.0f;                                 // in the air: just fall
		physics->SetLinearVelocity(pbody, v);
		return;
	}

	if (patrolPause > 0.0f)
	{
		patrolPause -= dt;
		v.x = 0.0f;
		physics->SetLinearVelocity(pbody, v);
		return;
	}

	// Look at the cell just in front of the leading edge of the body
	const float frontX = position.getX() + patrolDir * (hitW * 0.5f + 3.0f);
	const float feetY = position.getY() + hitH * 0.5f - 3.0f;
	const Cell ahead = grid.WorldToCell(frontX, feetY);

	const bool wall = !grid.IsWalkable(ahead.x, ahead.y);       // solid, spikes or the map edge
	const bool ledge = !grid.IsSolid(ahead.x, ahead.y + 1);     // nothing to stand on there
	const bool tooFar = (position.getX() - patrolOriginX) * patrolDir > patrolRange;

	if (wall || ledge || tooFar)
	{
		patrolDir = -patrolDir;
		patrolPause = 0.3f;
		v.x = 0.0f;
	}
	else
	{
		v.x = patrolDir * patrolSpeed;
	}

	facing = patrolDir;
	physics->SetLinearVelocity(pbody, v);
}

// ---------------------------------------------------------------------------
// Chase
// ---------------------------------------------------------------------------
bool WalkingEnemy::BuildPathRequest(const Player& player, Cell& from, Cell& to)
{
	const NavGrid& grid = Engine::GetInstance().pathfinding->Grid();

	// Start: the cell it stands in. In mid-air there is nothing to path from yet.
	Cell start = GetFeetCell();
	if (!grid.IsStandable(start.x, start.y))
	{
		Cell below;
		if (!grid.FindStandableBelow(start, 2, below)) return false;   // keep the old path while it falls
		start = below;
	}

	// Goal: the cell the player stands in, or, if the player is jumping, the
	// first floor underneath them
	const Cell playerCell = grid.WorldToCell(player.position.getX(), player.position.getY() + player.hitH * 0.5f - 3.0f);
	Cell goal = playerCell;
	if (!grid.IsStandable(goal.x, goal.y))
	{
		if (!grid.FindStandableBelow(playerCell, 40, goal))
		{
			path.clear();       // over a pit: nowhere to walk to
			pathIndex = 0;
			return false;
		}
	}

	from = start;
	to = goal;
	return true;
}

void WalkingEnemy::UpdateChase(float dt, const Player& player)
{
	Physics* physics = Engine::GetInstance().physics.get();
	const NavGrid& grid = Engine::GetInstance().pathfinding->Grid();

	b2Vec2 v = physics->GetLinearVelocity(pbody);
	if (v.y > maxFallSpeed) v.y = maxFallSpeed;

	// Which x to head for: the next waypoint of the path; after the last
	// one, the player themselves. No path at all: stay put and watch.
	float targetX = position.getX();
	bool moving = false;

	Cell waypoint;
	if (NextWaypoint(GetFeetCell(), waypoint))
	{
		targetX = grid.CellToWorld(waypoint).getX();
		moving = true;
	}
	else if (!path.empty())
	{
		targetX = player.position.getX();
		moving = true;
	}

	if (moving)
	{
		// Speed that arrives exactly this frame if it is close, capped at the chase
		// speed. m/s in Box2D, so it is the same at any frame rate.
		const float dx = targetX - position.getX();
		const float safeDt = std::max(dt, 1.0f / 240.0f);
		v.x = std::clamp(dx * METER_PER_PIXEL / safeDt, -chaseSpeed, chaseSpeed);
		if (std::fabs(dx) < 1.0f) v.x = 0.0f;
		else facing = (dx > 0.0f) ? 1.0f : -1.0f;
	}
	else
	{
		v.x = 0.0f;
		facing = (player.position.getX() >= position.getX()) ? 1.0f : -1.0f;
	}

	physics->SetLinearVelocity(pbody, v);
}
