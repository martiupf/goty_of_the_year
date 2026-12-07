#pragma once

#include "framework/entities/entity.h"
#include "game/entityMesh.h"
#include "weapon.h"
#include "framework/animation.h"
#include "framework/audio.h"

enum AnimationState {
	IDLE,
	RUNNING,
	JUMPING,
	PUNCHING,
	SWORD,
	DANCE,
	SAD
};

class ImpulseGrenade;
class TeleporterProjectile;

struct PunchOBB {
	Vector3 center;
	Vector3 half_extents;
	Vector3 right;
	Vector3 forward;
};

class Player : public Entity
{
public:

	ImpulseGrenade* active_impulse_grenades[2] = { nullptr, nullptr };
	TeleporterProjectile* active_teleporter_projectiles[2] = { nullptr, nullptr };
	EntityMesh* visual;

	AABB collisionBox;

	Mesh* mesh;
	Animator animator;
	AnimationState current_animation;

	float impulse_factor = 0.0f;
	float flash_timer = 0.0f;

	float punch_time = 0.0f;
	float punch_cooldown = 0.0f;
	float fireball_cooldown = 0.0f;
	float hammer_cooldown = 0.0f;
	const float PUNCH_DURATION = 0.4f;
	const float PUNCH_RECOVERY = 0.5f;
	const float PUNCH_DAMAGE = 3.5f;
	static constexpr float PUNCH_IMPULSE_FACTOR = 0.35f;
	const float FIREBALL_COOLDOWN = 0.3f;
	const float HAMMER_COOLDOWN = 0.7f;
<<<<<<< HEAD
	static constexpr float FIREBALL_IMPULSE_FACTOR = 0.6f;
	static constexpr float HAMMER_IMPULSE_FACTOR = 0.55f;
	static constexpr float IMPULSE_GRENADE_IMPULSE_FACTOR = 0.7f;
=======
	static constexpr float FIREBALL_IMPULSE_FACTOR = 0.5f;
	static constexpr float HAMMER_IMPULSE_FACTOR = 0.7f;
	static constexpr float IMPULSE_GRENADE_IMPULSE_FACTOR = 1.5f;
>>>>>>> b43314732006c11bb6b96a3d797d8593dbbc83ae
	static constexpr float DEADZONE_Y = -50.0f;

	float sword_time = 0.0f;
	float sword_windup_time = 0.0f;
	float sword_cooldown = 0.0f;
	float sword_animation_time = 0.0f;
	const float SWORD_ANIMATION_DURATION = 0.8f;
	const float SWORD_WINDUP_DURATION = 0.6f;
	const float SWORD_DURATION = 0.35f;
	const float SWORD_RECOVERY = 0.45f;
	const float SWORD_DAMAGE = 10.0f;
	static constexpr float SWORD_IMPULSE_FACTOR = 0.3f;
	const float BASEBALL_BAT_ANIMATION_DURATION = 0.8f;
	const float BASEBALL_BAT_WINDUP_DURATION = 0.6f;
	const float BASEBALL_BAT_DURATION = 0.35f;
	const float BASEBALL_BAT_RECOVERY = 0.45f;
	const float BASEBALL_BAT_DAMAGE = 6.0f;
	static constexpr float BASEBALL_BAT_IMPULSE_FACTOR = 0.9f;
	Weapon::WeaponType active_melee_weapon_type = Weapon::SWORD;
	int active_melee_weapon_slot = -1;

	const float MAX_JUMP_HOLD = 0.22f;
	const float JUMP_SPEED = 13.0f;
	const float DOUBLE_JUMP_SPEED = 18.0f;
	const float JUMP_RELEASE_SPEED = 4.0f;
	const float MAX_FALL_SPEED = -24.0f;

	float coyote_timer = 0.0f;
	const float COYOTE_TIME = 0.15f;

	
	void takeDamage(float amount);

	float current_yaw = 0.0f;
	float target_yaw = 0.0f;
	float velocity;
	float rotation;

	float vertical_velocity;
	float gravity;
	bool is_grounded = false;
	bool can_double_jump = true;
	bool is_jump_held = false;
	float jump_hold_time = 0.0f;
	bool jump_pressed = false;
	float knockback_stun_timer = 0.0f;

	const float EXTRA_JUMP_FORCE = 45.0f;

	Vector3 knockback_vel = Vector3(0.0f, 0.0f, 0.0f);

	void punch(int slot = 0);
	void applyKnockback(Vector3 direction, float weapon_impulse_factor);
	void applyBlastImpulse(Vector3 direction, float strength, float weapon_impulse_factor);
	void clearTeleporterProjectile(TeleporterProjectile* projectile, int slot);
	std::vector<Entity*> punch_hit_entities;
	std::vector<Entity*> sword_hit_entities;

	float dash_time = 0.0f;
	bool can_jump_after_dash = false;
	bool jump_queued = false;
	float post_dash_jump_timer = 0.0f;
	float time_since_grounded = 0.0f;
	float dash_cooldown = 0.0f; // Opcional, para no spamearlo en el aire
	Vector3 dash_dir;

	bool can_dash = true;
	const float DASH_DURATION = 0.1f; // Segundos que dura el impulso
	const float DASH_METERS = 5.0f;   // Distancia total que recorre

	Player(Vector3 start_position, Mesh* mesh);
	void update(float delta_time) override;
	void move(Vector3 direction, float delta_time);
	void jump(float delta_time);
	void stopJump();
	void dash();
	void applyGravity(float delta_time);
	void render(Camera* camera);
	//Returns AABB translated to the world
	bool checkCollision(Entity* map_entity);
	bool tryMoveAxis(Vector3 delta_move, float step_height = 0.35f);


	Capsule getCapsule() override;
	PunchOBB getPunchOBB();
	PunchOBB getSwordOBB();

	void meleeWeaponAttack(int slot);

	Weapon* weapon_slots[2] = { nullptr, nullptr };
	int punch_slot = 0;

	bool pickWeapon(Weapon* weapon, int slot);
	void dropWeapon(int slot);
	void attack();

	void updateAnimation(AnimationState new_state);
};