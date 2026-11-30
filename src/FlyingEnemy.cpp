#include "FlyingEnemy.h"
#include "Engine.h"
#include "Player.h"
#include "Physics.h"
#include "Pathfinding.h"
#include "Log.h"

#include <algorithm>
#include <cmath>

FlyingEnemy::FlyingEnemy() : Enemy(EntityType::FLYING_ENEMY)
{
	name = "FlyingEnemy";
}

FlyingEnemy::~FlyingEnemy()
{
}

void FlyingEnemy::LoadExtraParameters()
{
	bobAmplitude = parameters.child("movement").attribute("bobAmplitude").as_float(bobAmplitude);
	bobFrequency = parameters.child("movement").attribute("bobFrequency").as_float(bobFrequency);
}

void FlyingEnemy::CreateBody(int centerX, int centerY)
{
	Physics* physics = Engine::GetInstance().physics.get();

	// A circle with no gravity: it hovers, and still collides with the level
	pbody = physics->CreateCircle(centerX, centerY, hitW / 2, bodyType::DYNAMIC);

	b2ShapeId shapes[4];
	const int shapeCount = b2Body_GetShapes(pbody->body, shapes, 4);
	for (int i = 0; i < shapeCount; ++i) b2Shape_SetFriction(shapes[i], 0.0f);
	b2Body_EnableSleep(pbody->body, false);
	b2Body_SetFixedRotation(pbody->body, true);
	b2Body_SetGravityScale(pbody->body, 0.0f);

	physics->SetCollisionFilter(pbody, CAT_ENEMY, CAT_DEFAULT);
	physics->SetDebugColor(pbody, 0xFF55FF);   // magenta in the F9 view

	pbody->listener = this;
	pbody->ctype = ColliderType::ENEMY;
}

void FlyingEnemy::OnEnterPatrol()
{
	patrolDir = facing;
	patrolPause = 0.0f;
}

// ---------------------------------------------------------------------------
// Patrol: drift sideways with a gentle bob, turn at walls
// ---------------------------------------------------------------------------
void FlyingEnemy::UpdatePatrol(float dt)
{
	Physics* physics = Engine::GetInstance().physics.get();
	const NavGrid& grid = Engine::GetInstance().pathfinding->Grid();

	bobTime += dt;
	const float bob = std::cos(bobTime * bobFrequency) * bobAmplitude;

	if (patrolPause > 0.0f)
	{
		patrolPause -= dt;
		physics->SetLinearVelocity(pbody, 0.0f, bob);
		return;
	}

	const Cell ahead = grid.WorldToCell(position.getX() + patrolDir * (hitW * 0.5f + 6.0f), position.getY());
	const bool blocked = !grid.IsFlyable(ahead.x, ahead.y);
	const bool tooFar = (position.getX() - patrolOriginX) * patrolDir > patrolRange;

	if (blocked || tooFar)
	{
		patrolDir = -patrolDir;
		patrolPause = 0.25f;
		physics->SetLinearVelocity(pbody, 0.0f, bob);
	}
	else
	{
		physics->SetLinearVelocity(pbody, patrolDir * patrolSpeed, bob);
	}

	facing = patrolDir;
}

// ---------------------------------------------------------------------------
// Chase
// ---------------------------------------------------------------------------
bool FlyingEnemy::BuildPathRequest(const Player& player, Cell& from, Cell& to)
{
	const NavGrid& grid = Engine::GetInstance().pathfinding->Grid();

	from = grid.WorldToCell(position.getX(), position.getY());
	to = grid.WorldToCell(player.position.getX(), player.position.getY());

	// Pressed into a wall corner by the physics: nothing sensible to path from this frame
	if (!grid.IsFlyable(from.x, from.y) || !grid.IsFlyable(to.x, to.y)) return false;
	return true;
}

void FlyingEnemy::UpdateChase(float dt, const Player& player)
{
	Physics* physics = Engine::GetInstance().physics.get();
	const NavGrid& grid = Engine::GetInstance().pathfinding->Grid();

	bobTime += dt;
	const float safeDt = std::max(dt, 1.0f / 240.0f);

	// Waypoint 0 is the cell it is already in: head for the next one
	if (pathIndex == 0 && path.size() > 1) pathIndex = 1;

	// A waypoint counts as reached when the body is within a step of its centre.
	// The step is how far it moves in one frame, so a slow frame rate cannot
	// make it overshoot and circle round a waypoint.
	const float stepPx = chaseSpeed * PIXELS_PER_METER * safeDt;
	const float reach = std::max(6.0f, stepPx * 1.2f);

	while (pathIndex < path.size())
	{
		const Vector2D c = grid.CellToWorld(path[pathIndex]);
		const float dx = c.getX() - position.getX();
		const float dy = c.getY() - position.getY();
		if (std::sqrt(dx * dx + dy * dy) < reach) ++pathIndex;
		else break;
	}

	Vector2D target = position;
	bool moving = false;

	if (pathIndex < path.size())
	{
		target = grid.CellToWorld(path[pathIndex]);
		moving = true;
	}
	else if (!path.empty())
	{
		target = player.position;     // end of the path: close in on the player themselves
		moving = true;
	}

	b2Vec2 v = { 0.0f, 0.0f };
	if (moving)
	{
		const float dx = target.getX() - position.getX();
		const float dy = target.getY() - position.getY();
		const float dist = std::sqrt(dx * dx + dy * dy);

		if (dist > 0.5f)
		{
			// Speed that arrives exactly this frame if close, capped at the chase speed (m/s)
			const float speed = std::min(chaseSpeed, dist * METER_PER_PIXEL / safeDt);
			v.x = dx / dist * speed;
			v.y = dy / dist * speed;
			if (std::fabs(dx) > 1.0f) facing = (dx > 0.0f) ? 1.0f : -1.0f;
		}
	}
	else
	{
		// No route to the player: hover and keep an eye on them
		v.y = std::cos(bobTime * bobFrequency) * bobAmplitude;
		facing = (player.position.getX() >= position.getX()) ? 1.0f : -1.0f;
	}

	physics->SetLinearVelocity(pbody, v);
}
