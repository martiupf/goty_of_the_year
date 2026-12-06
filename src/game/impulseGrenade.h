#pragma once

#include "framework/entities/entity.h"

class EntityMesh;
class Player;

class ImpulseGrenade : public Entity {
public:
    EntityMesh* visual = nullptr;
    Player* owner = nullptr;
    Vector3 velocity;
    float explosion_time = 0.2f;
    float blast_radius = 6.0f;
    float blast_damage = 30.0f;
    bool exploded = false;

    ImpulseGrenade(Vector3 start_position, Vector3 initial_velocity, Player* owner);
    void detonate();
    void update(float delta_time) override;
    void render(Camera* camera) override;

private:
    void explode();
    void destroy();
};
