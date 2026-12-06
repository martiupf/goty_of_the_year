#include "scene_parser.h"

#include "graphics/material.h"
#include "graphics/mesh.h"

#include "framework/utils.h"

#include <fstream>
#include <algorithm>
#include <cctype>
#include <iostream>
#include <cstdlib>
#include <filesystem>

bool SceneParser::parse(const char* filename, Entity* root)
{
    meshes_to_load.clear();
    player_spawn_points.clear();
    weapon_spawn_points.clear();

    std::cout << " + Scene loading: "
        << filename << "..." << std::endl;

    std::ifstream file(filename);

    if (!file.good()) {
        std::cerr << "Scene [ERROR] File not found!"
            << std::endl;
        return false;
    }

    std::string scene_info;
    std::string mesh_name;
    std::string model_data;
    const std::filesystem::path scene_directory = std::filesystem::path(filename).parent_path();

    file >> scene_info;
    file >> scene_info;

    int mesh_count = 0;

    // Leer los objetos de la escena.
    while (file >> mesh_name >> model_data)
    {
        if (mesh_name.empty() || mesh_name[0] == '#')
            continue;

        // Obtener los 16 valores de la matriz.
        std::vector<std::string> tokens =
            tokenize(model_data, ",");

        Matrix44 model;

        for (int t = 0; t < tokens.size() && t < 16; ++t) {
            model.m[t] = (float)atof(tokens[t].c_str());
        }

        std::string object_name_lower = mesh_name;
        std::transform(
            object_name_lower.begin(),
            object_name_lower.end(),
            object_name_lower.begin(),
            [](unsigned char c) {
                return (char)std::tolower(c);
            }
        );

        if (object_name_lower.rfind("spawn_", 0) == 0) {
            if (object_name_lower.rfind("spawn_player", 0) == 0)
                player_spawn_points.push_back(Vector3(model.m[12], model.m[13], model.m[14]));
            else if (object_name_lower.rfind("spawn_weapon", 0) == 0)
                weapon_spawn_points.push_back(Vector3(model.m[12], model.m[13], model.m[14]));
            continue;
        }

        // Agrupar objetos que utilizan la misma malla.
        sRenderData& render_data = meshes_to_load[mesh_name];

        render_data.models.push_back(model);

        mesh_count++;
    }

    // Crear las entidades.
    bool mesh_load_failed = false;
    for (auto data : meshes_to_load)
    {
        mesh_name = (scene_directory / data.first).string();

        sRenderData& render_data = data.second;

        if (render_data.models.empty())
            continue;

        Material mat = render_data.material;

        EntityMesh* new_entity = nullptr;



        Mesh* mesh = Mesh::Get(mesh_name.c_str());

        if (!mesh) {
            std::cerr << "Error loading mesh: "
                << mesh_name << std::endl;
            mesh_load_failed = true;
            continue;
        }

        new_entity = new EntityMesh(mesh, mat);

        if (!new_entity)
            continue;

        // Guardar el nombre original.
        new_entity->name = data.first;

        // Convertir el nombre a minúsculas y extraer el nombre base del archivo (sin carpetas)
        std::string name_lower = data.first;
        std::transform(
            name_lower.begin(),
            name_lower.end(),
            name_lower.begin(),
            [](unsigned char c) {
                return (char)std::tolower(c);
            }
        );

        size_t last_slash = name_lower.find_last_of("/\\");
        std::string base_name = (last_slash != std::string::npos)
            ? name_lower.substr(last_slash + 1)
            : name_lower;

        // Detectar objetos colisionables.
        if (name_lower.find("aabb") != std::string::npos)
        {
            new_entity->is_collidable = true;
            new_entity->collider_type =
                ColliderType::AABB_BOX;

            // 1. Sacar la escala de la matriz del objeto (ej. 40, 0.5, 40)
            const Matrix44& m = render_data.models[0];
            Vector3 scale(
                Vector3(m.m[0], m.m[1], m.m[2]).length(),
                Vector3(m.m[4], m.m[5], m.m[6]).length(),
                Vector3(m.m[8], m.m[9], m.m[10]).length()
            );

            // 2. Aplicar el tamaño real de la malla escalado al AABB
            Vector3 b_min = mesh->box.center - mesh->box.halfsize;
            Vector3 b_max = mesh->box.center + mesh->box.halfsize;

            new_entity->local_aabb.min = Vector3(b_min.x * scale.x, b_min.y * scale.y, b_min.z * scale.z);
            new_entity->local_aabb.max = Vector3(b_max.x * scale.x, b_max.y * scale.y, b_max.z * scale.z);
        }
        else if (base_name.rfind("cyl", 0) == 0)
        {
            new_entity->is_collidable = true;
            new_entity->collider_type = ColliderType::CYLINDER;

            Vector3 b_min = mesh->box.center - mesh->box.halfsize;
            Vector3 b_max = mesh->box.center + mesh->box.halfsize;

            new_entity->local_cylinder.center = mesh->box.center;
            new_entity->local_cylinder.radius = std::max(mesh->box.halfsize.x, mesh->box.halfsize.z);
            new_entity->local_cylinder.min_y = b_min.y;
            new_entity->local_cylinder.max_y = b_max.y;
        }
        else if (base_name.rfind("mesh", 0) == 0)
        {
            if (!mesh->createCollisionModel())
            {
                std::cerr << "Error creating collision model for mesh: "
                    << mesh_name << std::endl;
                mesh_load_failed = true;
                continue;
            }

            new_entity->is_collidable = true;
            new_entity->collider_type = ColliderType::MESH;
        }
        else
        {
            new_entity->is_collidable = false;
            new_entity->collider_type =
                ColliderType::NO_COLLISION;
        }

        // Configurar instancing.
        if (render_data.models.size() > 1)
        {
            new_entity->isInstanced = true;
            new_entity->models = render_data.models;
        }
        else
        {
            new_entity->model = render_data.models[0];
        }

        // Añadir la entidad al escenario.
        root->addChild(new_entity);
    }

    if (mesh_load_failed) {
        std::cerr << "Scene [ERROR] One or more meshes could not be loaded" << std::endl;
        return false;
    }

    std::cout << "Scene [OK] Meshes added: "
        << mesh_count << std::endl;

    return true;
}
