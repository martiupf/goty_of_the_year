#pragma once

#include "framework/includes.h"
#include "framework/framework.h"

class Camera;

enum class ColliderType {
	AABB_BOX,
	SPHERE,
	OBB_BOX,
	MESH,
	CAPSULE,
	CYLINDER,
	NO_COLLISION
};

struct Capsule {
	Vector3 bottom;
	Vector3 top;
	float radius;
};

struct AABB {
	Vector3 min;
	Vector3 max;
};

struct Cylinder {
	Vector3 center = Vector3(0.0f, 0.0f, 0.0f);
	float radius = 0.0f;
	float min_y = 0.0f;
	float max_y = 0.0f;
};

class Entity {

public:
	static bool show_collision_debug;

	Entity() {}; 			// Constructor
	virtual ~Entity() {
		for (Entity* child : children)
			delete child;

		children.clear();
	}; 	// Destructor

	std::string name;
	ColliderType collider_type = ColliderType::NO_COLLISION;
	AABB local_aabb;
	Cylinder local_cylinder;
	bool is_collidable = false;
	Matrix44 model;

	Entity* parent = nullptr;
	std::vector<Entity*> children;

	void addChild(Entity* child);
	void removeChild(Entity* child);

	// Methods that should be overwritten
	// by derived classes 
	virtual void render(Camera* camera);
	virtual void update(float delta_time);

	// Some useful methods
	Matrix44 getGlobalMatrix();
	float distance(Entity* e);
	virtual AABB getAABB();
	virtual Capsule getCapsule();
	virtual Cylinder getCylinder();
};
