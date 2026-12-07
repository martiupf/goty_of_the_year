#include "player.h"
#include "weapon.h"
#include "collider.h"
#include "fireball.h"
#include "world.h"
#include "game.h"
#include "entityMesh.h"
#include "impulseGrenade.h"
#include "hammerProjectile.h"
#include "teleporterProjectile.h"
#include <cmath>
#include <algorithm>

Player::Player(Vector3 start_position, Mesh* mesh)
{
    
    model.setTranslation(start_position);
    
    velocity = 7.5f;
    rotation = 0.0f;

    vertical_velocity = 0.0f;
    gravity = 48.0f;
    is_grounded = false;
    jump_pressed = false;

    is_collidable = true;
    collider_type = ColliderType::CAPSULE;

    Material material;
    visual = new EntityMesh(mesh, material);
    visual->animator = &animator;
    visual->is_collidable = false; // Importante: la malla gráfica no debe colisionar
    visual->cast_shadows = false;
    visual->receive_blob_shadows = false;
    addChild(visual);

    animator.playAnimation("data/mario/idle.skanim", true);
}

void Player::update(float delta_time)
{
    animator.update(delta_time);

    if (knockback_stun_timer > 0.0f) {
        knockback_stun_timer -= delta_time;
        if (knockback_stun_timer < 0.0f)
            knockback_stun_timer = 0.0f;
    }
    if (flash_timer > 0.0f)
        flash_timer -= delta_time;

    if (is_grounded && dash_time <= 0.0f) {
        can_dash = true;
    }

    if (dash_cooldown > 0.0f)
        dash_cooldown -= delta_time;

    if (fireball_cooldown > 0.0f) {
        fireball_cooldown -= delta_time;
        if (fireball_cooldown < 0.0f)
            fireball_cooldown = 0.0f;
    }
    if (hammer_cooldown > 0.0f) {
        hammer_cooldown -= delta_time;
        if (hammer_cooldown < 0.0f)
            hammer_cooldown = 0.0f;
    }

    if (dash_time > 0.0f) {
        dash_time -= delta_time;

        float dash_speed = DASH_METERS / DASH_DURATION;
        Vector3 movement = dash_dir * dash_speed * delta_time;

        // Colision eje X
        Vector3 pos = model.getTranslation();
        model.setTranslation(pos + Vector3(movement.x, 0.0f, 0.0f));
        for (Entity* map_entity : World::getInstance()->root->children) {
            if (map_entity != this && map_entity->is_collidable && checkCollision(map_entity)) {
                model.setTranslation(pos);
                break;
            }
        }

        // Colision eje Z
        pos = model.getTranslation();
        model.setTranslation(pos + Vector3(0.0f, 0.0f, movement.z));
        for (Entity* map_entity : World::getInstance()->root->children) {
            if (map_entity != this && map_entity->is_collidable && checkCollision(map_entity)) {
                model.setTranslation(pos);
                break;
            }
        }

        // Mantener la rotación del modelo
        Vector3 final_pos = model.getTranslation();
        model.setTranslation(final_pos.x, final_pos.y, final_pos.z);
        model.rotate(current_yaw, Vector3(0.0f, 1.0f, 0.0f));

        if (dash_time <= 0.0f) {
            dash_time = 0.0f;

            if (can_jump_after_dash) {
                if (jump_queued) {
                    vertical_velocity = is_jump_held ? JUMP_SPEED : JUMP_RELEASE_SPEED;
                    is_grounded = false;
                    jump_hold_time = 0.0f;
                    can_jump_after_dash = false;
                    jump_queued = false;
                    post_dash_jump_timer = 0.0f;
                }
                else {
                    post_dash_jump_timer = 0.15f;
                }
            }
        }

        return; // Sale del update para no aplicar gravedad mientras dura el dash
    }

    if (post_dash_jump_timer > 0.0f) {
        post_dash_jump_timer -= delta_time;
        if (post_dash_jump_timer <= 0.0f) {
            post_dash_jump_timer = 0.0f;
            can_jump_after_dash = false;
        }
    }

    if (punch_time > 0.0f) {
        PunchOBB punch_obb = getPunchOBB();
        Weapon* weapon_to_pickup = nullptr;

        for (Entity* map_entity : World::getInstance()->root->children) {
            if (map_entity == this)
                continue;

            if (std::find(punch_hit_entities.begin(),
                punch_hit_entities.end(),
                map_entity) != punch_hit_entities.end())
                continue;

            Weapon* weapon = dynamic_cast<Weapon*>(map_entity);
            if (weapon && weapon->state == Weapon::ON_GROUND) {
                if (testOBBvsAABB(punch_obb, weapon->getAABB())) {
                    weapon_to_pickup = weapon;
                    break;
                }
                continue;
            }

            if (map_entity->collider_type == ColliderType::CAPSULE) {
                if (!testOBBvsCapsule(punch_obb, map_entity->getCapsule()))
                    continue;

                Player* target_player = dynamic_cast<Player*>(map_entity);
                if (target_player) {
                    Audio::Play("data/sfx/punch.mp3", 0.2f);
                    target_player->takeDamage(PUNCH_DAMAGE);
                    target_player->applyKnockback(punch_obb.forward, PUNCH_IMPULSE_FACTOR);
                    punch_hit_entities.push_back(map_entity);
                }
            }
        }

        // coger arma
        if (weapon_to_pickup)
            pickWeapon(weapon_to_pickup, punch_slot);

        punch_time -= delta_time;

        if (punch_time <= 0.0f) {
            punch_time = 0.0f;
            punch_cooldown = PUNCH_RECOVERY;
        }
    }

    else if (punch_cooldown > 0.0f) {
        punch_cooldown -= delta_time;
    }

    if (sword_animation_time > 0.0f)
    {
        sword_animation_time -= delta_time;

        if (sword_animation_time < 0.0f)
            sword_animation_time = 0.0f;
    }

    if (sword_windup_time > 0.0f) {
        sword_windup_time -= delta_time;
        if (sword_windup_time <= 0.0f) {
            sword_windup_time = 0.0f;
            sword_time = active_melee_weapon_type == Weapon::BASEBALL_BAT
                ? BASEBALL_BAT_DURATION
                : SWORD_DURATION;
        }
    }

    if (sword_time > 0.0f)
    {
        PunchOBB sword_obb = getSwordOBB();

        for (Entity* map_entity : World::getInstance()->root->children)
        {
            if (map_entity == this)
                continue;

            if (std::find(sword_hit_entities.begin(), sword_hit_entities.end(), map_entity) != sword_hit_entities.end())
                continue;

            if (map_entity->collider_type != ColliderType::CAPSULE)
                continue;

            Player* target_player = dynamic_cast<Player*>(map_entity);

            if (!target_player)
                continue;

            if (!testOBBvsCapsule(sword_obb, target_player->getCapsule()))
                continue;

            const float melee_damage = active_melee_weapon_type == Weapon::BASEBALL_BAT
                ? BASEBALL_BAT_DAMAGE
                : SWORD_DAMAGE;
            const float weapon_impulse_factor = active_melee_weapon_type == Weapon::BASEBALL_BAT
                ? BASEBALL_BAT_IMPULSE_FACTOR
                : SWORD_IMPULSE_FACTOR;
            target_player->takeDamage(melee_damage);
            target_player->applyKnockback(sword_obb.forward, weapon_impulse_factor);

            sword_hit_entities.push_back(map_entity);
        }

        sword_time -= delta_time;

        if (sword_time <= 0.0f)
        {
            sword_time = 0.0f;
            sword_cooldown = active_melee_weapon_type == Weapon::BASEBALL_BAT
                ? BASEBALL_BAT_RECOVERY
                : SWORD_RECOVERY;
        }
    }
    else if (sword_cooldown > 0.0f)
    {
        sword_cooldown -= delta_time;
    }

    // Aplicar desplazamiento horizontal por knockback
    if (knockback_vel.length() > 0.05f) {
        Vector3 kb_move = knockback_vel * delta_time;
        auto redirectImpulseOnRamp = [this, &kb_move, delta_time](Entity* map_entity)
        {
            if (!map_entity || map_entity->collider_type != ColliderType::MESH)
                return;

            EntityMesh* mesh_entity = dynamic_cast<EntityMesh*>(map_entity);
            Vector3 normal;
            const Vector3 incoming(knockback_vel.x, 0.0f, knockback_vel.z);
            if (!mesh_entity || !mesh_entity->testCapsuleCollision(getCapsule(), &normal, incoming))
                return;

            const float horizontal_normal_squared = normal.x * normal.x + normal.z * normal.z;
            if (normal.y < 0.25f || normal.y > 0.97f || horizontal_normal_squared < 0.04f)
                return;

            const float into_surface = incoming.dot(normal);
            const float incoming_speed = static_cast<float>(incoming.length());
            if (into_surface >= -incoming_speed * 0.15f)
                return;

            const Vector3 redirected = incoming - normal * into_surface;
            knockback_vel.x = redirected.x;
            knockback_vel.z = redirected.z;
            const float ramp_up_speed = std::min(redirected.y, 6.0f);
            if (ramp_up_speed > vertical_velocity)
                vertical_velocity = ramp_up_speed;
            kb_move = knockback_vel * delta_time;
        };

        // Colisión eje X
        Vector3 pos = model.getTranslation();
        model.setTranslation(pos + Vector3(kb_move.x, 0.0f, 0.0f));
        for (Entity* map_entity : World::getInstance()->root->children) {
            if (map_entity != this && map_entity->is_collidable && checkCollision(map_entity)) {
                redirectImpulseOnRamp(map_entity);
                model.setTranslation(pos);
                break;
            }
        }

        // Colisión eje Z
        pos = model.getTranslation();
        model.setTranslation(pos + Vector3(0.0f, 0.0f, kb_move.z));
        for (Entity* map_entity : World::getInstance()->root->children) {
            if (map_entity != this && map_entity->is_collidable && checkCollision(map_entity)) {
                redirectImpulseOnRamp(map_entity);
                model.setTranslation(pos);
                break;
            }
        }

        // Fricción para que el empuje decaiga suavemente
        float friction = 7.0f;
        float damping = friction * delta_time;
        if (damping > 1.0f) damping = 1.0f;
        knockback_vel = knockback_vel * (1.0f - damping);
    }
    else {
        knockback_vel = Vector3(0.0f, 0.0f, 0.0f);
    }

    applyGravity(delta_time);
    if (is_grounded) {
        can_dash = true;
        can_double_jump = true;
        time_since_grounded = 0.0f;
        coyote_timer = COYOTE_TIME;
    }
    else {
        time_since_grounded += delta_time;
        coyote_timer = std::max(0.0f, coyote_timer - delta_time);
    }
    Entity::update(delta_time);
}

void Player::move(Vector3 direction, float delta_time) {
    if (dash_time > 0.0f) return;
    if (knockback_stun_timer > 0.0f) return;
    float length = sqrt(direction.x * direction.x + direction.z * direction.z);

    if (length > 0.0f) {
        if (is_grounded&& punch_time <= 0.0f && sword_animation_time <= 0.0f) updateAnimation(RUNNING);

        direction.x /= length;
        direction.z /= length;

        // 1. Calculamos hacia qué ángulo debe mirar según el movimiento
        if (punch_time <= 0.0f) {
            target_yaw = -atan2f(direction.x, direction.z);
        }
    }
    else {
        if (is_grounded && punch_time <= 0.0f && sword_animation_time <= 0.0f) updateAnimation(IDLE);

        direction.x = 0.0f;
        direction.z = 0.0f;
    }

    Vector3 movement = direction * velocity * delta_time;

    // Solo permitimos subir el borde si no estamos cayendo muy rápido o subiendo un salto fuerte
    float allowed_step = (vertical_velocity <= 2.0f) ? 0.35f : 0.0f;

    // eje X
    tryMoveAxis(Vector3(movement.x, 0.0f, 0.0f), allowed_step);

    // eje Z
    tryMoveAxis(Vector3(0.0f, 0.0f, movement.z), allowed_step);

    //interpolacion del giro
    if (punch_time <= 0.0f && sword_windup_time <= 0.0f && sword_time <= 0.0f) {
        float diff = target_yaw - current_yaw;
        while (diff > 3.14159265f)  diff -= 6.28318530f;
        while (diff < -3.14159265f) diff += 6.28318530f;

        float turn_speed = 50.0f;
        float t = turn_speed * delta_time;
        if (t > 1.0f) t = 1.0f;
        current_yaw += diff * t;
    }

    // 3. Reconstruimos la matriz final con su posición válida y su rotación
    Vector3 final_pos = model.getTranslation();
    model.setTranslation(final_pos.x, final_pos.y, final_pos.z);
    model.rotate(current_yaw, Vector3(0.0f, 1.0f, 0.0f));
}

void Player::jump(float delta_time) {
    if (dash_time > 0.0f) {
        if (!jump_pressed && can_jump_after_dash) {
            jump_queued = true;
            is_jump_held = true;
        }
        return;
    }

    if (!jump_pressed && (is_grounded || coyote_timer > 0.0f || (can_jump_after_dash && post_dash_jump_timer > 0.0f))) {

        vertical_velocity = JUMP_SPEED;
        is_grounded = false;
        coyote_timer = 0.0f;

        is_jump_held = true;
        jump_hold_time = 0.0f;

        can_jump_after_dash = false;
        jump_queued = false;
        post_dash_jump_timer = 0.0f;

        updateAnimation(JUMPING);
    }
}

void Player::stopJump() {
    // Corte seco en el aire si sueltas el botón antes de agotar MAX_JUMP_HOLD
    if (is_jump_held && vertical_velocity > JUMP_RELEASE_SPEED) {
        vertical_velocity = JUMP_RELEASE_SPEED;
    }
    is_jump_held = false;
}

void Player::dash() {
    if (!can_dash || dash_time > 0.0f || dash_cooldown > 0.0f)
        return;

    // Es dash terrestre si estás en el suelo o si jump() acaba de entrar unas milésimas antes (A+B)
    bool grounded_dash = (is_grounded || time_since_grounded <= 0.06f);

    if (grounded_dash) {
        // No consume can_dash: mantiene el dash aéreo disponible al saltar
        can_jump_after_dash = true;

        // Si A entró justo antes que B en este frame, deja ese salto en cola para el final del dash
        if (!is_grounded && vertical_velocity > 0.0f) {
            jump_queued = true;
        }
    }
    else {
        can_dash = false;
        can_jump_after_dash = false;
        jump_queued = false;
        is_jump_held = false;
        jump_hold_time = MAX_JUMP_HOLD;
    }

    dash_time = DASH_DURATION;
    dash_cooldown = 0.5f;
    dash_dir = Vector3(-sinf(current_yaw), 0.0f, cosf(current_yaw));
    vertical_velocity = 0.0f;
    is_grounded = false;
    coyote_timer = 0.0f;
    time_since_grounded = 1.0f;
}

void Player::applyGravity(float delta_time)
{
    // Fase 1: Subida constante mientras mantienes pulsado el salto
    if (is_jump_held && jump_hold_time < MAX_JUMP_HOLD) {
        vertical_velocity = JUMP_SPEED;
        jump_hold_time += delta_time;

        if (jump_hold_time >= MAX_JUMP_HOLD) {
            is_jump_held = false; // Termina la subida constante y empieza a actuar la gravedad
        }
    }
    // Fase 2 y 3: Gravedad fuerte y límite de velocidad terminal al caer
    else {
        vertical_velocity -= gravity * delta_time;
        if (vertical_velocity < MAX_FALL_SPEED) {
            vertical_velocity = MAX_FALL_SPEED;
        }
    }

    float movement_y = vertical_velocity * delta_time;

    Vector3 position = model.getTranslation();
    model.setTranslation(position + Vector3(0.0f, movement_y, 0.0f));
    bool collision_y = false;

    for (Entity* map_entity : World::getInstance()->root->children) {
        if (map_entity == this || !map_entity->is_collidable)
            continue;

        if (checkCollision(map_entity)) {
            collision_y = true;
            break;
        }
    }

    if (collision_y) {
        model.setTranslation(position);

        if (movement_y < 0.0f) {
            is_grounded = true;
        }
        else if (movement_y > 0.0f) {
            // Si chocas contra un techo subiendo, corta el impulso para no quedarte pegado
            is_jump_held = false;
        }

        vertical_velocity = 0.0f;
    }
    else {
        is_grounded = false;
    }

    Vector3 final_pos = model.getTranslation();
    model.setTranslation(final_pos.x, final_pos.y, final_pos.z);
    model.rotate(current_yaw, Vector3(0.0f, 1.0f, 0.0f));
}

//This render function will be eliminated when animations are implemented.
//This is only to see the hitbox visually for debugging
void Player::render(Camera* camera)
{
    Entity::render(camera);
    if (!Entity::show_collision_debug || (World::instance && World::instance->is_shadow_pass))
        return;

    // Dibujar la cápsula de colisión en cyan
    Capsule cap = getCapsule();
    const int segs = 16;

    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glColor3f(0.0f, 1.0f, 1.0f); // Cyan
    glBegin(GL_LINES);

    // Anillos horizontales en bottom.y y top.y + 4 líneas verticales
    for (int i = 0; i < segs; ++i) {
        float a0 = (2.0f * PI * i) / segs;
        float a1 = (2.0f * PI * (i + 1)) / segs;
        float x0 = cosf(a0) * cap.radius, z0 = sinf(a0) * cap.radius;
        float x1 = cosf(a1) * cap.radius, z1 = sinf(a1) * cap.radius;

        // Anillo inferior
        // Anillo inferior
        glVertex3f(cap.bottom.x + x0, cap.bottom.y, cap.bottom.z + z0);
        glVertex3f(cap.bottom.x + x1, cap.bottom.y, cap.bottom.z + z1);

        // Anillo superior
        glVertex3f(cap.top.x + x0, cap.top.y, cap.top.z + z0);
        glVertex3f(cap.top.x + x1, cap.top.y, cap.top.z + z1);

        // 4 pilares verticales cada 90 grados
        if (i % (segs / 4) == 0) {
            glVertex3f(cap.bottom.x + x0, cap.bottom.y, cap.bottom.z + z0);
            glVertex3f(cap.top.x + x0, cap.top.y, cap.top.z + z0);
        }
    }

    // Arcos de las semiesferas (planos XY y ZY)
    for (int i = 0; i < segs / 2; ++i) {
        float a0 = (PI * i) / (segs / 2);
        float a1 = (PI * (i + 1)) / (segs / 2);

        // Semiesfera superior (XY y ZY)
        glVertex3f(cap.top.x + cosf(a0) * cap.radius, cap.top.y + sinf(a0) * cap.radius, cap.top.z);
        glVertex3f(cap.top.x + cosf(a1) * cap.radius, cap.top.y + sinf(a1) * cap.radius, cap.top.z);
        glVertex3f(cap.top.x, cap.top.y + sinf(a0) * cap.radius, cap.top.z + cosf(a0) * cap.radius);
        glVertex3f(cap.top.x, cap.top.y + sinf(a1) * cap.radius, cap.top.z + cosf(a1) * cap.radius);

        // Semiesfera inferior (XY y ZY)
        glVertex3f(cap.bottom.x + cosf(a0) * cap.radius, cap.bottom.y - sinf(a0) * cap.radius, cap.bottom.z);
        glVertex3f(cap.bottom.x + cosf(a1) * cap.radius, cap.bottom.y - sinf(a1) * cap.radius, cap.bottom.z);
        glVertex3f(cap.bottom.x, cap.bottom.y - sinf(a0) * cap.radius, cap.bottom.z + cosf(a0) * cap.radius);
        glVertex3f(cap.bottom.x, cap.bottom.y - sinf(a1) * cap.radius, cap.bottom.z + cosf(a1) * cap.radius);
    }

    glEnd();
    glColor3f(1.0f, 1.0f, 1.0f); // Restablecer color base

    int indices[12][2] = {
        {0,1}, {1,2}, {2,3}, {3,0},
        {4,5}, {5,6}, {6,7}, {7,4},
        {0,4}, {1,5}, {2,6}, {3,7}
    };

    if (punch_time > 0.0f) {
        PunchOBB obb = getPunchOBB();
        Vector3 rx = obb.right * obb.half_extents.x;
        Vector3 ry = Vector3(0.0f, obb.half_extents.y, 0.0f);
        Vector3 rz = obb.forward * obb.half_extents.z;

        Vector3 p_corners[8] = {
            obb.center - rx - ry - rz,
            obb.center + rx - ry - rz,
            obb.center + rx - ry + rz,
            obb.center - rx - ry + rz,
            obb.center - rx + ry - rz,
            obb.center + rx + ry - rz,
            obb.center + rx + ry + rz,
            obb.center - rx + ry + rz
        };

        glColor3f(1.0f, 0.85f, 0.0f); // Amarillo
        glBegin(GL_LINES);
        for (int i = 0; i < 12; ++i) {
            glVertex3fv(&p_corners[indices[i][0]].x);
            glVertex3fv(&p_corners[indices[i][1]].x);
        }
        glEnd();
    }

    if (sword_time > 0.0f) {
        PunchOBB obb = getSwordOBB();

        Vector3 rx = obb.right * obb.half_extents.x;
        Vector3 ry = Vector3(0.0f, obb.half_extents.y, 0.0f);
        Vector3 rz = obb.forward * obb.half_extents.z;

        Vector3 p_corners[8] = {
            obb.center - rx - ry - rz,
            obb.center + rx - ry - rz,
            obb.center + rx - ry + rz,
            obb.center - rx - ry + rz,
            obb.center - rx + ry - rz,
            obb.center + rx + ry - rz,
            obb.center + rx + ry + rz,
            obb.center - rx + ry + rz
        };

        // Azul para distinguirla de la hitbox del puño
        glColor3f(1.0f, 0.85f, 0.0f);

        glBegin(GL_LINES);
        for (int i = 0; i < 12; ++i) {
            glVertex3fv(&p_corners[indices[i][0]].x);
            glVertex3fv(&p_corners[indices[i][1]].x);
        }
        glEnd();
    }

    glColor3f(1.0f, 1.0f, 1.0f);
}

Capsule Player::getCapsule()
{
    Vector3 pos = model.getTranslation();
    const float radius = 0.5f;
    const float height = 2.25f;

    Capsule cap;
    cap.radius = radius;
    cap.bottom = pos + Vector3(0.0f, radius, 0.0f);          // y + 0.5f
    cap.top = pos + Vector3(0.0f, height - radius, 0.0f); // y + 1.75f
    return cap;
}

bool Player::checkCollision(Entity* map_entity)
{
    if (!map_entity || !map_entity->is_collidable) return false;

    if (map_entity->collider_type == ColliderType::AABB_BOX) {
        return testCapsulevsAABB(getCapsule(), map_entity->getAABB());
    }
    else if (map_entity->collider_type == ColliderType::CAPSULE) {
        return testCapsulevsCapsule(getCapsule(), map_entity->getCapsule());
    }
    else if (map_entity->collider_type == ColliderType::CYLINDER) {
        return testCapsulevsCylinder(getCapsule(), map_entity->getCylinder());
    }
    else if (map_entity->collider_type == ColliderType::MESH) {
        EntityMesh* mesh_entity = dynamic_cast<EntityMesh*>(map_entity);
        return mesh_entity && mesh_entity->testCapsuleCollision(getCapsule());
    }

    return false;
}

bool Player::tryMoveAxis(Vector3 delta_move, float step_height)
{
    auto collidesAny = [this]() -> bool {
        for (Entity* map_entity : World::getInstance()->root->children) {
            if (map_entity != this && map_entity->is_collidable && checkCollision(map_entity))
                return true;
        }
        return false;
        };

    Vector3 start_pos = model.getTranslation();
    model.setTranslation(start_pos + delta_move);

    // 1. Camino libre sin necesidad de subir nada
    if (!collidesAny())
        return true;

    // 2. Si choca contra un filo bajo (semiesfera inferior en borde de plataforma), probar step-up
    if (step_height > 0.0f) {
        // Primero comprobar que no tengamos un techo justo encima
        model.setTranslation(start_pos + Vector3(0.0f, step_height, 0.0f));
        if (!collidesAny()) {
            // Intentar avanzar horizontalmente a esa altura elevada
            model.setTranslation(start_pos + delta_move + Vector3(0.0f, step_height, 0.0f));
            if (!collidesAny()) {
                // Bajar suavemente hasta apoyar sobre el borde (búsqueda binaria de 5 pasos)
                float low = 0.0f;
                float high = step_height;
                for (int i = 0; i < 5; ++i) {
                    float mid = (low + high) * 0.5f;
                    model.setTranslation(start_pos + delta_move + Vector3(0.0f, mid, 0.0f));
                    if (collidesAny())
                        low = mid;
                    else
                        high = mid;
                }
                model.setTranslation(start_pos + delta_move + Vector3(0.0f, high, 0.0f));
                if (vertical_velocity < 0.0f) vertical_velocity = 0.0f;
                is_grounded = true;
                return true;
            }
        }
    }

    // 3. Es una pared real: cancelar desplazamiento
    model.setTranslation(start_pos);
    return false;
}

void Player::takeDamage(float amount)
{
    Audio::Play("data/sfx/pain.mp3", 0.2f );
    impulse_factor += amount;
    flash_timer = 0.15f;
}

void Player::punch(int slot)
{
    if (slot < 0 || slot > 1)
        return;

    if (weapon_slots[slot] != nullptr) {

        if (weapon_slots[slot]->type == Weapon::DOUBLE_JUMPER) {
            if (can_double_jump && dash_time <= 0.0f && knockback_stun_timer <= 0.0f) {
                Audio::Play("data/sfx/gravitycoil.wav", 0.3f);
                updateAnimation(JUMPING);
                vertical_velocity = DOUBLE_JUMP_SPEED;
                is_grounded = false;
                can_double_jump = false;
                is_jump_held = false;
                jump_hold_time = MAX_JUMP_HOLD;
            }
        }

        else if (weapon_slots[slot]->type == Weapon::FIREBALL_WAND) {
            if (fireball_cooldown <= 0.0f) {
                Vector3 forward(-sinf(current_yaw), 0.0f, cosf(current_yaw));
                Vector3 spawn_pos = model.getTranslation() + Vector3(0.0f, 1.2f, 0.0f) + forward * 1.0f;

                Fireball* fireball = new Fireball(spawn_pos, forward, this);
                World::getInstance()->root->addChild(fireball);

                fireball_cooldown = FIREBALL_COOLDOWN;
            }
        }

        else if (weapon_slots[slot]->type == Weapon::IMPULSE_GRENADE) {
            if (active_impulse_grenades[slot]) {
                active_impulse_grenades[slot]->detonate();
                active_impulse_grenades[slot] = nullptr;

                Weapon* grenade_weapon = weapon_slots[slot];
                weapon_slots[slot] = nullptr;
                removeChild(grenade_weapon);
                delete grenade_weapon;
            }
            else {
                Vector3 forward(-sinf(current_yaw), 0.0f, cosf(current_yaw));
                Vector3 spawn_pos = model.getTranslation() + Vector3(0.0f, 1.2f, 0.0f) + forward * 1.0f;
                Vector3 throw_velocity = forward * 18.0f;

                World* world = World::getInstance();
                ImpulseGrenade* grenade = new ImpulseGrenade(spawn_pos, throw_velocity, this);
                world->root->addChild(grenade);
                active_impulse_grenades[slot] = grenade;
            }
        }

        else if (weapon_slots[slot]->type == Weapon::HAMMER) {
            if (hammer_cooldown <= 0.0f) {
                Vector3 forward(-sinf(current_yaw), 0.0f, cosf(current_yaw));
                Vector3 spawn_pos = model.getTranslation() + Vector3(0.0f, 1.4f, 0.0f)
                    + forward * 0.9f;
                Vector3 throw_velocity = forward * 11.0f + Vector3(0.0f, 8.0f, 0.0f);

                World::getInstance()->root->addChild(
                    new HammerProjectile(spawn_pos, throw_velocity, forward, this));
                hammer_cooldown = HAMMER_COOLDOWN;
            }
        }

        else if (weapon_slots[slot]->type == Weapon::TELEPORTER) {
            TeleporterProjectile* projectile = active_teleporter_projectiles[slot];
            if (projectile) {
                Vector3 destination = projectile->model.getTranslation();
                destination.y += 0.5f;

                const Vector3 original_position = model.getTranslation();
                model.setTranslation(destination);

                bool destination_collides = false;
                World* world = World::getInstance();
                if (world && world->root) {
                    for (Entity* map_entity : world->root->children) {
                        if (map_entity == this || !map_entity->is_collidable)
                            continue;

                        if (checkCollision(map_entity)) {
                            destination_collides = true;
                            break;
                        }
                    }
                }

                model.setTranslation(original_position);

                if (!destination_collides) {
                    active_teleporter_projectiles[slot] = nullptr;
                    projectile->destroy();

                    model.setTranslation(destination);
                    vertical_velocity = 0.0f;
                    knockback_vel = Vector3(0.0f, 0.0f, 0.0f);
                    dash_time = 0.0f;
                    is_jump_held = false;
                    is_grounded = false;
                }
            }
            else {
                Vector3 forward(-sinf(current_yaw), 0.0f, cosf(current_yaw));
                Vector3 spawn_pos = model.getTranslation() + Vector3(0.0f, 1.2f, 0.0f)
                    + forward * 1.0f;
                TeleporterProjectile* new_projectile = new TeleporterProjectile(
                    spawn_pos, forward * 18.0f, this, slot);
                World::getInstance()->root->addChild(new_projectile);
                active_teleporter_projectiles[slot] = new_projectile;
            }
        }

        else if (weapon_slots[slot]->type == Weapon::SWORD) {
            meleeWeaponAttack(slot);
        } 

        else if (weapon_slots[slot]->type == Weapon::BASEBALL_BAT) {
            meleeWeaponAttack(slot);
        }
        return;
    }

    if (weapon_slots[slot] != nullptr)
        return;

    if (punch_time > 0.0f || punch_cooldown > 0.0f)
        return;

    punch_slot = slot;
    punch_time = PUNCH_DURATION;
    punch_hit_entities.clear();

    updateAnimation(PUNCHING);
}

PunchOBB Player::getPunchOBB()
{
    PunchOBB obb;
    obb.forward = Vector3(-sinf(current_yaw), 0.0f, cosf(current_yaw));
    obb.right = Vector3(cosf(current_yaw), 0.0f, sinf(current_yaw));

    // Un poco más ancha (X), alta (Y) y larga (Z)
    obb.half_extents = Vector3(0.84f, 0.6f, 1.2f);

    Vector3 pos = model.getTranslation();
    // Centrada delante del personaje a la altura del torso (sin desfase en Z global)
    obb.center = pos + obb.forward * 1.1f + Vector3(0.0f, 1.1f, 0.0f);

    return obb;
}

PunchOBB Player::getSwordOBB()
{
    PunchOBB obb;

    obb.forward = Vector3(-sinf(current_yaw), 0.0f, cosf(current_yaw));
    obb.right = Vector3(cosf(current_yaw), 0.0f, sinf(current_yaw));

    const bool is_sword = active_melee_weapon_type == Weapon::SWORD;
    const float forward_extent = is_sword ? 1.5f : 1.0f;
    const float forward_offset = is_sword ? 1.9f : 1.4f;
    obb.half_extents = Vector3(1.875f, 0.5f, forward_extent);

    Vector3 pos = model.getTranslation();
    obb.center = pos + obb.forward * forward_offset + Vector3(0.0f, 1.1f, 0.0f);

    return obb;
}

void Player::applyKnockback(Vector3 direction, float weapon_impulse_factor)
{
    const float impulse_ratio = std::max(0.0f, impulse_factor / 100.0f);
    const float weapon_scale = std::max(0.0f, weapon_impulse_factor);

    float base_horizontal = 25.0f;
    float bonus_horizontal = 75.0f;
    float base_vertical = 4.0f;
    float bonus_vertical = 3.0f;

    float horizontal_force = weapon_scale * (base_horizontal + bonus_horizontal * impulse_ratio);
    float vertical_force = weapon_scale * (base_vertical + bonus_vertical * impulse_ratio);

    direction.y = 0.0f;
    if (direction.length() > 0.001f) {
        direction.normalize();
    }

    knockback_vel = direction * horizontal_force;
    vertical_velocity = vertical_force;
    is_grounded = false;

    // Corta cualquier salto mantenido o dash en curso para que no pisen el impulso
    is_jump_held = false;
    jump_hold_time = MAX_JUMP_HOLD;
    dash_time = 0.0f;
    knockback_stun_timer = weapon_scale * (0.2f + 0.25f * impulse_ratio);
}

void Player::applyBlastImpulse(Vector3 direction, float strength, float weapon_impulse_factor)
{
    strength = std::max(0.0f, std::min(strength, 1.0f));
    const float impulse_ratio = std::max(0.0f,
        impulse_factor / 100.0f + weapon_impulse_factor);
    direction.y = 0.0f;
    if (direction.length() > 0.001f)
        direction.normalize();

    knockback_vel = direction * ((55.0f + 45.0f * impulse_ratio) * strength);
    vertical_velocity = (26.0f + 8.0f * impulse_ratio) * strength;
    is_grounded = false;
    is_jump_held = false;
    jump_hold_time = MAX_JUMP_HOLD;
    dash_time = 0.0f;
    knockback_stun_timer = 0.2f + 0.25f * impulse_ratio;
}

void Player::clearTeleporterProjectile(TeleporterProjectile* projectile, int slot)
{
    if (slot >= 0 && slot < 2 && active_teleporter_projectiles[slot] == projectile)
        active_teleporter_projectiles[slot] = nullptr;
}

bool Player::pickWeapon(Weapon* weapon, int slot)
{
    if (!weapon || slot < 0 || slot > 1)
        return false;

    if (weapon_slots[slot] != nullptr)
        return false;

    if (weapon->parent) {
        weapon->parent->removeChild(weapon);
    }

    weapon_slots[slot] = weapon;
    weapon->equip(this);
    return true;
}

void Player::dropWeapon(int slot)
{
    if (slot < 0 || slot > 1 || !weapon_slots[slot])
        return;
    if (active_impulse_grenades[slot])
        return;

    Weapon* weapon = weapon_slots[slot];
    weapon_slots[slot] = nullptr;

    removeChild(weapon);

    Vector3 forward(-sinf(current_yaw), 0.0f, cosf(current_yaw));
    Vector3 drop_pos = model.getTranslation() + Vector3(0.0f, 1.0f, 0.0f) + forward * 0.8f;
    Vector3 throw_velocity = forward * 10.0f + Vector3(0.0f, 6.0f, 0.0f);

    World::getInstance()->root->addChild(weapon);
    weapon->setOnGround(drop_pos, throw_velocity);
}

void Player::meleeWeaponAttack(int slot)
{
    if (slot < 0 || slot > 1)
        return;

    if (weapon_slots[slot] == nullptr
        || (weapon_slots[slot]->type != Weapon::SWORD
            && weapon_slots[slot]->type != Weapon::BASEBALL_BAT))
        return;

    if (sword_windup_time > 0.0f || sword_time > 0.0f || sword_cooldown > 0.0f)
        return;

    active_melee_weapon_type = weapon_slots[slot]->type;
    active_melee_weapon_slot = slot;
    sword_windup_time = active_melee_weapon_type == Weapon::BASEBALL_BAT
        ? BASEBALL_BAT_WINDUP_DURATION
        : SWORD_WINDUP_DURATION;
    sword_animation_time = active_melee_weapon_type == Weapon::BASEBALL_BAT
        ? BASEBALL_BAT_ANIMATION_DURATION
        : SWORD_ANIMATION_DURATION;
    sword_hit_entities.clear();

    if (active_melee_weapon_type == Weapon::SWORD)
        Audio::Play("data/sfx/sword.wav");

    updateAnimation(SWORD);
}