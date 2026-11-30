#pragma once

#include "Entity.h"
#include "Animation.h"
#include "Pathfinding.h"

#include <SDL3/SDL.h>
#include <vector>

struct SDL_Texture;
class PhysBody;
class Player;

// Everything the two enemy types have in common: perception (patrol / chase),
// asking Pathfinding for a route, being stomped, hurting the player, the death
// animation, drawing and the F9 debug view.
//
// What differs lives in the two subclasses: WalkingEnemy and FlyingEnemy decide
// their own physics body, how they patrol, how they follow a path, and which
// kind of path (NavMode) they ask for.
class Enemy : public Entity
{
public:
	enum class State
	{
		PATROL,   // wandering, has not noticed the player
		CHASE,    // has seen the player and follows a path to them
		DYING,    // death animation playing; no body, cannot hurt anyone
		DEAD      // finished: kept in the EntityManager (so save/load can remember it) but invisible and inert
	};

	Enemy(EntityType type);
	virtual ~Enemy();

	bool Start() override;
	bool Update(float dt) override;
	bool Draw() override;
	bool CleanUp() override;

	// Stomped: play the death animation and the sound, remove the body
	void Kill();

	// --- Save / load ---
	void SetDeadFromSave();                                // silent: no animation, no sound
	void Revive(const Vector2D& pos, float newFacing);     // alive again at `pos`

	bool IsDead() const { return state == State::DYING || state == State::DEAD; }
	State GetState() const { return state; }
	const char* GetStateName() const;
	float GetFacing() const { return facing; }
	const std::vector<Cell>& GetPath() const { return path; }

	// "WalkingEnemy" / "FlyingEnemy": the same names the Tiled objects use
	virtual const char* GetTypeName() const = 0;

public:
	// Id of the Tiled object this enemy was spawned from. It does not change between
	// runs, which is what lets a save file say "enemy 4 is dead".
	int spawnId = -1;

protected:
	// ---- What a subclass provides ----
	virtual void LoadExtraParameters() {}
	virtual void CreateBody(int centerX, int centerY) = 0;
	virtual NavMode GetNavMode() const = 0;
	// The cells to path between right now. False = not a good moment to ask
	// (a walker that is mid-air, say).
	virtual bool BuildPathRequest(const Player& player, Cell& from, Cell& to) = 0;
	virtual void UpdatePatrol(float dt) = 0;
	virtual void UpdateChase(float dt, const Player& player) = 0;
	virtual void OnEnterPatrol() {}

	// ---- Shared helpers ----
	void StopBody();
	void DestroyBody();
	void SyncPositionFromBody();

	// Moves along `path`: skips the waypoints already reached, returns the one to head for
	// (false once the end has been reached)
	bool NextWaypoint(const Cell& currentCell, Cell& waypoint);

protected:
	PhysBody* pbody = nullptr;
	SDL_Texture* texture = nullptr;
	int texW = 32, texH = 32;
	int hitW = 22, hitH = 26;
	int drawOffsetY = 0;            // lines the sprite's feet up with the hitbox
	AnimationSet anims;

	State state = State::PATROL;
	float facing = 1.0f;            // 1 right, -1 left (the sprite art faces right)

	// config.xml
	float patrolSpeed = 1.0f;       // m/s
	float chaseSpeed = 2.2f;        // m/s
	float perceptionRange = 192.0f; // px: notices the player inside this
	float loseFactor = 1.4f;        // ...and gives up beyond range * loseFactor
	bool  useLineOfSight = true;    // walls block sight
	float loseSightTime = 1.5f;     // s the player may stay hidden before the enemy gives up
	float patrolRange = 160.0f;     // px each way from where the patrol started
	float repathInterval = 0.4f;    // s between path recalculations while chasing
	float deathDuration = 0.45f;    // s the death animation is shown

	// Runtime
	float sightLostTimer = 0.0f;
	float repathTimer = 0.0f;
	float deathTimer = 0.0f;
	float patrolOriginX = 0.0f;
	std::vector<Cell> path;
	size_t pathIndex = 0;

private:
	void UpdatePerception(const Player& player, float dt);
	void UpdateRepath(const Player& player, float dt);
	void UpdateAnimation();
	void CheckPlayerContact(Player& player);
	void EnterChase();
	void EnterPatrol();
	void DrawDebug();
};
