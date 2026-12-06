#pragma once

#include "framework/entities/entity.h"

class EntityMesh;
class Player;

class HammerProjectile : public Entity {
public:
    EntityMesh* visual = nullptr;
    Player* owner = nullptr;
    Vector3 velocity;
    Vector3 spin_axis;
    float lifetime = 3.0f;
    float damage = 20.0f;
    float gravity = 18.0f;
    float spin_speed = 18.0f;

    HammerProjectile(Vector3 start_position, Vector3 initial_velocity,
        Vector3 forward, Player* owner);
    void update(float delta_time) override;
    void render(Camera* camera) override;

private:
    void destroy();
};
