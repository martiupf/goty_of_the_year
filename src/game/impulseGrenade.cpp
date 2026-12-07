#include "impulseGrenade.h"

#include "collider.h"
#include "entityMesh.h"
#include "player.h"
#include "world.h"

ImpulseGrenade::ImpulseGrenade(Vector3 start_position, Vector3 initial_velocity, Player* owner)
    : owner(owner), velocity(initial_velocity)
{
    model.setTranslation(start_position);
    is_collidable = false;
    collider_type = ColliderType::AABB_BOX;
    local_aabb.min = Vector3(-0.3f, -0.3f, -0.3f);
    local_aabb.max = Vector3(0.3f, 0.3f, 0.3f);

    Mesh* mesh = Mesh::Get("data/weapons/impulse grenade/model/model.obj");
    Material material;
    visual = new EntityMesh(mesh, material);
    visual->is_collidable = false;
    visual->cast_shadows = false;
    visual->model.scale(0.5f);
    visual->model.setTranslation(Vector3(0.0f, -0.3f, 0.0f));
    addChild(visual);
}

void ImpulseGrenade::update(float delta_time)
{
    if (exploded) {
        explosion_time -= delta_time;
        if (explosion_time <= 0.0f)
            destroy();
        return;
    }

    const Vector3 previous_position = model.getTranslation();
    model.setTranslation(previous_position + velocity * delta_time);
    const AABB grenade_aabb = getAABB();

    World* world = World::getInstance();
    if (world->root) {
        for (Entity* entity : world->root->children) {
            if (!entity || entity == this || entity == owner || !entity->is_collidable)
                continue;

            bool collided = false;
            if (entity->collider_type == ColliderType::AABB_BOX)
                collided = testAABBvsAABB(grenade_aabb, entity->getAABB());
            else if (entity->collider_type == ColliderType::CYLINDER)
                collided = testAABBvsCylinder(grenade_aabb, entity->getCylinder());
            else if (entity->collider_type == ColliderType::MESH)
                collided = testAABBvsMesh(grenade_aabb, dynamic_cast<EntityMesh*>(entity));

            if (collided) {
                model.setTranslation(previous_position);
                velocity = Vector3(0.0f, 0.0f, 0.0f);
                break;
            }
        }
    }

    Entity::update(delta_time);
}

void ImpulseGrenade::detonate()
{
    explode();
}

void ImpulseGrenade::explode()
{
    if (exploded)
        return;

    exploded = true;
    if (visual)
        visual->mesh = nullptr;

    const Vector3 blast_position = model.getTranslation();
    World* world = World::getInstance();
    if (!world->root)
        return;

    for (Entity* entity : world->root->children) {
        Player* player = dynamic_cast<Player*>(entity);
        if (!player)
            continue;

        const Capsule capsule = player->getCapsule();
        const Vector3 player_center = (capsule.bottom + capsule.top) * 0.5f;
        const Vector3 offset = player_center - blast_position;
        const float distance = static_cast<float>(offset.length());
        if (distance >= blast_radius)
            continue;

        const float strength = 1.0f - distance / blast_radius;
        player->takeDamage(blast_damage * strength);
        player->applyBlastImpulse(offset, strength, Player::IMPULSE_GRENADE_IMPULSE_FACTOR);
    }
}

void ImpulseGrenade::destroy()
{
    if (parent) {
        Entity* old_parent = parent;
        old_parent->removeChild(this);
    }
    delete this;
}

void ImpulseGrenade::render(Camera* camera)
{
    if (!exploded) {
        Entity::render(camera);
        return;
    }

    const float radius = blast_radius * (1.0f - explosion_time / 0.2f);
    const Vector3 center = model.getTranslation();
    constexpr int segments = 20;

    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glColor3f(1.0f, 0.55f, 0.08f);
    glBegin(GL_LINES);
    for (int i = 0; i < segments; ++i) {
        const float angle0 = static_cast<float>(2.0 * PI * i / segments);
        const float angle1 = static_cast<float>(2.0 * PI * (i + 1) / segments);
        const float x0 = cosf(angle0) * radius;
        const float z0 = sinf(angle0) * radius;
        const float x1 = cosf(angle1) * radius;
        const float z1 = sinf(angle1) * radius;

        glVertex3f(center.x + x0, center.y, center.z + z0);
        glVertex3f(center.x + x1, center.y, center.z + z1);
        glVertex3f(center.x + x0, center.y + radius, center.z);
        glVertex3f(center.x + x1, center.y + radius, center.z);
        glVertex3f(center.x + x0, center.y - radius, center.z);
        glVertex3f(center.x + x1, center.y - radius, center.z);
    }
    glEnd();
    glColor3f(1.0f, 1.0f, 1.0f);
}
