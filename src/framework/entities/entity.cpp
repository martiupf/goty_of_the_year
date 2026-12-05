#include "entity.h"
#include "framework/camera.h"

#include <algorithm>

bool Entity::show_collision_debug = false;

void Entity::render(Camera* camera)
{
	for (int i = 0; i < children.size(); ++i) {
		children[i]->render(camera);
	}
}

void Entity::update(float delta_time)
{
	for (int i = 0; i < children.size(); ++i) {
		children[i]->update(delta_time);
	}
}

void Entity::addChild(Entity* child)
{
	if (child->parent) {
		std::cerr << "Child has already a parent, remove it first!" << std::endl;
		return;
	}

	// Checks if it's already a child
	auto it = std::find(children.begin(), children.end(), child);
	if (it != children.end()) {
		std::cerr << "Entity is already one of the children!" << std::endl;
		return;
	}

	child->parent = this;
	children.push_back(child);
}

void Entity::removeChild(Entity* child)
{
	// Checks if it's a child
	auto it = std::find(children.begin(), children.end(), child);
	if (it == children.end()) {
		std::cerr << "Entity is not a child!!" << std::endl;
		return;
	}

	children.erase(it);
	child->parent = nullptr;
}

Matrix44 Entity::getGlobalMatrix()
{
	if (parent)
		return model * parent->getGlobalMatrix();
	return model;
}

float Entity::distance(Entity* e)
{
	return model.getTranslation().distance(e->model.getTranslation());
}
/*
void Entity::destroy() {

}*/

AABB Entity::getAABB()
{
	Vector3 pos = getGlobalMatrix().getTranslation();

	AABB world_aabb;
	world_aabb.min = pos + local_aabb.min;
	world_aabb.max = pos + local_aabb.max;
	return world_aabb;
}

Capsule Entity::getCapsule()
{
	Vector3 pos = getGlobalMatrix().getTranslation();
	return { pos, pos, 0.5f };
}

Cylinder Entity::getCylinder()
{
	Matrix44 global_matrix = getGlobalMatrix();
	Cylinder cylinder = local_cylinder;
	cylinder.center = global_matrix * local_cylinder.center;

	float horizontal_scale = std::max(
		static_cast<float>(global_matrix.rightVector().length()),
		static_cast<float>(global_matrix.frontVector().length()));
	float vertical_scale = static_cast<float>(global_matrix.topVector().length());
	cylinder.radius *= horizontal_scale;

	float half_height = (local_cylinder.max_y - local_cylinder.min_y) * 0.5f * vertical_scale;
	cylinder.min_y = cylinder.center.y - half_height;
	cylinder.max_y = cylinder.center.y + half_height;
	return cylinder;
}