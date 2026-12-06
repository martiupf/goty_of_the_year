#include "weapon.h"
#include "world.h"
#include "player.h"
#include "collider.h"
#include <filesystem>
#include <iostream>

namespace {
const char* getWeaponModelPath(Weapon::WeaponType type)
{
    switch (type)
    {
    case Weapon::DOUBLE_JUMPER:
        return "data/weapons/double_jumper/model/model.obj";
    case Weapon::FIREBALL_WAND:
        return "data/weapons/fireball_wand/model/model.obj";
    case Weapon::SWORD:
        return "data/weapons/sword/model/model.obj";
    case Weapon::IMPULSE_GRENADE:
        return "data/weapons/impulse grenade/model/model.obj";
    }

    return nullptr;
}

const char* getWeaponIconPath(Weapon::WeaponType type)
{
    switch (type)
    {
    case Weapon::DOUBLE_JUMPER:
        return "data/weapons/double_jumper/icon.png";
    case Weapon::FIREBALL_WAND:
        return "data/weapons/fireball_wand/icon.png";
    case Weapon::SWORD:
        return "data/weapons/sword/icon.png";
    case Weapon::IMPULSE_GRENADE:
        return "data/textures/missing.tga";
    }

    return nullptr;
}
}

Weapon::Weapon(WeaponType type)
    : type(type)
{
    const char* model_path = getWeaponModelPath(type);
    const char* icon_path = getWeaponIconPath(type);
    Mesh* mesh = model_path ? Mesh::Get(model_path) : nullptr;
    hud_icon = icon_path ? Texture::Get(icon_path) : nullptr;

    if (mesh) {
        local_aabb.min = mesh->box.center - mesh->box.halfsize;
        local_aabb.max = mesh->box.center + mesh->box.halfsize;
    }

    Material material;

    visual = new EntityMesh(mesh, material);
    visual->is_collidable = false;

    float weapon_scale = 1.0f;

    if (type == SWORD)
        weapon_scale = 3.0f;
    else if (type == IMPULSE_GRENADE)
        weapon_scale = 0.65f;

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
        const char* model_path = getWeaponModelPath(type);
        const char* icon_path = getWeaponIconPath(type);
        if (model_path)
            Mesh::Get(model_path);
        if (icon_path)
            Texture::Get(icon_path);
    }
}

void Weapon::setOnGround(Vector3 position, Vector3 initial_velocity, int spawn_point_index)
{
    state = ON_GROUND;
    velocity = initial_velocity;
    this->spawn_point_index = spawn_point_index;
    model.setTranslation(position);
    if (visual) {
        visual->cast_shadows = true;
        visual->receive_blob_shadows = true;
    }
}

void Weapon::update(float delta_time)
{
    if (state != ON_GROUND) {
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

void Weapon::equip(Entity* owner, int slot)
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
    if (state == EQUIPPED)
        return;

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