#include "fireball.h"
#include "player.h"
#include "collider.h"
#include "world.h"

Fireball::Fireball(Vector3 start_pos, Vector3 dir, Player* owner_player)
    : owner(owner_player)
{
    model.setTranslation(start_pos);

    dir.y = 0.0f;
    if (dir.length() > 0.001f) {
        dir.normalize();
    }
    direction = dir;

    is_collidable = false; // Para no bloquear el movimiento físico de los jugadores
    collider_type = ColliderType::AABB_BOX;
    local_aabb.min = Vector3(-0.35f, -0.35f, -0.35f);
    local_aabb.max = Vector3(0.35f, 0.35f, 0.35f);

    Mesh* mesh = Mesh::Get("data/extra_models/fireball.obj");
    Material material;
    material.color = Vector4(1.0f, 0.35f, 0.05f, 1.0f);

    visual = new EntityMesh(mesh, material);
    visual->is_collidable = false;
    visual->cast_shadows = false;
    addChild(visual);
}

void Fireball::update(float delta_time)
{
    // 1. Temporizador de 5 segundos
    lifetime -= delta_time;
    if (lifetime <= 0.0f) {
        if (parent) {
            parent->removeChild(this);
        }
        return;
    }

    // 2. Movimiento hacia adelante a velocidad constante
    Vector3 pos = model.getTranslation();
    model.setTranslation(pos + direction * speed * delta_time);

    // 3. Comprobar colisión con jugadores y escenario
    AABB my_aabb = getAABB();

    for (Entity* map_entity : World::getInstance()->root->children) {
        if (map_entity == this || map_entity == owner)
            continue;

        if (map_entity->is_collidable && map_entity->collider_type == ColliderType::CAPSULE) {
            if (testCapsulevsAABB(map_entity->getCapsule(), my_aabb)) {
                Player* target_player = dynamic_cast<Player*>(map_entity);
                if (target_player) {
                    target_player->takeDamage(damage);
                    target_player->applyKnockback(direction, Player::FIREBALL_IMPULSE_FACTOR);
                }
                if (parent) {
                    parent->removeChild(this);
                }
                return;
            }
        }
        else if (map_entity->is_collidable && map_entity->collider_type == ColliderType::AABB_BOX) {
            if (testAABBvsAABB(my_aabb, map_entity->getAABB())) {
                if (parent) {
                    parent->removeChild(this);
                }
                return;
            }
        }
        else if (map_entity->is_collidable && map_entity->collider_type == ColliderType::CYLINDER) {
            if (testAABBvsCylinder(my_aabb, map_entity->getCylinder())) {
                if (parent) {
                    parent->removeChild(this);
                }
                return;
            }
        }
    }

    Entity::update(delta_time);
}

void Fireball::render(Camera* camera)
{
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
    glColor3f(1.0f, 0.5f, 0.0f); // Naranja

    glBegin(GL_LINES);
    for (int i = 0; i < 12; ++i) {
        glVertex3fv(&corners[indices[i][0]].x);
        glVertex3fv(&corners[indices[i][1]].x);
    }
    glEnd();

    glColor3f(1.0f, 1.0f, 1.0f);
}