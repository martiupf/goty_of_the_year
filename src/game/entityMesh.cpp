#include "entityMesh.h"
#include "graphics/shader.h"
#include "graphics/texture.h"

namespace
{
    bool overlapsOnAxis(const Vector3& axis, const Vector3& a, const Vector3& b, const Vector3& c,
        const Vector3& halfsize)
    {
        if (axis.x * axis.x + axis.y * axis.y + axis.z * axis.z < 1e-12f)
            return true;

        const float projection_a = axis.dot(a);
        const float projection_b = axis.dot(b);
        const float projection_c = axis.dot(c);
        const float triangle_min = std::min(projection_a, std::min(projection_b, projection_c));
        const float triangle_max = std::max(projection_a, std::max(projection_b, projection_c));
        const float box_radius = halfsize.x * fabsf(axis.x)
            + halfsize.y * fabsf(axis.y)
            + halfsize.z * fabsf(axis.z);

        return triangle_min <= box_radius && triangle_max >= -box_radius;
    }

    bool triangleIntersectsAABB(const Vector3& vertex_a, const Vector3& vertex_b,
        const Vector3& vertex_c, const AABB& aabb)
    {
        const Vector3 center = (aabb.min + aabb.max) * 0.5f;
        const Vector3 halfsize = (aabb.max - aabb.min) * 0.5f;
        const Vector3 a = vertex_a - center;
        const Vector3 b = vertex_b - center;
        const Vector3 c = vertex_c - center;
        const Vector3 edges[] = { b - a, c - b, a - c };
        const Vector3 box_axes[] = {
            Vector3(1.0f, 0.0f, 0.0f),
            Vector3(0.0f, 1.0f, 0.0f),
            Vector3(0.0f, 0.0f, 1.0f)
        };

        for (const Vector3& axis : box_axes)
            if (!overlapsOnAxis(axis, a, b, c, halfsize))
                return false;

        if (!overlapsOnAxis(edges[0].cross(edges[1]), a, b, c, halfsize))
            return false;

        for (const Vector3& edge : edges)
            for (const Vector3& axis : box_axes)
                if (!overlapsOnAxis(edge.cross(axis), a, b, c, halfsize))
                    return false;

        return true;
    }
}

EntityMesh::EntityMesh(Mesh* mesh, const Material& material)
    : mesh(mesh), material(material) {
    if (!this->material.shader) {
        this->material.shader = Shader::Get("data/shaders/basic.vs", "data/shaders/light.fs");
    }
    if (!this->material.diffuse) {
        this->material.diffuse = Texture::Get("data/textures/missing.tga");
    }
    if (mesh) {
        Vector3 original_min = mesh->aabb_min;
        Vector3 original_max = mesh->aabb_max;

        Vector3 corners[8] = {
            Vector3(original_min.x, original_min.y, original_min.z),
            Vector3(original_max.x, original_min.y, original_min.z),
            Vector3(original_min.x, original_max.y, original_min.z),
            Vector3(original_max.x, original_max.y, original_min.z),

            Vector3(original_min.x, original_min.y, original_max.z),
            Vector3(original_max.x, original_min.y, original_max.z),
            Vector3(original_min.x, original_max.y, original_max.z),
            Vector3(original_max.x, original_max.y, original_max.z)
        };

        local_aabb.min = Vector3(
            FLT_MAX, FLT_MAX, FLT_MAX
        );

        local_aabb.max = Vector3(
            -FLT_MAX, -FLT_MAX, -FLT_MAX
        );

        for (int i = 0; i < 8; i++) {

            // Conversión de ejes.
            Vector3 p(
                corners[i].x,
                -corners[i].z,
                corners[i].y
            );

            local_aabb.min.x = std::min(local_aabb.min.x, p.x);
            local_aabb.min.y = std::min(local_aabb.min.y, p.y);
            local_aabb.min.z = std::min(local_aabb.min.z, p.z);

            local_aabb.max.x = std::max(local_aabb.max.x, p.x);
            local_aabb.max.y = std::max(local_aabb.max.y, p.y);
            local_aabb.max.z = std::max(local_aabb.max.z, p.z);
        }
    }
}

bool EntityMesh::testSphereCollision(Vector3 center, float radius, Vector3* collision_normal)
{
    if (!mesh)
        return false;

    Vector3 collision;
    Vector3 normal;

    if (isInstanced && !models.empty())
    {
        Matrix44 parent_matrix;
        if (parent)
            parent_matrix = parent->getGlobalMatrix();

        for (const Matrix44& instance_model : models)
        {
            Matrix44 global_matrix = parent ? instance_model * parent_matrix : instance_model;
            if (mesh->testSphereCollision(global_matrix, center, radius, collision, normal))
            {
                if (collision_normal)
                    *collision_normal = normal;
                return true;
            }
        }

        return false;
    }

    if (!mesh->testSphereCollision(getGlobalMatrix(), center, radius, collision, normal))
        return false;

    if (collision_normal)
        *collision_normal = normal;
    return true;
}

bool EntityMesh::testCapsuleCollision(const Capsule& capsule, Vector3* collision_normal, Vector3 movement)
{
    const Vector3 segment = capsule.top - capsule.bottom;
    const float segment_length = static_cast<float>(segment.length());
    const float sample_spacing = std::max(capsule.radius * 0.5f, 0.01f);
    const int intervals = std::max(1, static_cast<int>(std::ceil(segment_length / sample_spacing)));
    bool collided = false;
    float best_approach = -FLT_MAX;
    Vector3 best_normal;

    for (int i = 0; i <= intervals; ++i)
    {
        const float t = static_cast<float>(i) / intervals;
        const Vector3 center = capsule.bottom + segment * t;
        Vector3 normal;
        if (!testSphereCollision(center, capsule.radius, collision_normal ? &normal : nullptr))
            continue;

        collided = true;
        if (!collision_normal)
            return true;

        if (normal.length() > 0.001f)
            normal.normalize();
        if (normal.dot(movement) > 0.0f)
            normal *= -1.0f;

        const float approach = -normal.dot(movement);
        if (approach > best_approach)
        {
            best_approach = approach;
            best_normal = normal;
        }
    }

    if (collided && collision_normal)
        *collision_normal = best_normal;
    return collided;
}

bool EntityMesh::intersectsAABB(const AABB& aabb)
{
    if (!mesh)
        return false;

    const unsigned int vertex_count = mesh->getNumVertices();
    if (vertex_count < 3)
        return false;

    auto test_transform = [this, &aabb, vertex_count](const Matrix44& transform)
    {
        const BoundingBox world_box = transformBoundingBox(transform, mesh->box);
        const AABB mesh_aabb = {
            world_box.center - world_box.halfsize,
            world_box.center + world_box.halfsize
        };

        if (mesh_aabb.min.x > aabb.max.x || mesh_aabb.max.x < aabb.min.x
            || mesh_aabb.min.y > aabb.max.y || mesh_aabb.max.y < aabb.min.y
            || mesh_aabb.min.z > aabb.max.z || mesh_aabb.max.z < aabb.min.z)
            return false;

        auto get_vertex = [this](unsigned int index)
        {
            return mesh->interleaved.empty()
                ? mesh->vertices[index]
                : mesh->interleaved[index].vertex;
        };

        auto triangle_intersects = [&](unsigned int a, unsigned int b, unsigned int c)
        {
            if (a >= vertex_count || b >= vertex_count || c >= vertex_count)
                return false;

            return triangleIntersectsAABB(
                transform * get_vertex(a),
                transform * get_vertex(b),
                transform * get_vertex(c),
                aabb);
        };

        if (!mesh->indices.empty())
        {
            for (const Vector3u& triangle : mesh->indices)
                if (triangle_intersects(triangle.x, triangle.y, triangle.z))
                    return true;
        }
        else
        {
            for (unsigned int i = 0; i + 2 < vertex_count; i += 3)
                if (triangle_intersects(i, i + 1, i + 2))
                    return true;
        }

        return false;
    };

    if (isInstanced && !models.empty())
    {
        Matrix44 parent_matrix;
        if (parent)
            parent_matrix = parent->getGlobalMatrix();

        for (const Matrix44& instance_model : models)
        {
            const Matrix44 global_matrix = parent ? instance_model * parent_matrix : instance_model;
            if (test_transform(global_matrix))
                return true;
        }

        return false;
    }

    return test_transform(getGlobalMatrix());
}

//Render the mesh in the world
void EntityMesh::render(Camera* camera) {

    if (!mesh) return;

    bool shadow_pass = (World::instance && World::instance->is_shadow_pass);
    if (shadow_pass && !cast_shadows) {
        Entity::render(camera);
        return;
    }

    float max_distance = 150.0f;

    if (!isInstanced) {
        BoundingBox box = transformBoundingBox(getGlobalMatrix(), mesh->box);
        Vector3 center = box.center;
        float sphere_radius = box.halfsize.length();

        if (!shadow_pass && camera->eye.distance(center) - sphere_radius > max_distance)
            return;

        if (camera->testSphereInFrustum(center, sphere_radius) == CLIP_OUTSIDE)
            return;

        if (camera->testBoxInFrustum(center, box.halfsize) == CLIP_OUTSIDE)
            return;
    }


    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    Shader* shader = nullptr;


    if (animator && !mesh->bones.empty() && !shadow_pass) {
        shader = Shader::Get("data/shaders/animated.vs", "data/shaders/light.fs");
    }
    else {
        shader = (receive_lighting && !shadow_pass)
            ? material.shader
            : Shader::Get("data/shaders/basic.vs", "data/shaders/texture.fs");
    }

    if (!shader) return;

    shader->enable();
    shader->setUniform("u_viewprojection", camera->viewprojection_matrix);
    shader->setUniform("u_camera_pos", camera->eye);
    if (World::instance && !shadow_pass) {
        shader->setUniform("u_light_dir", World::instance->light_dir);
        shader->setUniform("u_light_color", World::instance->light_color);
        shader->setUniform("u_ambient_light", World::instance->ambient_light);

        if (World::instance->shadow_map) {
            shader->setTexture("u_shadow_map", World::instance->shadow_map, 1);
            shader->setUniform("u_light_viewprojection", World::instance->light_viewprojection);
            shader->setUniform("u_use_shadows", 1);
        }
        else {
            shader->setUniform("u_use_shadows", 0);
        }
        shader->setUniform("u_player1_pos", World::instance->player1_pos);
        shader->setUniform("u_player1_active", (receive_blob_shadows && World::instance->has_player1) ? 1 : 0);
        if (World::instance->player1_shadow_map) {
            shader->setTexture("u_player1_depth_map", World::instance->player1_shadow_map, 2);
            shader->setUniform("u_player1_vp", World::instance->player1_vp);
        }

        shader->setUniform("u_player2_pos", World::instance->player2_pos);
        shader->setUniform("u_player2_active", (receive_blob_shadows && World::instance->has_player2) ? 1 : 0);
        if (World::instance->player2_shadow_map) {
            shader->setTexture("u_player2_depth_map", World::instance->player2_shadow_map, 3);
            shader->setUniform("u_player2_vp", World::instance->player2_vp);
        }
    }

    if (material.diffuse) {
        shader->setTexture("u_texture", material.diffuse, 0);
    }
    shader->setUniform("u_color", material.color);

    if (isInstanced && !models.empty()) {
        Matrix44 parent_matrix;
        if (parent) {
            //Preguntar porque esto es con parents
            parent_matrix = parent->getGlobalMatrix();
        }

        for (const Matrix44& instance_model : models) {
            Matrix44 global_matrix = parent ? instance_model * parent_matrix : instance_model;

            BoundingBox inst_box = transformBoundingBox(global_matrix, mesh->box);
            Vector3 center = inst_box.center;
            float sphere_radius = inst_box.halfsize.length();

            if (!shadow_pass && camera->eye.distance(center) - sphere_radius > max_distance)
                continue;

            if (camera->testSphereInFrustum(center, sphere_radius) == CLIP_OUTSIDE)
                continue;

            if (camera->testBoxInFrustum(center, inst_box.halfsize) == CLIP_OUTSIDE)
                continue;

            shader->setUniform("u_model", global_matrix);

            if (animator && !shadow_pass) {
                mesh->renderAnimated(GL_TRIANGLES, &animator->getCurrentSkeleton());
            }
            else {
                mesh->render(GL_TRIANGLES);
            }
        }
    }
    else {
        shader->setUniform("u_model", getGlobalMatrix());

        if (animator && !mesh->bones.empty() && !shadow_pass) {

            Skeleton& sk = animator->getCurrentSkeleton();

            mesh->renderAnimated(GL_TRIANGLES, &sk);

        }
        else {
            mesh->render(GL_TRIANGLES);
        }
    }

    //debug
    shader->disable();

    // Dibujar los hijos normalmente
    Entity::render(camera);

    // Dibujar AABB si la entidad tiene colision
    if (Entity::show_collision_debug && !shadow_pass && is_collidable && collider_type == ColliderType::AABB_BOX)
    {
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
        glDisable(GL_DEPTH_TEST);

        glColor3f(0.0f, 1.0f, 0.0f);

        glBegin(GL_LINES);

        for (int i = 0; i < 12; ++i)
        {
            glVertex3fv(&corners[indices[i][0]].x);
            glVertex3fv(&corners[indices[i][1]].x);
        }

        glEnd();

        glEnable(GL_DEPTH_TEST);
        glColor3f(1.0f, 1.0f, 1.0f);
    }
    else if (Entity::show_collision_debug && !shadow_pass && is_collidable && collider_type == ColliderType::CYLINDER)
    {
        Cylinder cyl = getCylinder();
        const int segs = 512;

        glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT);
        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        glColor4f(0.0f, 1.0f, 0.0f, 0.16f);
        glBegin(GL_TRIANGLE_STRIP);
        for (int i = 0; i <= segs; ++i)
        {
            float angle = (2.0f * PI * i) / segs;
            float x = cosf(angle) * cyl.radius;
            float z = sinf(angle) * cyl.radius;
            glVertex3f(cyl.center.x + x, cyl.min_y, cyl.center.z + z);
            glVertex3f(cyl.center.x + x, cyl.max_y, cyl.center.z + z);
        }
        glEnd();

        glBegin(GL_TRIANGLE_FAN);
        glVertex3f(cyl.center.x, cyl.max_y, cyl.center.z);
        for (int i = 0; i <= segs; ++i)
        {
            float angle = (2.0f * PI * i) / segs;
            glVertex3f(cyl.center.x + cosf(angle) * cyl.radius, cyl.max_y,
                cyl.center.z + sinf(angle) * cyl.radius);
        }
        glEnd();

        glBegin(GL_TRIANGLE_FAN);
        glVertex3f(cyl.center.x, cyl.min_y, cyl.center.z);
        for (int i = segs; i >= 0; --i)
        {
            float angle = (2.0f * PI * i) / segs;
            glVertex3f(cyl.center.x + cosf(angle) * cyl.radius, cyl.min_y,
                cyl.center.z + sinf(angle) * cyl.radius);
        }
        glEnd();

        glColor4f(0.0f, 1.0f, 0.0f, 0.9f);
        glBegin(GL_LINE_LOOP);
        for (int i = 0; i < segs; ++i)
        {
            float angle = (2.0f * PI * i) / segs;
            glVertex3f(cyl.center.x + cosf(angle) * cyl.radius, cyl.max_y,
                cyl.center.z + sinf(angle) * cyl.radius);
        }
        glEnd();

        glBegin(GL_LINE_LOOP);
        for (int i = 0; i < segs; ++i)
        {
            float angle = (2.0f * PI * i) / segs;
            glVertex3f(cyl.center.x + cosf(angle) * cyl.radius, cyl.min_y,
                cyl.center.z + sinf(angle) * cyl.radius);
        }
        glEnd();

        glBegin(GL_LINES);
        for (int i = 0; i < segs; i += segs / 4)
        {
            float angle = (2.0f * PI * i) / segs;
            float x = cosf(angle) * cyl.radius;
            float z = sinf(angle) * cyl.radius;
            glVertex3f(cyl.center.x + x, cyl.min_y, cyl.center.z + z);
            glVertex3f(cyl.center.x + x, cyl.max_y, cyl.center.z + z);
        }
        glEnd();

        glPopAttrib();
    }
}

void EntityMesh::update(float elapsed_time) {
    Entity::update(elapsed_time);
}