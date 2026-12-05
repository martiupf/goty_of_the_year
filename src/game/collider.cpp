#include "collider.h"
#include "player.h"
#include "entityMesh.h"
#include <cmath>
#include <algorithm>
#include <vector>

bool testAABBvsAABB(const AABB& a, const AABB& b)
{
    return (a.min.x < b.max.x && a.max.x > b.min.x) &&
        (a.min.y < b.max.y && a.max.y > b.min.y) &&
        (a.min.z < b.max.z && a.max.z > b.min.z);
}

bool testAABBvsCylinder(const AABB& aabb, const Cylinder& cylinder)
{
    if (aabb.max.y < cylinder.min_y || aabb.min.y > cylinder.max_y)
        return false;

    float closest_x = std::max(aabb.min.x, std::min(cylinder.center.x, aabb.max.x));
    float closest_z = std::max(aabb.min.z, std::min(cylinder.center.z, aabb.max.z));
    float dx = cylinder.center.x - closest_x;
    float dz = cylinder.center.z - closest_z;
    return dx * dx + dz * dz <= cylinder.radius * cylinder.radius;
}

bool testAABBvsMesh(const AABB& aabb, EntityMesh* mesh)
{
    return mesh && mesh->intersectsAABB(aabb);
}

bool testCapsulevsAABB(const Capsule& cap, const AABB& aabb)
{
    float closest_seg_y;
    if (aabb.max.y < cap.bottom.y) closest_seg_y = cap.bottom.y;
    else if (aabb.min.y > cap.top.y) closest_seg_y = cap.top.y;
    else closest_seg_y = std::max(cap.bottom.y, std::min(cap.top.y,
        std::max(aabb.min.y, std::min(cap.bottom.y, aabb.max.y))));

    float cx = std::max(aabb.min.x, std::min(cap.bottom.x, aabb.max.x));
    float cy = std::max(aabb.min.y, std::min(closest_seg_y, aabb.max.y));
    float cz = std::max(aabb.min.z, std::min(cap.bottom.z, aabb.max.z));

    float dx = cap.bottom.x - cx;
    float dy = closest_seg_y - cy;
    float dz = cap.bottom.z - cz;

    return (dx * dx + dy * dy + dz * dz) < (cap.radius * cap.radius);
}

bool testOBBvsAABB(const PunchOBB& obb, const AABB& aabb)
{
    float obb_min_y = obb.center.y - obb.half_extents.y;
    float obb_max_y = obb.center.y + obb.half_extents.y;
    if (obb_max_y < aabb.min.y || obb_min_y > aabb.max.y)
        return false;

    float aabb_cx = (aabb.min.x + aabb.max.x) * 0.5f;
    float aabb_cz = (aabb.min.z + aabb.max.z) * 0.5f;
    float aabb_hx = (aabb.max.x - aabb.min.x) * 0.5f;
    float aabb_hz = (aabb.max.z - aabb.min.z) * 0.5f;

    float dx = obb.center.x - aabb_cx;
    float dz = obb.center.z - aabb_cz;

    float axes[4][2] = {
        { 1.0f, 0.0f },
        { 0.0f, 1.0f },
        { obb.right.x, obb.right.z },
        { obb.forward.x, obb.forward.z }
    };

    for (int i = 0; i < 4; ++i) {
        float ax = axes[i][0];
        float az = axes[i][1];

        float dist = fabsf(dx * ax + dz * az);
        float r_aabb = aabb_hx * fabsf(ax) + aabb_hz * fabsf(az);
        float r_obb = obb.half_extents.x * fabsf(obb.right.x * ax + obb.right.z * az)
            + obb.half_extents.z * fabsf(obb.forward.x * ax + obb.forward.z * az);

        if (dist > r_aabb + r_obb)
            return false;
    }

    return true;
}

bool testOBBvsCapsule(const PunchOBB& obb, const Capsule& cap)
{
    Vector3 d_bot = cap.bottom - obb.center;
    Vector3 d_top = cap.top - obb.center;

    Vector3 local_bot(d_bot.dot(obb.right), d_bot.y, d_bot.dot(obb.forward));
    Vector3 local_top(d_top.dot(obb.right), d_top.y, d_top.dot(obb.forward));

    float min_y = std::min(local_bot.y, local_top.y);
    float max_y = std::max(local_bot.y, local_top.y);

    float closest_seg_y;
    if (obb.half_extents.y < min_y) closest_seg_y = min_y;
    else if (-obb.half_extents.y > max_y) closest_seg_y = max_y;
    else closest_seg_y = std::max(min_y, std::min(max_y, 0.0f));

    float cx = std::max(-obb.half_extents.x, std::min(local_bot.x, obb.half_extents.x));
    float cy = std::max(-obb.half_extents.y, std::min(closest_seg_y, obb.half_extents.y));
    float cz = std::max(-obb.half_extents.z, std::min(local_bot.z, obb.half_extents.z));

    float dx = local_bot.x - cx;
    float dy = closest_seg_y - cy;
    float dz = local_bot.z - cz;

    return (dx * dx + dy * dy + dz * dz) < (cap.radius * cap.radius);
}

bool testCapsulevsCapsule(const Capsule& a, const Capsule& b)
{
    // Distancia vertical mínima entre los dos segmentos [bottom.y, top.y]
    float dy = 0.0f;
    if (a.top.y < b.bottom.y) dy = b.bottom.y - a.top.y;
    else if (b.top.y < a.bottom.y) dy = a.bottom.y - b.top.y;

    float dx = a.bottom.x - b.bottom.x;
    float dz = a.bottom.z - b.bottom.z;
    float r_sum = a.radius + b.radius;

    return (dx * dx + dy * dy + dz * dz) < (r_sum * r_sum);
}

bool testCapsulevsCylinder(const Capsule& capsule, const Cylinder& cylinder)
{
    float vertical_gap = 0.0f;
    if (capsule.top.y < cylinder.min_y)
        vertical_gap = cylinder.min_y - capsule.top.y;
    else if (capsule.bottom.y > cylinder.max_y)
        vertical_gap = capsule.bottom.y - cylinder.max_y;

    float dx = capsule.bottom.x - cylinder.center.x;
    float dz = capsule.bottom.z - cylinder.center.z;
    float horizontal_gap = std::max(std::sqrt(dx * dx + dz * dz) - cylinder.radius, 0.0f);

    return horizontal_gap * horizontal_gap + vertical_gap * vertical_gap
        < capsule.radius * capsule.radius;
}