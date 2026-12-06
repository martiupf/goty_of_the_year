#pragma once

#include "framework/entities/entity.h"

class EntityMesh;
class Player;

class TeleporterProjectile : public Entity {
public:
    EntityMesh* visual = nullptr;
    Player* owner = nullptr;
    Vector3 velocity;
    int owner_slot = -1;
    float lifetime = 5.0f;

    TeleporterProjectile(Vector3 start_position, Vector3 initial_velocity,
        Player* owner, int owner_slot);
    void update(float delta_time) override;
    void render(Camera* camera) override;
    void destroy();
};
