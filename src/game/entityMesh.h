#pragma once

#include "framework/entities/entity.h"
#include "graphics/mesh.h"
#include "world.h"
#include "framework/animation.h"

#define sRenderData MaterialRenderData
#include "graphics/material.h"
#undef sRenderData

#include "framework/camera.h"

class EntityMesh : public Entity {
public:
    EntityMesh(Mesh* mesh, const Material& material);
    Animator* animator = nullptr;

    Mesh* mesh = nullptr;
    Material material;
    bool isInstanced = false;
    bool receive_lighting = true;
    bool cast_shadows = true;
    bool receive_blob_shadows = true;
    std::vector<Matrix44> models;

    bool testSphereCollision(Vector3 center, float radius, Vector3* collision_normal = nullptr);
    bool testCapsuleCollision(const Capsule& capsule, Vector3* collision_normal = nullptr,
        Vector3 movement = Vector3(0.0f, 0.0f, 0.0f));
    bool intersectsAABB(const AABB& aabb);

    void render(Camera* camera) override;
    void update(float elapsed_time) override;
};