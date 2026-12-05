#pragma once

#include "framework/entities/entity.h"
#include "game/entityMesh.h"

class Player;

class Fireball : public Entity {
public:
    EntityMesh* visual = nullptr;
    Player* owner = nullptr;

    Vector3 direction = Vector3(0.0f, 0.0f, 1.0f);
    float speed = 18.0f;
    float lifetime = 5.0f;
    float damage = 10.0f;

    Fireball(Vector3 start_pos, Vector3 dir, Player* owner_player);

    void update(float delta_time) override;
    void render(Camera* camera) override;
};