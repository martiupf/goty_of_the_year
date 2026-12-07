#pragma once

#include "framework/entities/entity.h"
#include "game/entityMesh.h"
#include <cstdint>


class Weapon : public Entity {
public:

    enum WeaponType {
        DOUBLE_JUMPER,
        SWORD,
        FIREBALL_WAND,
        IMPULSE_GRENADE,
        HAMMER,
        BASEBALL_BAT,
        TELEPORTER
    };

    enum WeaponState {
        ON_GROUND,
        EQUIPPED
    };

    Texture* hud_icon = nullptr;

    WeaponType type;
    WeaponState state = ON_GROUND;
    int spawn_point_index = -1;
    std::uint64_t ground_spawn_order = 0;
    EntityMesh* visual = nullptr;
    Vector3 velocity = Vector3(0.0f, 0.0f, 0.0f);

    Weapon(WeaponType type);
    static std::vector<WeaponType> discoverAvailableTypes();
    static void preloadAssets(const std::vector<WeaponType>& types);

    void setOnGround(Vector3 position, Vector3 initial_velocity = Vector3(0.0f, 0.0f, 0.0f),
        int spawn_point_index = -1);
    void equip(Entity* owner);
    void update(float delta_time) override;
    void render(Camera* camera) override;
};