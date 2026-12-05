#include "entityMesh.h"
#include "graphics/shader.h"
#include "graphics/texture.h"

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