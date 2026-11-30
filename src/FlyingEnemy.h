#pragma once

#include "Enemy.h"

// Floats through open air. Patrols a stretch of sky, and once it has seen the
// player follows an A* path through the non-solid cells of the map (8 directions,
// no cutting corners), so it goes round walls instead of into them.
class FlyingEnemy : public Enemy
{
public:
	FlyingEnemy();
	virtual ~FlyingEnemy();

	const char* GetTypeName() const override { return "FlyingEnemy"; }

protected:
	void LoadExtraParameters() override;
	void CreateBody(int centerX, int centerY) override;
	NavMode GetNavMode() const override { return NavMode::FLY; }
	bool BuildPathRequest(const Player& player, Cell& from, Cell& to) override;
	void UpdatePatrol(float dt) override;
	void UpdateChase(float dt, const Player& player) override;
	void OnEnterPatrol() override;

private:
	float bobAmplitude = 0.5f;   // m/s peak vertical speed of the hover
	float bobFrequency = 3.0f;   // rad/s

	float bobTime = 0.0f;
	float patrolDir = 1.0f;
	float patrolPause = 0.0f;
};
