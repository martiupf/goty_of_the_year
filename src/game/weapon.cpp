#include "weapon.h"
#include "world.h"
#include "player.h"
#include "collider.h"
#include <filesystem>
#include <iostream>
#include <cstdint>

namespace {
std::uint64_t next_ground_spawn_order = 0;

bool isActiveMeleeWeapon(const Weapon* weapon, const Player* owner)
{
    if (!weapon || !owner || (weapon->type != Weapon::SWORD && weapon->type != Weapon::BASEBALL_BAT))
        return false;

    const int slot = owner->active_melee_weapon_slot;
    return slot >= 0 && slot < 2
        && owner->weapon_slots[slot] == weapon
        && owner->active_melee_weapon_type == weapon->type
        && owner->sword_time > 0.0f;
}

const char* getWeaponFolderName(Weapon::WeaponType type)
{
    switch (type)
    {
    case Weapon::DOUBLE_JUMPER:
        return "double_jumper";
    case Weapon::FIREBALL_WAND:
        return "fireball_wand";
    case Weapon::SWORD:
        return "sword";
    case Weapon::IMPULSE_GRENADE:
        return "impulse grenade";
    case Weapon::HAMMER:
        return "hammer";
    case Weapon::BASEBALL_BAT:
        return "baseball_bat";
    case Weapon::TELEPORTER:
        return "teleporter";
    }

    return nullptr;
}

std::string getWeaponModelPath(Weapon::WeaponType type)
{
    const char* folder_name = getWeaponFolderName(type);
    return folder_name
        ? std::string("data/weapons/") + folder_name + "/model/model.obj"
        : std::string();
}

std::string getWeaponIconPath(Weapon::WeaponType type)
{
    const char* folder_name = getWeaponFolderName(type);
    return folder_name
        ? std::string("data/weapons/") + folder_name + "/icon.png"
        : std::string();
}
}

Weapon::Weapon(WeaponType type)
    : type(type)
{
    const std::string model_path = getWeaponModelPath(type);
    const std::string icon_path = getWeaponIconPath(type);
    Mesh* mesh = model_path.empty() ? nullptr : Mesh::Get(model_path.c_str());
    hud_icon = icon_path.empty() ? nullptr : Texture::Get(icon_path.c_str());

    if (mesh) {
        local_aabb.min = mesh->box.center - mesh->box.halfsize;
        local_aabb.max = mesh->box.center + mesh->box.halfsize;
    }

    Material material;

    visual = new EntityMesh(mesh, material);
    visual->is_collidable = false;

    float weapon_scale = 1.0f;
    if (type == SWORD || type == BASEBALL_BAT)
        weapon_scale = 3.0f;
    else if (type == IMPULSE_GRENADE)
        weapon_scale = 0.65f;
    else if (type == HAMMER)
        weapon_scale = 0.55f;

    visual->model.scale(weapon_scale);

    if (mesh) {
        local_aabb.min = local_aabb.min * weapon_scale;
        local_aabb.max = local_aabb.max * weapon_scale;
    }

    addChild(visual);
}

std::vector<Weapon::WeaponType> Weapon::discoverAvailableTypes()
{
    std::vector<WeaponType> available_types;
    const std::filesystem::path weapons_directory("data/weapons");

    if (!std::filesystem::exists(weapons_directory) || !std::filesystem::is_directory(weapons_directory)) {
        std::cerr << "[ERROR] Weapons directory not found: " << weapons_directory.string() << std::endl;
        return available_types;
    }

    for (const auto& entry : std::filesystem::directory_iterator(weapons_directory)) {
        if (!entry.is_directory())
            continue;

        const std::string folder_name = entry.path().filename().string();
        const std::filesystem::path model_path = entry.path() / "model" / "model.obj";
        if (!std::filesystem::is_regular_file(model_path))
            continue;

        if (folder_name == "double_jumper")
            available_types.push_back(DOUBLE_JUMPER);
        else if (folder_name == "sword")
            available_types.push_back(SWORD);
        else if (folder_name == "fireball_wand")
            available_types.push_back(FIREBALL_WAND);
        else if (folder_name == "impulse grenade")
            available_types.push_back(IMPULSE_GRENADE);
        else if (folder_name == "hammer")
            available_types.push_back(HAMMER);
        else if (folder_name == "baseball_bat")
            available_types.push_back(BASEBALL_BAT);
        else if (folder_name == "teleporter")
            available_types.push_back(TELEPORTER);
        else
            std::cerr << "[WARNING] Weapon folder has no gameplay type: "
                << entry.path().string() << std::endl;
    }

    if (available_types.empty())
        std::cerr << "[WARNING] No supported weapons found in " << weapons_directory.string() << std::endl;

    return available_types;
}

void Weapon::preloadAssets(const std::vector<WeaponType>& types)
{
    for (WeaponType type : types) {
        const std::string model_path = getWeaponModelPath(type);
        const std::string icon_path = getWeaponIconPath(type);
        if (!model_path.empty())
            Mesh::Get(model_path.c_str());
        if (!icon_path.empty())
            Texture::Get(icon_path.c_str());
    }
}

void Weapon::setOnGround(Vector3 position, Vector3 initial_velocity, int spawn_point_index)
{
    state = ON_GROUND;
    velocity = initial_velocity;
    this->spawn_point_index = spawn_point_index;
    ground_spawn_order = next_ground_spawn_order++;
    model.setIdentity();
    model.setTranslation(position);
    if (visual) {
        visual->cast_shadows = true;
        visual->receive_blob_shadows = true;
    }
}

void Weapon::update(float delta_time)
{
    if (state != ON_GROUND) {
        Player* owner = dynamic_cast<Player*>(parent);
        if (isActiveMeleeWeapon(this, owner)) {
            Vector3 grip_point;
            if (visual && visual->mesh) {
                grip_point = Vector3(
                    (visual->mesh->aabb_min.x + visual->mesh->aabb_max.x) * 0.5f,
                    visual->mesh->aabb_min.y,
                    (visual->mesh->aabb_min.z + visual->mesh->aabb_max.z) * 0.5f);
            }

            Matrix44 grip_offset;
            grip_offset.setTranslation(grip_point * -3.0f);

            const float attack_duration = type == BASEBALL_BAT
                ? owner->BASEBALL_BAT_DURATION
                : owner->SWORD_DURATION;
            const float progress = clamp(1.0f - owner->sword_time / attack_duration);

            Matrix44 horizontal_orientation;
            horizontal_orientation.setRotation(-PI * 0.5f, Vector3(1.0f, 0.0f, 0.0f));

            Matrix44 swing_rotation;
            swing_rotation.setRotation(PI * 0.5f - PI * progress,
                Vector3(0.0f, 1.0f, 0.0f));

            Matrix44 fixed_pivot;
            fixed_pivot.setTranslation(Vector3(-0.35f, 1.25f, 0.15f));
            model = grip_offset * horizontal_orientation * swing_rotation * fixed_pivot;
        }
        else {
            model.setIdentity();
        }
        Entity::update(delta_time);
        return;
    }

    if (model.getTranslation().y <= Player::DEADZONE_Y) {
        if (parent) {
            parent->removeChild(this);
        }
        delete this;
        return;
    }

    const float GRAVITY = 48.0f;
    const float MAX_FALL_SPEED = -24.0f;

    velocity.y -= GRAVITY * delta_time;
    if (velocity.y < MAX_FALL_SPEED) {
        velocity.y = MAX_FALL_SPEED;
    }

    auto collidesWithMap = [this]() -> bool {
        if (!World::instance || !World::instance->root) return false;
        AABB my_aabb = getAABB();
        for (Entity* map_entity : World::instance->root->children) {
            if (!map_entity || map_entity == this || !map_entity->is_collidable)
                continue;

            if (dynamic_cast<Player*>(map_entity) || dynamic_cast<Weapon*>(map_entity))
                continue;

            if (map_entity->collider_type == ColliderType::AABB_BOX && testAABBvsAABB(my_aabb, map_entity->getAABB()))
                return true;
            if (map_entity->collider_type == ColliderType::CYLINDER && testAABBvsCylinder(my_aabb, map_entity->getCylinder()))
                return true;
            if (map_entity->collider_type == ColliderType::MESH) {
                EntityMesh* mesh_entity = dynamic_cast<EntityMesh*>(map_entity);
                if (testAABBvsMesh(my_aabb, mesh_entity))
                    return true;
            }
        }
        return false;
        };

    // Colisión eje X
    Vector3 pos = model.getTranslation();
    model.setTranslation(pos + Vector3(velocity.x * delta_time, 0.0f, 0.0f));
    if (collidesWithMap()) {
        model.setTranslation(pos);
        velocity.x = 0.0f;
    }

    // Colisión eje Z
    pos = model.getTranslation();
    model.setTranslation(pos + Vector3(0.0f, 0.0f, velocity.z * delta_time));
    if (collidesWithMap()) {
        model.setTranslation(pos);
        velocity.z = 0.0f;
    }

    // Colisión eje Y
    pos = model.getTranslation();
    model.setTranslation(pos + Vector3(0.0f, velocity.y * delta_time, 0.0f));
    if (collidesWithMap()) {
        model.setTranslation(pos);
        if (velocity.y < 0.0f) {
            // Fricción al apoyar en el suelo para que frene tras deslizarse un poco
            float damping = std::min(1.0f, 10.0f * delta_time);
            velocity.x *= (1.0f - damping);
            velocity.z *= (1.0f - damping);
        }
        velocity.y = 0.0f;
    }

    Entity::update(delta_time);
}

void Weapon::equip(Entity* owner)
{
    state = EQUIPPED;
    spawn_point_index = -1;
    if (visual) {
        visual->cast_shadows = false;
        visual->receive_blob_shadows = false;
    }

    model.setTranslation(Vector3(0.0f, 0.0f, 0.0f));
    owner->addChild(this);
}

void Weapon::render(Camera* camera)
{
    if (state == EQUIPPED) {
        Player* owner = dynamic_cast<Player*>(parent);
        if (!isActiveMeleeWeapon(this, owner))
            return;

        Entity::render(camera);
        return;
    }

    Entity::render(camera);

    if (!Entity::show_collision_debug || (World::instance && World::instance->is_shadow_pass))
        return;

    AABB box = getAABB();

    Vector3 corners[8] = {
        Vector3(box.min.x, box.min.y, box.min.z),
        Vector3(box.max.x, box.min.y, box.min.z),
        Vector3(box.max.x, box.min.y, box.max.z),
        Vector3(box.min.x, box.min.y, box.max.z),
        Vector3(box.min.x, box.max.y, box.min.z),
        Vector3(box.max.x, box.max.y, box.min.z),
        Vector3(box.max.x, box.max.y, box.max.z),
        Vector3(box.min.x, box.max.y, box.max.z)
    };

    int indices[12][2] = {
        {0,1}, {1,2}, {2,3}, {3,0},
        {4,5}, {5,6}, {6,7}, {7,4},
        {0,4}, {1,5}, {2,6}, {3,7}
    };

    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glColor3f(0.0f, 1.0f, 0.0f);

    glBegin(GL_LINES);
    for (int i = 0; i < 12; ++i) {
        glVertex3fv(&corners[indices[i][0]].x);
        glVertex3fv(&corners[indices[i][1]].x);
    }
    glEnd();

    glColor3f(1.0f, 1.0f, 1.0f);
}