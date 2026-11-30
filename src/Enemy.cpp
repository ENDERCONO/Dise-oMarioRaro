#include "Enemy.h"
#include "Engine.h"
#include "Scene.h"
#include "Player.h"
#include "Textures.h"
#include "Render.h"
#include "Physics.h"
#include "Pathfinding.h"
#include "Log.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>

Enemy::Enemy(EntityType type) : Entity(type)
{
}

Enemy::~Enemy()
{
}

bool Enemy::Start()
{
	Engine& engine = Engine::GetInstance();

	// Everything below comes from this enemy's own section of config.xml
	texture = engine.textures->Load(parameters.child("texture").attribute("path").as_string());

	texW = parameters.child("frame").attribute("width").as_int(32);
	texH = parameters.child("frame").attribute("height").as_int(32);
	hitW = parameters.child("hitbox").attribute("width").as_int(22);
	hitH = parameters.child("hitbox").attribute("height").as_int(26);
	// By default the sprite's feet line up with the bottom of the hitbox; a flyer sets offsetY="0" to be centred
	drawOffsetY = parameters.child("frame").attribute("offsetY").as_int((hitH - texH) / 2);

	// The first tile id of each clip in the TSX (one clip per row; the ids depend on the sheet's column count)
	pugi::xml_node animNode = parameters.child("animations");
	anims.LoadFromTSX(animNode.attribute("tsx").as_string(),
		{ {animNode.attribute("idle").as_int(0), "idle"},
		  {animNode.attribute("move").as_int(8), "move"},
		  {animNode.attribute("die").as_int(16), "die"} });
	anims.SetCurrent("idle");

	pugi::xml_node movement = parameters.child("movement");
	patrolSpeed = movement.attribute("patrolSpeed").as_float(patrolSpeed);
	chaseSpeed = movement.attribute("chaseSpeed").as_float(chaseSpeed);

	pugi::xml_node perception = parameters.child("perception");
	perceptionRange = perception.attribute("range").as_float(perceptionRange);
	loseFactor = perception.attribute("loseFactor").as_float(loseFactor);
	useLineOfSight = perception.attribute("lineOfSight").as_bool(useLineOfSight);
	loseSightTime = perception.attribute("loseSightTime").as_float(loseSightTime);

	patrolRange = parameters.child("patrol").attribute("range").as_float(patrolRange);
	repathInterval = parameters.child("repath").attribute("interval").as_float(repathInterval);
	deathDuration = parameters.child("death").attribute("duration").as_float(deathDuration);

	LoadExtraParameters();

	CreateBody((int)position.getX(), (int)position.getY());
	patrolOriginX = position.getX();
	state = State::PATROL;

	return true;
}

bool Enemy::Update(float dt)
{
	if (state == State::DEAD) return true;

	// A long stall (window drag, breakpoint) must not turn into one giant logic step
	const float step = std::min(dt, 0.1f);

	if (state == State::DYING)
	{
		anims.Update(dt);
		deathTimer -= step;
		if (deathTimer <= 0.0f && anims.IsCurrentFinished()) state = State::DEAD;
		else if (deathTimer <= -1.0f) state = State::DEAD;   // safety net if the clip never ends
		if (state == State::DEAD) renderable = false;
		return true;
	}

	Player* player = Engine::GetInstance().scene->GetPlayer();

	if (player != nullptr) UpdatePerception(*player, step);

	if (state == State::CHASE && player != nullptr)
	{
		UpdateRepath(*player, step);
		UpdateChase(step, *player);
	}
	else
	{
		UpdatePatrol(step);
	}

	SyncPositionFromBody();
	UpdateAnimation();
	anims.Update(dt);

	if (player != nullptr) CheckPlayerContact(*player);

	return true;
}

// ---------------------------------------------------------------------------
// Perception: patrol until the player comes close, chase, give up when they get away
// ---------------------------------------------------------------------------
void Enemy::UpdatePerception(const Player& player, float dt)
{
	if (player.IsDead())
	{
		if (state == State::CHASE) EnterPatrol();
		return;
	}

	const float dx = player.position.getX() - position.getX();
	const float dy = player.position.getY() - position.getY();
	const float dist = std::sqrt(dx * dx + dy * dy);

	const NavGrid& grid = Engine::GetInstance().pathfinding->Grid();

	// Sees the player: close enough and (if line of sight is on) no wall in between
	const bool visible = dist <= perceptionRange &&
		(!useLineOfSight || grid.HasLineOfSight(position, player.position));

	if (state == State::PATROL)
	{
		if (visible) EnterChase();
	}
	else if (state == State::CHASE)
	{
		// Leaving is harder than noticing (loseFactor > 1), so an enemy right
		// at the edge of its range does not flip between the two states
		if (dist > perceptionRange * loseFactor)
		{
			EnterPatrol();
		}
		else if (useLineOfSight)
		{
			if (visible) sightLostTimer = 0.0f;
			else
			{
				sightLostTimer += dt;
				if (sightLostTimer > loseSightTime) EnterPatrol();
			}
		}
	}
}

void Enemy::EnterChase()
{
	state = State::CHASE;
	sightLostTimer = 0.0f;
	repathTimer = 0.0f;       // path right away
	path.clear();
	pathIndex = 0;
}

void Enemy::EnterPatrol()
{
	state = State::PATROL;
	path.clear();
	pathIndex = 0;
	patrolOriginX = position.getX();   // patrol around the place where it lost the player
	OnEnterPatrol();
}

// ---------------------------------------------------------------------------
// Pathfinding: from the enemy's tile to the player's, recalculated as the player moves
// ---------------------------------------------------------------------------
void Enemy::UpdateRepath(const Player& player, float dt)
{
	repathTimer -= dt;
	if (repathTimer > 0.0f) return;

	Cell from, to;
	if (!BuildPathRequest(player, from, to))
	{
		repathTimer = 0.05f;   // not a good moment (e.g. in mid-air): look again very soon
		return;
	}

	std::vector<Cell> newPath;
	const PathResult result = Engine::GetInstance().pathfinding->RequestPath(from, to, GetNavMode(), newPath);

	if (result == PathResult::NO_BUDGET) return;   // this frame's budget is spent: stay due, ask again next frame

	repathTimer = repathInterval;
	if (result == PathResult::OK)
	{
		path = newPath;
		pathIndex = 0;
	}
	else
	{
		path.clear();     // no route to the player from here
		pathIndex = 0;
	}
}

bool Enemy::NextWaypoint(const Cell& currentCell, Cell& waypoint)
{
	if (path.empty()) return false;

	// If the enemy is already standing on a later cell of the path, jump ahead to it
	for (size_t i = path.size(); i-- > pathIndex; )
	{
		if (path[i] == currentCell) { pathIndex = i + 1; break; }
	}

	if (pathIndex >= path.size()) return false;   // reached the end

	waypoint = path[pathIndex];
	return true;
}

// ---------------------------------------------------------------------------
// The player touching the enemy: from above = stomp, anything else = hurt
// ---------------------------------------------------------------------------
void Enemy::CheckPlayerContact(Player& player)
{
	if (player.IsDead()) return;

	const float overlapX = (player.hitW + hitW) * 0.5f - std::fabs(player.position.getX() - position.getX());
	const float overlapY = (player.hitH + hitH) * 0.5f - std::fabs(player.position.getY() - position.getY());
	if (overlapX <= 0.0f || overlapY <= 0.0f) return;

	const float playerFeet = player.position.getY() + player.hitH * 0.5f;
	const float enemyTop = position.getY() - hitH * 0.5f;
	const float vy = Engine::GetInstance().physics->GetYVelocity(player.pbody);   // +y is down

	// The player's feet are in the top part of the enemy and the player is not
	// shooting upwards: that is a jump on top of it
	const bool fromAbove = (playerFeet - enemyTop) <= hitH * 0.6f && vy > -1.0f;

	if (fromAbove)
	{
		Kill();
		player.Bounce();
	}
	else if (!player.IsInvulnerable())
	{
		player.Die();
	}
}

// ---------------------------------------------------------------------------
// Dying, dead, and coming back to life (F6)
// ---------------------------------------------------------------------------
void Enemy::Kill()
{
	if (IsDead()) return;

	state = State::DYING;
	deathTimer = deathDuration;
	anims.SetCurrent("die");
	path.clear();
	pathIndex = 0;
	DestroyBody();                                  // a dying enemy collides with nothing
	Engine::GetInstance().scene->OnEnemyKilled();   // sound
	LOG("Enemy %d (%s) killed", spawnId, GetTypeName());
}

void Enemy::SetDeadFromSave()
{
	DestroyBody();
	state = State::DEAD;
	renderable = false;
	path.clear();
	pathIndex = 0;
}

void Enemy::Revive(const Vector2D& pos, float newFacing)
{
	position = pos;
	facing = (newFacing < 0.0f) ? -1.0f : 1.0f;

	if (pbody == nullptr)
	{
		CreateBody((int)pos.getX(), (int)pos.getY());
	}
	else
	{
		pbody->SetPosition((int)pos.getX(), (int)pos.getY());
		StopBody();
	}

	state = State::PATROL;
	renderable = true;
	sightLostTimer = 0.0f;
	repathTimer = 0.0f;
	patrolOriginX = pos.getX();
	path.clear();
	pathIndex = 0;
	anims.SetCurrent("idle");
	OnEnterPatrol();
}

void Enemy::StopBody()
{
	if (pbody != nullptr) Engine::GetInstance().physics->SetLinearVelocity(pbody, 0.0f, 0.0f);
}

void Enemy::DestroyBody()
{
	if (pbody != nullptr)
	{
		pbody->listener = nullptr;
		Engine::GetInstance().physics->DeletePhysBody(pbody);
		pbody = nullptr;
	}
}

void Enemy::SyncPositionFromBody()
{
	if (pbody == nullptr) return;
	int x, y;
	pbody->GetPosition(x, y);
	position.setX((float)x);
	position.setY((float)y);
}

void Enemy::UpdateAnimation()
{
	if (pbody == nullptr) return;
	const b2Vec2 v = Engine::GetInstance().physics->GetLinearVelocity(pbody);
	const bool moving = std::fabs(v.x) > 0.15f || (std::fabs(v.y) > 0.4f && GetNavMode() == NavMode::FLY);
	anims.SetCurrent(moving ? "move" : "idle");
}

const char* Enemy::GetStateName() const
{
	switch (state)
	{
	case State::PATROL: return "PATROL";
	case State::CHASE:  return "CHASE";
	case State::DYING:  return "DYING";
	case State::DEAD:   return "DEAD";
	}
	return "?";
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
bool Enemy::Draw()
{
	const SDL_Rect frame = anims.GetCurrentFrame();
	const SDL_FlipMode flip = (facing < 0.0f) ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE;

	Engine::GetInstance().render->DrawTexture(texture,
		(int)position.getX() - texW / 2, (int)position.getY() - texH / 2 + drawOffsetY,
		&frame, 1.0f, 0.0, INT_MAX, INT_MAX, flip);

	if (Engine::GetInstance().physics->IsDebug()) DrawDebug();

	return true;
}

// F9: what this enemy is thinking. The path it is following is drawn live: it is
// recalculated while chasing, so it changes as the player moves.
void Enemy::DrawDebug()
{
	Engine& engine = Engine::GetInstance();
	Render* render = engine.render.get();
	const NavGrid& grid = engine.pathfinding->Grid();

	const bool chasing = (state == State::CHASE);
	// Walkers draw in amber, flyers in magenta
	const bool walker = (GetNavMode() == NavMode::WALK);
	const Uint8 r = 255;
	const Uint8 g = walker ? 220 : 80;
	const Uint8 b = walker ? 40 : 255;

	// Perception range: yellow while patrolling, red while chasing
	render->DrawCircle((int)position.getX(), (int)position.getY(), (int)perceptionRange,
		255, chasing ? 60 : 230, chasing ? 60 : 80, 110);

	// The path: a line through the centre of every cell, a dot on each cell.
	// Cells already passed are dimmer.
	if (chasing && !path.empty())
	{
		Vector2D prev = position;
		for (size_t i = 0; i < path.size(); ++i)
		{
			const Vector2D p = grid.CellToWorld(path[i]);
			const Uint8 a = (i < pathIndex) ? 70 : 255;

			render->DrawLine((int)prev.getX(), (int)prev.getY(), (int)p.getX(), (int)p.getY(), r, g, b, a);
			SDL_Rect dot = { (int)p.getX() - 3, (int)p.getY() - 3, 6, 6 };
			render->DrawRectangle(dot, r, g, b, a, true);

			prev = p;
		}
	}

	// State label above the enemy (screen space, so add the camera by hand)
	char label[48];
	std::snprintf(label, sizeof(label), "#%d %s", spawnId, GetStateName());
	render->DrawDebugText(label,
		(int)(position.getX() + render->camera.x) - 30,
		(int)(position.getY() + render->camera.y) - hitH - 22,
		r, g, b, 1.0f);
}

bool Enemy::CleanUp()
{
	DestroyBody();

	if (texture != nullptr)
	{
		Engine::GetInstance().textures->UnLoad(texture);
		texture = nullptr;
	}
	return true;
}
