#pragma once

#include "framework/entities/entity.h"

class Player;
struct PunchOBB;

bool testAABBvsAABB(const AABB& a, const AABB& b);
bool testAABBvsCylinder(const AABB& aabb, const Cylinder& cylinder);
bool testCapsulevsAABB(const Capsule& cap, const AABB& aabb);
bool testCapsulevsCapsule(const Capsule& a, const Capsule& b);
bool testCapsulevsCylinder(const Capsule& capsule, const Cylinder& cylinder);
bool testOBBvsAABB(const PunchOBB& obb, const AABB& aabb);
bool testOBBvsCapsule(const PunchOBB& obb, const Capsule& cap);

class Collider {
public:
    ColliderType type;
    bool checkCollision(Player* player, Entity* map_entity);
};