#pragma once

#include "Enemy.h"
#include <box2d/box2d.h>

// Walks along platforms, turns at ledges and walls, and when it has seen the
// player it follows an A* path that only uses what a walker can do: step sideways
// and walk off an edge to fall onto a lower platform. It cannot jump, so a player
// on a platform it cannot walk or fall to is out of its reach.
class WalkingEnemy : public Enemy
{
public:
	WalkingEnemy();
	virtual ~WalkingEnemy();

	const char* GetTypeName() const override { return "WalkingEnemy"; }

protected:
	void LoadExtraParameters() override;
	void CreateBody(int centerX, int centerY) override;
	NavMode GetNavMode() const override { return NavMode::WALK; }
	bool BuildPathRequest(const Player& player, Cell& from, Cell& to) override;
	void UpdatePatrol(float dt) override;
	void UpdateChase(float dt, const Player& player) override;
	void OnEnterPatrol() override;

private:
	Cell GetFeetCell() const;
	bool IsGrounded(const b2Vec2& velocity) const;

	float gravityScale = 3.0f;
	float maxFallSpeed = 14.0f;   // m/s

	float patrolDir = 1.0f;
	float patrolPause = 0.0f;     // s standing still after turning round
};
