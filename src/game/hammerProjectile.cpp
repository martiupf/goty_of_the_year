#include "hammerProjectile.h"

#include "collider.h"
#include "entityMesh.h"
#include "player.h"
#include "world.h"

HammerProjectile::HammerProjectile(Vector3 start_position, Vector3 initial_velocity,
    Vector3 forward, Player* owner)
    : owner(owner), velocity(initial_velocity)
{
    model.setTranslation(start_position);
    forward.y = 0.0f;
    if (forward.length() > 0.001f)
        forward.normalize();
    spin_axis = Vector3(forward.z, 0.0f, -forward.x);

    is_collidable = false;
    collider_type = ColliderType::AABB_BOX;
    local_aabb.min = Vector3(-0.9f, -0.9f, -0.9f);
    local_aabb.max = Vector3(0.9f, 0.9f, 0.9f);

    Mesh* mesh = Mesh::Get("data/weapons/hammer/model/model.obj");
    Material material;
    visual = new EntityMesh(mesh, material);
    visual->is_collidable = false;
    visual->cast_shadows = false;
    visual->model.scale(0.55f);
    if (mesh)
        visual->model.setTranslation(mesh->box.center * -0.55f);
    addChild(visual);
}

void HammerProjectile::update(float delta_time)
{
    lifetime -= delta_time;
    if (lifetime <= 0.0f) {
        destroy();
        return;
    }

    velocity.y -= gravity * delta_time;
    model.setTranslation(model.getTranslation() + velocity * delta_time);
    visual->model.rotate(spin_speed * delta_time, spin_axis);

    const AABB hammer_aabb = getAABB();
    World* world = World::getInstance();
    if (world->root) {
        for (Entity* entity : world->root->children) {
            if (!entity || entity == this || entity == owner || !entity->is_collidable)
                continue;

            if (entity->collider_type == ColliderType::CAPSULE) {
                if (!testCapsulevsAABB(entity->getCapsule(), hammer_aabb))
                    continue;

                Player* target = dynamic_cast<Player*>(entity);
                if (target) {
                    target->takeDamage(damage);
                    Vector3 knockback_direction(velocity.x, 0.0f, velocity.z);
                    target->applyKnockback(knockback_direction, Player::HAMMER_IMPULSE_FACTOR);
                }
                destroy();
                return;
            }

            bool hit_map = false;
            if (entity->collider_type == ColliderType::AABB_BOX)
                hit_map = testAABBvsAABB(hammer_aabb, entity->getAABB());
            else if (entity->collider_type == ColliderType::CYLINDER)
                hit_map = testAABBvsCylinder(hammer_aabb, entity->getCylinder());
            else if (entity->collider_type == ColliderType::MESH)
                hit_map = testAABBvsMesh(hammer_aabb, dynamic_cast<EntityMesh*>(entity));

            if (hit_map) {
                destroy();
                return;
            }
        }
    }

    Entity::update(delta_time);
}

void HammerProjectile::destroy()
{
    if (parent) {
        Entity* old_parent = parent;
        old_parent->removeChild(this);
    }
    delete this;
}

void HammerProjectile::render(Camera* camera)
{
    Entity::render(camera);

    if (!Entity::show_collision_debug || (World::instance && World::instance->is_shadow_pass))
        return;

    const AABB box = getAABB();
    const Vector3 corners[8] = {
        Vector3(box.min.x, box.min.y, box.min.z),
        Vector3(box.max.x, box.min.y, box.min.z),
        Vector3(box.max.x, box.min.y, box.max.z),
        Vector3(box.min.x, box.min.y, box.max.z),
        Vector3(box.min.x, box.max.y, box.min.z),
        Vector3(box.max.x, box.max.y, box.min.z),
        Vector3(box.max.x, box.max.y, box.max.z),
        Vector3(box.min.x, box.max.y, box.max.z)
    };
    const int edges[12][2] = {
        {0,1}, {1,2}, {2,3}, {3,0},
        {4,5}, {5,6}, {6,7}, {7,4},
        {0,4}, {1,5}, {2,6}, {3,7}
    };

    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glColor3f(1.0f, 0.5f, 0.0f);
    glBegin(GL_LINES);
    for (int i = 0; i < 12; ++i) {
        glVertex3fv(&corners[edges[i][0]].x);
        glVertex3fv(&corners[edges[i][1]].x);
    }
    glEnd();
    glColor3f(1.0f, 1.0f, 1.0f);
}
