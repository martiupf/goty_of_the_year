#include "teleporterProjectile.h"

#include "collider.h"
#include "entityMesh.h"
#include "player.h"
#include "world.h"

TeleporterProjectile::TeleporterProjectile(Vector3 start_position, Vector3 initial_velocity,
    Player* owner, int owner_slot)
    : owner(owner), velocity(initial_velocity), owner_slot(owner_slot)
{
    model.setTranslation(start_position);
    is_collidable = false;
    collider_type = ColliderType::AABB_BOX;
    local_aabb.min = Vector3(-0.25f, -0.25f, -0.25f);
    local_aabb.max = Vector3(0.25f, 0.25f, 0.25f);

    Mesh* mesh = Mesh::Get("data/weapons/teleporter/projectile/projectile.obj");
    Material material;
    visual = new EntityMesh(mesh, material);
    visual->is_collidable = false;
    visual->cast_shadows = false;
    addChild(visual);
}

void TeleporterProjectile::update(float delta_time)
{
    lifetime -= delta_time;
    if (lifetime <= 0.0f) {
        if (owner)
            owner->clearTeleporterProjectile(this, owner_slot);
        destroy();
        return;
    }

    const Vector3 previous_position = model.getTranslation();
    model.setTranslation(previous_position + velocity * delta_time);
    const AABB projectile_aabb = getAABB();

    World* world = World::getInstance();
    if (world->root) {
        for (Entity* entity : world->root->children) {
            if (!entity || entity == this || entity == owner || !entity->is_collidable)
                continue;

            bool collided = false;
            if (entity->collider_type == ColliderType::AABB_BOX)
                collided = testAABBvsAABB(projectile_aabb, entity->getAABB());
            else if (entity->collider_type == ColliderType::CYLINDER)
                collided = testAABBvsCylinder(projectile_aabb, entity->getCylinder());
            else if (entity->collider_type == ColliderType::MESH)
                collided = testAABBvsMesh(projectile_aabb, dynamic_cast<EntityMesh*>(entity));

            if (collided) {
                model.setTranslation(previous_position);
                velocity = Vector3(0.0f, 0.0f, 0.0f);
                break;
            }
        }
    }

    Entity::update(delta_time);
}

void TeleporterProjectile::destroy()
{
    if (parent) {
        Entity* old_parent = parent;
        old_parent->removeChild(this);
    }
    delete this;
}

void TeleporterProjectile::render(Camera* camera)
{
    Entity::render(camera);
}
