#include "game.h"
#include "scene_parser/scene_parser.h"
#include "framework/animation.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <map>
#include <random>
#include <tuple>

#define LINE_WIDTH 4

float angle = 0;
float mouse_speed = 100.0f;

Game* Game::instance = NULL;

namespace
{
	constexpr float WEAPON_SPAWN_INTERVAL = 5.0f;
	constexpr size_t MAX_GROUND_WEAPONS = 4;

	std::string normalizeMapName(std::string name)
	{
		std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
			if (c == ' ' || c == '-')
				return '_';
			return static_cast<char>(std::tolower(c));
		});
		return name;
	}

	std::vector<std::string> discoverMapScenes()
	{
		const std::filesystem::path maps_directory("data/maps");
		std::vector<std::string> discovered_maps;

		if (!std::filesystem::exists(maps_directory) || !std::filesystem::is_directory(maps_directory)) {
			std::cerr << "[ERROR] Map directory not found: " << maps_directory.string() << std::endl;
			return discovered_maps;
		}

		for (const auto& map_directory : std::filesystem::directory_iterator(maps_directory)) {
			if (!map_directory.is_directory())
				continue;

			std::vector<std::filesystem::path> scene_files;
			for (const auto& entry : std::filesystem::recursive_directory_iterator(map_directory.path())) {
				if (!entry.is_regular_file())
					continue;

				if (normalizeMapName(entry.path().extension().string()) == ".scene")
					scene_files.push_back(entry.path());
			}

			if (scene_files.empty())
				continue;

			const std::string expected_name = normalizeMapName(map_directory.path().filename().string());
			std::vector<std::filesystem::path> matching_scenes;
			for (const auto& scene_file : scene_files) {
				if (normalizeMapName(scene_file.stem().string()) == expected_name)
					matching_scenes.push_back(scene_file);
			}

			if (matching_scenes.size() == 1) {
				discovered_maps.push_back(matching_scenes.front().string());
			}
			else if (matching_scenes.size() > 1) {
				std::cerr << "[WARNING] Multiple scenes match map folder "
					<< map_directory.path().string() << "; skipping it" << std::endl;
			}
			else if (scene_files.size() == 1) {
				discovered_maps.push_back(scene_files.front().string());
			}
			else {
				std::cerr << "[WARNING] Multiple scenes found in map folder "
					<< map_directory.path().string()
					<< " without a name matching the folder; skipping it" << std::endl;
			}
		}

		std::sort(discovered_maps.begin(), discovered_maps.end());
		return discovered_maps;
	}

	void showLoadingScreen(int width, int height)
	{
		const std::string text = "Loading...";
		const float scale = 2.5f;
		const float text_width = static_cast<float>(text.length()) * 8.0f * scale;
		GLint previous_draw_buffer = GL_BACK;

		glGetIntegerv(GL_DRAW_BUFFER, &previous_draw_buffer);
		glDrawBuffer(GL_FRONT);
		glViewport(0, 0, width, height);
		glUseProgram(0);
		const float text_x = (width - text_width) * 0.5f;
		const float text_y = 20.0f;
		drawText(text_x + 2.0f, text_y + 2.0f, text, Vector3(0.0f, 0.0f, 0.0f), scale);
		drawText(text_x, text_y, text, Vector3(1.0f, 1.0f, 1.0f), scale);
		glFinish();
		glDrawBuffer(previous_draw_buffer);
	}
}

bool Game::transferSkinningDataByPosition(Mesh* target, const Mesh* source)
{
	if (!target || !source)
	{
		std::cerr << "[SKINNING] Cannot transfer data: a mesh failed to load" << std::endl;
		return false;
	}

	const size_t source_vertex_count = source->interleaved.empty() ? source->vertices.size() : source->interleaved.size();
	const size_t target_vertex_count = target->interleaved.empty() ? target->vertices.size() : target->interleaved.size();
	if (source->bones.size() != source_vertex_count || source->weights.size() != source_vertex_count)
	{
		std::cerr << "[SKINNING] Invalid source skinning data" << std::endl;
		return false;
	}

	using PositionKey = std::tuple<float, float, float>;
	std::map<PositionKey, size_t> source_vertices;
	for (size_t i = 0; i < source_vertex_count; ++i)
	{
		const Vector4& current_weights = source->weights[i];
		if (current_weights.x + current_weights.y + current_weights.z + current_weights.w <= 0.0f)
			continue;

		const Vector3& position = source->interleaved.empty() ? source->vertices[i] : source->interleaved[i].vertex;
		const PositionKey key = std::make_tuple(position.x, position.y, position.z);
		auto inserted = source_vertices.emplace(key, i);
		if (!inserted.second)
		{
			const size_t existing = inserted.first->second;
			const Vector4ub& existing_bones = source->bones[existing];
			const Vector4ub& current_bones = source->bones[i];
			const Vector4& existing_weights = source->weights[existing];
			if (existing_bones.x != current_bones.x || existing_bones.y != current_bones.y ||
				existing_bones.z != current_bones.z || existing_bones.w != current_bones.w ||
				existing_weights.x != current_weights.x || existing_weights.y != current_weights.y ||
				existing_weights.z != current_weights.z || existing_weights.w != current_weights.w)
			{
				std::cerr << "[SKINNING] Conflicting weights for a shared vertex" << std::endl;
				return false;
			}
		}
	}

	std::vector<Vector4ub> bones(target_vertex_count);
	std::vector<Vector4> weights(target_vertex_count);
	for (size_t i = 0; i < target_vertex_count; ++i)
	{
		const Vector3& position = target->interleaved.empty() ? target->vertices[i] : target->interleaved[i].vertex;
		auto source_vertex = source_vertices.find(std::make_tuple(position.x, position.y, position.z));
		if (source_vertex == source_vertices.end())
		{
			std::cerr << "[SKINNING] No animation weights found for target mesh vertex " << i << std::endl;
			return false;
		}

		bones[i] = source->bones[source_vertex->second];
		weights[i] = source->weights[source_vertex->second];
	}

	target->bones.swap(bones);
	target->weights.swap(weights);
	target->bones_info = source->bones_info;
	target->bind_matrix = source->bind_matrix;
	target->uploadToVRAM();

	std::cout << "[SKINNING] Applied animation weights to " << target_vertex_count
		<< " target mesh vertices using " << source_vertices.size() << " weighted source positions" << std::endl;
	return true;
}

Game::Game(int window_width, int window_height, SDL_Window* window)
{
	printf("updated");
	this->window_width = window_width;
	this->window_height = window_height;
	this->window = window;
	instance = this;
	must_exit = false;

	fps = 0;
	frame = 0;
	time = 0.0f;
	elapsed_time = 0.0f;

	mouse_locked = false;
	SDL_ShowCursor(SDL_ENABLE);
	SDL_SetRelativeMouseMode(SDL_FALSE);

	glEnable(GL_CULL_FACE);
	glEnable(GL_DEPTH_TEST);

	preloadGameAssets();

	Audio::Init();
	initTitle();
}

void checkBoneMap(Animation* animation)
{
	std::cout << "\nComprobando: " << animation->name << std::endl;

	for (int i = 0; i < animation->num_animated_bones; ++i)
	{
		int bone_index = animation->bones_map[i];

		if (bone_index < 0 || bone_index >= animation->skeleton.num_bones)
		{
			std::cout << "ERROR: indice incorrecto en bones_map["
				<< i << "] = " << bone_index << std::endl;
		}
	}
}

void Game::preloadGameAssets()
{
	player1_mesh = Mesh::Get("data/mario/Untitled.obj");
	player2_mesh = Mesh::Get("data/kevin/Untitled.obj");

	if (!player1_mesh || !player2_mesh)
		std::cout << "Error cargando los modelos de los jugadores" << std::endl;

	bool previous_use_binary = Mesh::use_binary;
	Mesh::use_binary = false;
	Mesh* animation_source_mesh = Mesh::Get("data/mario/running.MESH");
	Mesh::use_binary = previous_use_binary;

	if (player1_mesh && player2_mesh && animation_source_mesh)
	{
		transferSkinningDataByPosition(player1_mesh, animation_source_mesh);
		transferSkinningDataByPosition(player2_mesh, animation_source_mesh);
	}

	Mesh::Get("data/extra_models/fireball.obj");

	const char* animations[] = {
		"data/mario/idle.skanim",
		"data/mario/running.skanim",
		"data/mario/jump.skanim",
		"data/mario/punch.skanim",
		"data/mario/sword.skanim",
		"data/mario/dance.skanim",
		"data/mario/sad.skanim"
	};

	for (const char* path : animations) {
		if (!Animation::Get(path))
			std::cerr << "[ERROR] Failed to load animation: " << path << std::endl;
	}

	// Shaders
	Shader::Get("data/shaders/basic.vs", "data/shaders/light.fs");
	Shader::Get("data/shaders/basic.vs", "data/shaders/texture.fs");
	Shader::Get("data/shaders/animated.vs", "data/shaders/light.fs");
	Shader::Get("data/shaders/skybox.vs", "data/shaders/skybox.fs");

	map_files = discoverMapScenes();

	for (const std::string& filename : map_files)
	{
		Entity* temporary_root = new Entity();

		SceneParser parser;
		if (!parser.parse(filename.c_str(), temporary_root))
		{
			std::cerr << "[ERROR] Could not preload map: "
				<< filename << std::endl;
		}

		delete temporary_root;
	}

	std::cout << "[OK] Maps preloaded: " << map_files.size() << std::endl;
}

void Game::initTitle() {
	title_background = Texture::Get("data/textures/title_background2.png");
	title = Texture::Get("data/textures/title3.png");

	start_button = new Button(window_width / 2.0f -  200.0f, 300, 400, 60, Texture::Get("data/textures/start_button2.png") );
	tutorial_button = new Button(window_width / 2.0f -  200.0f, 400, 400, 60, Texture::Get("data/textures/tutorial_button.png"));

	tutorial = Texture::Get("data/textures/tutorial.png");

	playMenuMusic();
}

void setPreviewLighting(Entity* entity)
{
	EntityMesh* entity_mesh = dynamic_cast<EntityMesh*>(entity);

	if (entity_mesh)
		entity_mesh->receive_lighting = false;

	for (Entity* child : entity->children)
		setPreviewLighting(child);
}

void Game::loadMapPreview(const char* filename) {
	if (preview_root) delete preview_root;

	preview_root = new Entity();
	SceneParser parser;

	if (!parser.parse(filename, preview_root)) std::cerr << "Error loading map preview: " << filename << std::endl;
	preview_angle = 0.0f;

	setPreviewLighting(preview_root);

	if (!preview_camera) preview_camera = new Camera();
	preview_camera->setPerspective(45.0f, (window_width / 2.0f) / (float)window_height, 0.1f, 500.0f);
}

void Game::updateMapPreview(float delta_time)
{
	if (!preview_camera || !preview_root) return;
	preview_angle += delta_time * 0.35f;

	float x = sinf(preview_angle) * preview_distance;
	float z = cosf(preview_angle) * preview_distance;

	Vector3 eye( preview_center.x + x, preview_center.y + preview_height, preview_center.z + z);
	preview_camera->lookAt(eye, preview_center, Vector3(0, 1, 0));
}

void Game::renderMapPreview()
{
	if (!preview_root || !preview_camera) return;

	glViewport( window_width/ 2.5f, 0, window_width / 2, window_height);
	glEnable(GL_DEPTH_TEST);

	preview_camera->enable();
	preview_root->render(preview_camera);
}

void Game::initMapSelect()
{
	selected_map = 0;
	if (map_files.empty()) {
		std::cerr << "[ERROR] No map scenes found in data/maps" << std::endl;
		game_state = TITLE;
		return;
	}

	playMenuMusic();

	map_select_background = Texture::Get("data/textures/title_background3.png");
	left_arrow = new Button(20, 250, 30, 30, Texture::Get("data/textures/left_arrow.png") );
	right_arrow = new Button(window_width - 50, 250, 30, 30, Texture::Get("data/textures/right_arrow.png"));
	play_map_button = new Button(window_width / 6, window_height / 2, 200, 70, Texture::Get("data/textures/start_button2.png"));

	loadMapPreview(map_files[selected_map].c_str());
}

void Game::initBattle() {

	showLoadingScreen(window_width, window_height);

	std::cout << "BATTLE 1: entrando en initBattle" << std::endl;

	const std::pair<const char*, const char*> combat_shaders[] = {
		{ "data/shaders/basic.vs", "data/shaders/light.fs" },
		{ "data/shaders/basic.vs", "data/shaders/texture.fs" },
		{ "data/shaders/animated.vs", "data/shaders/light.fs" }
	};

	for (const auto& shader_files : combat_shaders) {
		if (!Shader::Get(shader_files.first, shader_files.second)) {
			std::cerr << "[ERROR] Failed to preload combat shader: "
				<< shader_files.first << ", " << shader_files.second << std::endl;
			return;
		}
	}

	float half_aspect = ((window_width - LINE_WIDTH) * 0.5f) / (float)window_height;

	camera1 = new Camera();
	camera1->lookAt(Vector3(0.f, 15.f, 25.f), Vector3(0.f, 0.f, 0.f), Vector3(0.f, 1.f, 0.f));
	camera1->setPerspective(70.f, half_aspect, 0.1f, 10000.f);

	camera2 = new Camera();
	camera2->lookAt(Vector3(0.f, 15.f, 25.f), Vector3(0.f, 0.f, 0.f), Vector3(0.f, 1.f, 0.f));
	camera2->setPerspective(70.f, half_aspect, 0.1f, 10000.f);

	std::cout << "BATTLE 2: camaras creadas" << std::endl;

	if (!shadow_fbo) {
		shadow_fbo = new FBO();
		shadow_fbo->setDepthOnly(4096, 4096);
	}
	if (!player1_shadow_fbo) {
		player1_shadow_fbo = new FBO();
		player1_shadow_fbo->setDepthOnly(256, 256);
	}
	if (!player2_shadow_fbo) {
		player2_shadow_fbo = new FBO();
		player2_shadow_fbo->setDepthOnly(256, 256);
	}
	if (!light_camera) {
		light_camera = new Camera();
	}

	SDL_ShowCursor(!mouse_locked);
	camera_mode = THIRD_PERSON;

	std::cout << "BATTLE 3: FBOs y light_camera preparados" << std::endl;

	if (!loadMap(map_files[selected_map].c_str()))
		return;

	std::cout << "BATTLE 4: mapa cargado" << std::endl;

	World* world = World::getInstance();

	Vector3 player1_start(-3, 0, 0);
	Vector3 player2_start(3, 0, 0);
	if (player_spawn_points.size() >= 2) {
		std::vector<Vector3> shuffled_spawns = player_spawn_points;
		std::random_device random_device;
		std::mt19937 random_engine(random_device());
		std::shuffle(shuffled_spawns.begin(), shuffled_spawns.end(), random_engine);
		player1_start = shuffled_spawns[0];
		player2_start = shuffled_spawns[1];
	}
	else {
		std::cerr << "[WARNING] Fewer than two player spawns found; using default positions"
			<< std::endl;
	}

	player1 = new Player(player1_start, player1_mesh);
	std::cout << "BATTLE 11: player1 creado" << std::endl;

	player2 = new Player(player2_start, player2_mesh);
	std::cout << "BATTLE 12: player2 creado" << std::endl;

	world->root->addChild(player1);
	world->root->addChild(player2);

	std::cout << "BATTLE 13: jugadores añadidos al mundo" << std::endl;

	weapon_spawn_timer = WEAPON_SPAWN_INTERVAL;

	std::cout << "BATTLE 14: modelos de armas precargados" << std::endl;

	stopMusic();

	if (selected_map < 0 || selected_map >= map_music.size())
		return;

	playMusic(map_music[selected_map].c_str(), 0.4f);

	std::cout << "BATTLE 15: initBattle terminado" << std::endl;
}

void Game::initVictoryScreen()
{
	victory_background = Texture::Get("data/textures/title_background4.png");
	replay_button = new Button(window_width / 2.0f - 350.0f, window_height - 100, 300, 60, Texture::Get("data/textures/playagain_button.png"));
	return_title_button = new Button(window_width / 2.0f + 50.0f, window_height - 100, 300, 60, Texture::Get("data/textures/mapselect_button.png"));

	Material material;

	victory_mario->animator = &victory_animator;
	victory_animator.playAnimation("data/mario/dance.skanim", true);

	defeat_mario->animator = &defeat_animator;
	defeat_animator.playAnimation("data/mario/sad.skanim", true);

	victory_mario->model.setTranslation(Vector3(-3, 0, 0));
	victory_mario->model.scale(Vector3(2, 2, 2));
	defeat_mario->model.setTranslation(Vector3(3, 0, 0));
	defeat_mario->model.scale(Vector3(2, 2, 2));

	wins_title = Texture::Get("data/textures/wins_title.png");

	victory_camera = new Camera();
	victory_camera->lookAt(Vector3(0, 4, 12), Vector3(0, 2, 0), Vector3(0, 1, 0));
	victory_camera->setPerspective( 45.f, (float)window_width / window_height, 0.1f, 1000.f);

	stopMusic();
	playMusic("data/music/wario.mp3", 0.2);
}

void Game::updateWeaponSpawning(float delta_time)
{
	weapon_spawn_timer -= delta_time;
	if (weapon_spawn_timer > 0.0f)
		return;
	weapon_spawn_timer = WEAPON_SPAWN_INTERVAL;

	World* world = World::getInstance();
	if (!world->root || available_weapon_types.empty() || weapon_spawn_points.empty())
		return;

	size_t ground_weapon_count = 0;
	std::vector<Weapon*> ground_weapons;
	std::vector<size_t> free_spawn_indices;
	std::vector<bool> occupied_spawns(weapon_spawn_points.size(), false);

	for (Entity* entity : world->root->children) {
		Weapon* weapon = dynamic_cast<Weapon*>(entity);
		if (!weapon || weapon->state != Weapon::ON_GROUND)
			continue;

		++ground_weapon_count;
		ground_weapons.push_back(weapon);
		if (weapon->spawn_point_index >= 0
			&& static_cast<size_t>(weapon->spawn_point_index) < occupied_spawns.size())
			occupied_spawns[weapon->spawn_point_index] = true;
	}

	while (ground_weapon_count >= MAX_GROUND_WEAPONS) {
		auto oldest_weapon = std::min_element(ground_weapons.begin(), ground_weapons.end(),
			[](const Weapon* a, const Weapon* b) {
				return a->ground_spawn_order < b->ground_spawn_order;
			});
		if (oldest_weapon == ground_weapons.end())
			break;

		Weapon* weapon = *oldest_weapon;
		if (weapon->spawn_point_index >= 0
			&& static_cast<size_t>(weapon->spawn_point_index) < occupied_spawns.size())
			occupied_spawns[weapon->spawn_point_index] = false;
		world->root->removeChild(weapon);
		delete weapon;
		ground_weapons.erase(oldest_weapon);
		--ground_weapon_count;
	}

	for (size_t i = 0; i < occupied_spawns.size(); ++i)
		if (!occupied_spawns[i])
			free_spawn_indices.push_back(i);

	if (free_spawn_indices.empty())
		return;

	std::uniform_int_distribution<size_t> spawn_distribution(0, free_spawn_indices.size() - 1);
	std::uniform_int_distribution<size_t> weapon_distribution(0, available_weapon_types.size() - 1);
	const size_t spawn_index = free_spawn_indices[spawn_distribution(weapon_random_engine)];
	Weapon* weapon = new Weapon(available_weapon_types[weapon_distribution(weapon_random_engine)]);

	if (!weapon->visual || !weapon->visual->mesh) {
		std::cerr << "[ERROR] Failed to create a weapon from the discovered catalog" << std::endl;
		delete weapon;
		return;
	}

	weapon->setOnGround(weapon_spawn_points[spawn_index], Vector3(0.0f, 0.0f, 0.0f),
		static_cast<int>(spawn_index));
	world->root->addChild(weapon);
}

bool Game::loadMap(const char* scene_filepath)
{
	//There's only one world instance. We get that instance
	World* world = World::getInstance();
	//If another map was loaded
	if (world->root && !world->root->children.empty()) {
		for (Entity* child : world->root->children) {
			delete child;
		}
		world->root->children.clear();
	}

	//Parse the map with SceneParser
	SceneParser parser;
	if (!parser.parse(scene_filepath, world->root)) {
		std::cerr << "[ERROR] Failed to load the map: " << scene_filepath << std::endl;
		return false;
	}
	player_spawn_points = parser.player_spawn_points;
	weapon_spawn_points = parser.weapon_spawn_points;
	weapon_spawn_timer = WEAPON_SPAWN_INTERVAL;
	available_weapon_types = Weapon::discoverAvailableTypes();
	Weapon::preloadAssets(available_weapon_types);
	std::cout << " + Weapon assets preloaded: "
		<< available_weapon_types.size() << std::endl;

	glDisable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

	if (!skybox_tex) {
		skybox_tex = new Texture();
	}

	const std::filesystem::path map_skybox_directory =
		std::filesystem::path(scene_filepath).parent_path() / "skybox";
	std::vector<std::string> skybox_face_names = {
		"right.png", "left.png", "up.png", "down.png", "front.png", "back.png"
	};
	auto has_skybox_faces = [&map_skybox_directory](const std::vector<std::string>& face_names) {
		for (const std::string& face_name : face_names) {
			if (!std::filesystem::exists(map_skybox_directory / face_name))
				return false;
		}
		return true;
	};
	const bool rotate_map_skybox_faces = has_skybox_faces(skybox_face_names);

	if (!rotate_map_skybox_faces) {
		skybox_face_names = {
			"right.png", "left.png", "top.png", "bottom.png", "front.png", "back.png"
		};
	}

	std::vector<std::string> faces;
	if (has_skybox_faces(skybox_face_names)) {
		skybox_rotate_faces = rotate_map_skybox_faces;
		std::cout << " + Loading map skybox: " << map_skybox_directory.string() << std::endl;
		for (const std::string& face_name : skybox_face_names)
			faces.push_back((map_skybox_directory / face_name).string());
	}
	else {
		skybox_rotate_faces = false;
		std::cout << " + Map skybox not found; loading default skybox" << std::endl;
		faces = {
			"data/skybox/right.png",  // +X
			"data/skybox/left.png",   // -X
			"data/skybox/top.png",    // +Y
			"data/skybox/bottom.png", // -Y
			"data/skybox/front.png",  // +Z
			"data/skybox/back.png"    // -Z
		};
	}

	if (!skybox_tex->loadCubemap("skybox", faces)) {
		std::cerr << "[ERROR] Failed to load skybox for map: " << scene_filepath << std::endl;
		return false;
	}

	glBindTexture(GL_TEXTURE_CUBE_MAP, skybox_tex->texture_id);
	glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

	skybox_mesh = Mesh::Get("data/scene/aabb_Cubo.001/aabb_Cubo.001.obj");
	skybox_shader = Shader::Get("data/shaders/skybox.vs", "data/shaders/skybox.fs");

	std::cout << "[OK] Map successfully loaded: " << scene_filepath << std::endl;
	return true;

}

void Game::renderShadowMap(void)
{
	if (!shadow_fbo || !light_camera) return;

	World* world = World::getInstance();
	Vector3 dir = world->light_dir;
	dir.normalize();

	shadow_box_min = Vector3(FLT_MAX, FLT_MAX, FLT_MAX);
	shadow_box_max = Vector3(-FLT_MAX, -FLT_MAX, -FLT_MAX);
	bool has_casters = false;

	std::vector<Entity*> stack = world->root->children;
	while (!stack.empty()) {
		Entity* curr = stack.back();
		stack.pop_back();
		if (!curr) continue;

		for (Entity* c : curr->children) {
			stack.push_back(c);
		}

		EntityMesh* em = dynamic_cast<EntityMesh*>(curr);
		if (!em || !em->mesh || !em->cast_shadows) continue;

		if (em->isInstanced && !em->models.empty()) {
			Matrix44 parent_mat = em->parent ? em->parent->getGlobalMatrix() : Matrix44();
			for (const Matrix44& m : em->models) {
				Matrix44 global_mat = em->parent ? m * parent_mat : m;
				BoundingBox b = transformBoundingBox(global_mat, em->mesh->box);
				Vector3 b_min = b.center - b.halfsize;
				Vector3 b_max = b.center + b.halfsize;
				shadow_box_min.x = std::min(shadow_box_min.x, b_min.x);
				shadow_box_min.y = std::min(shadow_box_min.y, b_min.y);
				shadow_box_min.z = std::min(shadow_box_min.z, b_min.z);
				shadow_box_max.x = std::max(shadow_box_max.x, b_max.x);
				shadow_box_max.y = std::max(shadow_box_max.y, b_max.y);
				shadow_box_max.z = std::max(shadow_box_max.z, b_max.z);
				has_casters = true;
			}
		}
		else {
			BoundingBox b = transformBoundingBox(em->getGlobalMatrix(), em->mesh->box);
			Vector3 b_min = b.center - b.halfsize;
			Vector3 b_max = b.center + b.halfsize;
			shadow_box_min.x = std::min(shadow_box_min.x, b_min.x);
			shadow_box_min.y = std::min(shadow_box_min.y, b_min.y);
			shadow_box_min.z = std::min(shadow_box_min.z, b_min.z);
			shadow_box_max.x = std::max(shadow_box_max.x, b_max.x);
			shadow_box_max.y = std::max(shadow_box_max.y, b_max.y);
			shadow_box_max.z = std::max(shadow_box_max.z, b_max.z);
			has_casters = true;
		}
	}

	if (!has_casters) {
		shadow_box_min = Vector3(-35.0f, -10.0f, -35.0f);
		shadow_box_max = Vector3(35.0f, 35.0f, 35.0f);
	}

	Vector3 target = (shadow_box_min + shadow_box_max) * 0.5f;
	float radius = (shadow_box_max - shadow_box_min).length() * 0.5f;
	Vector3 eye = target - dir * (radius + 10.0f);
	Vector3 up = (fabsf(dir.y) > 0.99f) ? Vector3(0.0f, 0.0f, 1.0f) : Vector3(0.0f, 1.0f, 0.0f);

	light_camera->lookAt(eye, target, up);

	Vector3 corners[8] = {
		Vector3(shadow_box_min.x, shadow_box_min.y, shadow_box_min.z),
		Vector3(shadow_box_max.x, shadow_box_min.y, shadow_box_min.z),
		Vector3(shadow_box_min.x, shadow_box_max.y, shadow_box_min.z),
		Vector3(shadow_box_max.x, shadow_box_max.y, shadow_box_min.z),
		Vector3(shadow_box_min.x, shadow_box_min.y, shadow_box_max.z),
		Vector3(shadow_box_max.x, shadow_box_min.y, shadow_box_max.z),
		Vector3(shadow_box_min.x, shadow_box_max.y, shadow_box_max.z),
		Vector3(shadow_box_max.x, shadow_box_max.y, shadow_box_max.z)
	};

	float min_x = FLT_MAX, max_x = -FLT_MAX;
	float min_y = FLT_MAX, max_y = -FLT_MAX;
	float min_z = FLT_MAX, max_z = -FLT_MAX;

	for (int i = 0; i < 8; ++i) {
		Vector3 p = light_camera->view_matrix * corners[i];
		min_x = std::min(min_x, p.x);
		max_x = std::max(max_x, p.x);
		min_y = std::min(min_y, p.y);
		max_y = std::max(max_y, p.y);
		min_z = std::min(min_z, p.z);
		max_z = std::max(max_z, p.z);
	}

	float near_plane = std::max(0.1f, -max_z - 5.0f);
	float far_plane = -min_z + 5.0f;

	light_camera->setOrthographic(min_x, max_x, min_y, max_y, near_plane, far_plane);

	world->light_viewprojection = light_camera->viewprojection_matrix;
	world->shadow_map = shadow_fbo->depth_texture;
	world->is_shadow_pass = true;

	shadow_fbo->bind();
	glClear(GL_DEPTH_BUFFER_BIT);
	world->render(light_camera);
	shadow_fbo->unbind();

	if (player1 && player1_shadow_fbo) {
		Vector3 p1 = world->player1_pos;
		light_camera->lookAt(p1 + Vector3(0.0f, 0.25f, 0.0f), p1 + Vector3(0.0f, -1.0f, 0.0f), Vector3(0.0f, 0.0f, -1.0f));
		light_camera->setOrthographic(-1.0f, 1.0f, -1.0f, 1.0f, 0.05f, 15.0f);
		world->player1_vp = light_camera->viewprojection_matrix;
		world->player1_shadow_map = player1_shadow_fbo->depth_texture;

		player1_shadow_fbo->bind();
		glClear(GL_DEPTH_BUFFER_BIT);
		world->render(light_camera);
		player1_shadow_fbo->unbind();
	}

	if (player2 && player2_shadow_fbo) {
		Vector3 p2 = world->player2_pos;
		light_camera->lookAt(p2 + Vector3(0.0f, 0.25f, 0.0f), p2 + Vector3(0.0f, -1.0f, 0.0f), Vector3(0.0f, 0.0f, -1.0f));
		light_camera->setOrthographic(-1.0f, 1.0f, -1.0f, 1.0f, 0.05f, 15.0f);
		world->player2_vp = light_camera->viewprojection_matrix;
		world->player2_shadow_map = player2_shadow_fbo->depth_texture;

		player2_shadow_fbo->bind();
		glClear(GL_DEPTH_BUFFER_BIT);
		world->render(light_camera);
		player2_shadow_fbo->unbind();
	}

	world->is_shadow_pass = false;
}

void Game::renderTexture(Texture* texture, float x, float y, float width, float height)
{
	if (!texture)
		return;

	glEnable(GL_TEXTURE_2D);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	texture->bind();
	glColor4f(1, 1, 1, 1);

	glBegin(GL_QUADS);
	glTexCoord2f(0, 0); glVertex2f(x, y);
	glTexCoord2f(1, 0); glVertex2f(x + width, y);
	glTexCoord2f(1, 1); glVertex2f(x + width, y + height);
	glTexCoord2f(0, 1); glVertex2f(x, y + height);
	glEnd();

	texture->unbind();

	glDisable(GL_TEXTURE_2D);
	glDisable(GL_BLEND);
}

void Game::renderScene(Camera* camera)
{
	camera->enable();
	//This renders all meshes of the world
	if (skybox_tex && skybox_mesh && skybox_shader) {
		glDisable(GL_DEPTH_TEST);
		glDepthMask(GL_FALSE);
		glDisable(GL_CULL_FACE);

		Matrix44 sky_model;
		sky_model.setTranslation(camera->eye.x, camera->eye.y, camera->eye.z);
		sky_model.scale(10.0f, 10.0f, 10.0f);

		skybox_shader->enable();
		skybox_shader->setUniform("u_viewprojection", camera->viewprojection_matrix);
		skybox_shader->setUniform("u_model", sky_model);
		skybox_shader->setUniform("u_rotate_skybox_faces", skybox_rotate_faces);
		skybox_shader->setTexture("u_texture", skybox_tex, 0);

		skybox_mesh->render(GL_TRIANGLES);

		skybox_shader->disable();

		glDepthMask(GL_TRUE);
		glEnable(GL_DEPTH_TEST);
	}
	World::getInstance()->render(camera);
}

void Game::render(void)
{
	glClearColor(0.0, 0.0, 0.0, 1.0);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	if (game_state == TITLE)
	{
		glViewport(0, 0, window_width, window_height);

		glDisable(GL_DEPTH_TEST);
		glDisable(GL_LIGHTING);

		glMatrixMode(GL_PROJECTION);
		glPushMatrix();
		glLoadIdentity();
		glOrtho(0, window_width, window_height, 0, -1, 1);

		glMatrixMode(GL_MODELVIEW);
		glPushMatrix();
		glLoadIdentity();

		glDisable(GL_CULL_FACE);
		glDisable(GL_DEPTH_TEST);
		glUseProgram(0);

		updateTitleLayout();

		renderTexture(title_background, 0, 0, window_width, window_height);
		renderTexture(title, window_width / 2.0f - 300, 70, 600, 150);

		start_button->render();
		tutorial_button->render();

		glEnable(GL_DEPTH_TEST);
		glEnable(GL_CULL_FACE);

		glPopMatrix();

		glMatrixMode(GL_PROJECTION);
		glPopMatrix();

		glMatrixMode(GL_MODELVIEW);

		glEnable(GL_DEPTH_TEST);
	}
	else if (game_state == TUTORIAL)
	{
		glViewport(0, 0, window_width, window_height);

		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glUseProgram(0);

		glMatrixMode(GL_PROJECTION);
		glPushMatrix();
		glLoadIdentity();
		glOrtho(0, window_width, window_height, 0, -1, 1);

		glMatrixMode(GL_MODELVIEW);
		glPushMatrix();
		glLoadIdentity();

		renderTexture(tutorial, 0, 0, window_width, window_height);

		glPopMatrix();

		glMatrixMode(GL_PROJECTION);
		glPopMatrix();

		glMatrixMode(GL_MODELVIEW);

		glEnable(GL_DEPTH_TEST);
		glEnable(GL_CULL_FACE);
	}
	else if (game_state == MAP_SELECT)
	{
		glViewport(0, 0, window_width, window_height);

		glDisable(GL_DEPTH_TEST);

		glMatrixMode(GL_PROJECTION);
		glPushMatrix();
		glLoadIdentity();
		glOrtho(0, window_width, window_height, 0, -1, 1);

		glMatrixMode(GL_MODELVIEW);
		glPushMatrix();
		glLoadIdentity();

		glUseProgram(0);

		updateMapSelectLayout();
		renderTexture(map_select_background, 0, 0, window_width, window_height);

		right_arrow->render();
		left_arrow->render();
		play_map_button->render();

		glPopMatrix();

		glMatrixMode(GL_PROJECTION);
		glPopMatrix();

		glMatrixMode(GL_MODELVIEW);

		renderMapPreview();
	}
	else if (game_state == BATTLE)
	{
		World* world = World::getInstance();
		world->has_player1 = (player1 != nullptr);
		if (player1) world->player1_pos = player1->model.getTranslation();
		world->has_player2 = (player2 != nullptr);
		if (player2) world->player2_pos = player2->model.getTranslation();

		renderShadowMap();

		int viewport_width = (window_width - LINE_WIDTH) / 2;

		glViewport(0, 0, viewport_width, window_height);
		renderScene(camera1);

		glViewport(viewport_width + LINE_WIDTH, 0, viewport_width, window_height);
		renderScene(camera2);

		glViewport(0, 0, window_width, window_height);
		renderHUD();
	}
	else if (game_state == VICTORY_SCREEN)
	{
		glViewport(0, 0, window_width, window_height);

		glDisable(GL_DEPTH_TEST);
		glDisable(GL_LIGHTING);
		glDisable(GL_CULL_FACE);

		glMatrixMode(GL_PROJECTION);
		glPushMatrix();
		glLoadIdentity();
		glOrtho(0, window_width, window_height, 0, -1, 1);

		glMatrixMode(GL_MODELVIEW);
		glPushMatrix();
		glLoadIdentity();

		glUseProgram(0);

		renderTexture(victory_background, 0, 0, window_width, window_height);
		renderTexture(winner_title, window_width / 2.0f - 350, 50, 400, 100);
		renderTexture(wins_title, window_width / 2.0f + 80, 50, 250, 100);

		replay_button->render();
		return_title_button->render();

		glPopMatrix();

		glMatrixMode(GL_PROJECTION);
		glPopMatrix();

		glMatrixMode(GL_MODELVIEW);

		glEnable(GL_DEPTH_TEST);
		glEnable(GL_CULL_FACE);

		victory_camera->enable();

		if (victory_mario)
			victory_mario->render(victory_camera);

		if (defeat_mario)
			defeat_mario->render(victory_camera);
	}

	SDL_GL_SwapWindow(this->window);
}

void Game::update(double seconds_elapsed)
{
	if (game_state == VICTORY_SCREEN)
	{
		float dt = std::min((float)seconds_elapsed, 0.05f);

		victory_animator.update(dt);
		defeat_animator.update(dt);

		return;
	}

	if (game_state == MAP_SELECT)
	{
		updateMapPreview(seconds_elapsed);
		return;
	}

	if (game_state != BATTLE)
		return;

	seconds_elapsed = std::min(seconds_elapsed, 0.05);

	float speed = (float)seconds_elapsed * mouse_speed;
	
	World::getInstance()->update((float)seconds_elapsed);

	checkVictory();
	if (game_state == BATTLE)
		updateWeaponSpawning(static_cast<float>(seconds_elapsed));

	angle += (float)seconds_elapsed * 10.0f;

	if (camera_mode == FREE_CAMERA) {
		player2_dash_trigger_held = Input::gamepads[0].connected
			&& Input::gamepads[0].axis[TRIGGER_RIGHT] > 0.5f;

		if (Input::isMousePressed(SDL_BUTTON_LEFT) || mouse_locked)
		{
			camera1->rotate(Input::mouse_delta.x * 0.005f, Vector3(0.0f, -1.0f, 0.0f));
			camera1->rotate(Input::mouse_delta.y * 0.005f, camera1->getLocalVector(Vector3(-1.0f, 0.0f, 0.0f)));
		}

		if (Input::isKeyPressed(SDL_SCANCODE_LSHIFT)) speed *= 5;
		if (Input::isKeyPressed(SDL_SCANCODE_W)) camera1->move(Vector3(0.0f, 0.0f, 1.0f) * speed);
		if (Input::isKeyPressed(SDL_SCANCODE_S)) camera1->move(Vector3(0.0f, 0.0f, -1.0f) * speed);
		if (Input::isKeyPressed(SDL_SCANCODE_A)) camera1->move(Vector3(1.0f, 0.0f, 0.0f) * speed);
		if (Input::isKeyPressed(SDL_SCANCODE_D)) camera1->move(Vector3(-1.0f, 0.0f, 0.0f) * speed);

		if (Input::isMousePressed(SDL_BUTTON_RIGHT))
		{
			camera2->rotate(Input::mouse_delta.x * 0.005f, Vector3(0.0f, -1.0f, 0.0f));
			camera2->rotate(Input::mouse_delta.y * 0.005f, camera2->getLocalVector(Vector3(-1.0f, 0.0f, 0.0f)));
		}

		if (Input::isKeyPressed(SDL_SCANCODE_UP))    camera2->move(Vector3(0.0f, 0.0f, 1.0f) * speed);
		if (Input::isKeyPressed(SDL_SCANCODE_DOWN))  camera2->move(Vector3(0.0f, 0.0f, -1.0f) * speed);
		if (Input::isKeyPressed(SDL_SCANCODE_LEFT))  camera2->move(Vector3(1.0f, 0.0f, 0.0f) * speed);
		if (Input::isKeyPressed(SDL_SCANCODE_RIGHT)) camera2->move(Vector3(-1.0f, 0.0f, 0.0f) * speed);
	}

	else if (camera_mode == THIRD_PERSON) {
		if (Input::isMousePressed(SDL_BUTTON_LEFT) || mouse_locked)
		{
			float sensitivity = 0.1f;
			cam1_yaw -= Input::mouse_delta.x * 0.01f * sensitivity;
			cam1_pitch -= Input::mouse_delta.y * 0.01f * sensitivity;

			if (cam1_pitch < 0.05f) cam1_pitch = 0.05f;
			if (cam1_pitch > 1.4f)  cam1_pitch = 1.4f;
		}
		float input_z = 0.0f;
		float input_x = 0.0f;

		if (Input::isKeyPressed(SDL_SCANCODE_W)) input_z += 1.0f;
		if (Input::isKeyPressed(SDL_SCANCODE_S)) input_z -= 1.0f;
		if (Input::isKeyPressed(SDL_SCANCODE_A)) input_x += 1.0f;
		if (Input::isKeyPressed(SDL_SCANCODE_D)) input_x -= 1.0f;

		Vector3 forward(-sinf(cam1_yaw), 0.0f, cosf(cam1_yaw));
		Vector3 left(cosf(cam1_yaw), 0.0f, sinf(cam1_yaw));

		Vector3 direction1 = (forward * input_z) + (left * input_x);

		player1->move(direction1, seconds_elapsed);

		if (Input::isKeyPressed(SDL_SCANCODE_SPACE)) {
			player1->jump(seconds_elapsed);
			player1->jump_pressed = true;
		}
		else {
			player1->stopJump();
			player1->jump_pressed = false;
		}

		float input2_z = 0.0f;
		float input2_x = 0.0f;

		if (Input::gamepads[0].connected)
		{
			float deadzone = 0.2f;
			float sensitivity = 2.5f;

			float rx = Input::gamepads[0].axis[RIGHT_ANALOG_X];
			float ry = Input::gamepads[0].axis[RIGHT_ANALOG_Y];

			if (fabs(rx) > deadzone) cam2_yaw += rx * sensitivity * (float)seconds_elapsed;
			if (fabs(ry) > deadzone) cam2_pitch += ry * sensitivity * (float)seconds_elapsed;

			if (cam2_pitch < 0.05f) cam2_pitch = 0.05f;
			if (cam2_pitch > 1.4f)  cam2_pitch = 1.4f;

			float axis_x = Input::gamepads[0].axis[LEFT_ANALOG_X];
			float axis_y = Input::gamepads[0].axis[LEFT_ANALOG_Y];

			if (fabs(axis_y) > deadzone) input2_z = -axis_y;
			if (fabs(axis_x) > deadzone) input2_x = -axis_x;


			const bool left_trigger_pressed = Input::gamepads[0].axis[TRIGGER_LEFT] > 0.5f;
			if (Input::gamepads[0].button[A_BUTTON] || left_trigger_pressed) {
				player2->jump(seconds_elapsed);
				player2->jump_pressed = true;
			}
			else {
				player2->stopJump();
				player2->jump_pressed = false;
			}

			const bool right_trigger_pressed = Input::gamepads[0].axis[TRIGGER_RIGHT] > 0.5f;
			if (right_trigger_pressed && !player2_dash_trigger_held)
				player2->dash();
			player2_dash_trigger_held = right_trigger_pressed;
		}
		else {
			player2_dash_trigger_held = false;
		}

		Vector3 forward2(-sinf(cam2_yaw), 0.0f, cosf(cam2_yaw));
		Vector3 left2(cosf(cam2_yaw), 0.0f, sinf(cam2_yaw));

		Vector3 direction2 = (forward2 * input2_z) + (left2 * input2_x);
		player2->move(direction2, seconds_elapsed);

		updateOrbitCamera();
	}
}

void Game::onKeyDown(SDL_KeyboardEvent event)
{
	switch (event.keysym.sym)
	{
	case SDLK_ESCAPE: must_exit = true; break;
	case SDLK_F1: Shader::ReloadAll(); break;
	case SDLK_F4:
		if (!event.repeat) {
			Entity::show_collision_debug = !Entity::show_collision_debug;
			std::cout << "Colisiones "
				<< (Entity::show_collision_debug ? "visibles" : "ocultas") << std::endl;
		}
		break;
	case SDLK_F2:
		if (camera_mode == FREE_CAMERA) {
			camera_mode = THIRD_PERSON;
			updateThirdPersonCamera(camera1, player1);
			updateThirdPersonCamera(camera2, player2);
		}
		else { camera_mode = FREE_CAMERA; }
		break;
	case SDLK_LSHIFT:
		if (camera_mode == THIRD_PERSON) {
			player1->dash();
			break;
		}
	}
}

void Game::onKeyUp(SDL_KeyboardEvent event) {}

void Game::onMouseButtonDown(SDL_MouseButtonEvent event)
{
	if (game_state == TITLE) {
		if (event.button == SDL_BUTTON_LEFT) {
			if (start_button->is_clicked(event)){
				game_state = MAP_SELECT;
				initMapSelect();
				setMouseLocked(false);
			}

			if (tutorial_button->is_clicked(event)) {
				game_state = TUTORIAL;
			}
		}

		return;
	}
	else if (game_state == TUTORIAL)
	{
		game_state = TITLE;
		return;
	}
	else if (game_state == MAP_SELECT) {
		if (event.button == SDL_BUTTON_LEFT)
		{
			if (left_arrow->is_clicked(event))
			{
				selected_map--;

				if (selected_map < 0)
					selected_map = (int)map_files.size() - 1;

				loadMapPreview(map_files[selected_map].c_str());
			}
			else if (right_arrow->is_clicked(event))
			{
				selected_map++;

				if (selected_map >= map_files.size())
					selected_map = 0;

				loadMapPreview(map_files[selected_map].c_str());
			}
			else if (play_map_button->is_clicked(event))
			{
				winner = NO_WINNER;
				game_state = BATTLE;

				initBattle();
				setMouseLocked(true);
			}
		}

		return;
	}
	else if (game_state == VICTORY_SCREEN) {
		if (event.button == SDL_BUTTON_LEFT) {
			if (replay_button->is_clicked(event)) {
				winner = NO_WINNER;
				game_state = BATTLE;
				initBattle();
				setMouseLocked(true);
			}

			if (return_title_button->is_clicked(event)) {
				winner = NO_WINNER;
				game_state = MAP_SELECT;
				stopMusic();
				initMapSelect();
				setMouseLocked(false);
			}
		}
	}

	switch (event.button) {
	case SDL_BUTTON_MIDDLE:
		mouse_locked = !mouse_locked;
		SDL_ShowCursor(!mouse_locked);
		SDL_SetRelativeMouseMode((SDL_bool)(mouse_locked));
		break;
	case SDL_BUTTON_LEFT:
		if (Input::isKeyPressed(SDL_SCANCODE_Q)) {
			player1->dropWeapon(0);
		}
		else {
			player1->punch(0);
		}
		break;
	case SDL_BUTTON_RIGHT:
		if (Input::isKeyPressed(SDL_SCANCODE_Q)) {
			player1->dropWeapon(1);
		}
		else {
			player1->punch(1);
		}
		break;
	}
	
}

void Game::onMouseButtonUp(SDL_MouseButtonEvent event) {}

void Game::onMouseWheel(SDL_MouseWheelEvent event)
{
	mouse_speed *= event.y > 0 ? 1.1f : 0.9f;
}

void Game::onGamepadButtonDown(SDL_JoyButtonEvent event) {
	if (camera_mode != THIRD_PERSON || !player2)
		return;

	const bool drop_modifier_pressed = Input::isButtonPressed(BACK_BUTTON);
	switch (event.button)
	{
	case B_BUTTON:
		player2->dash();
		break;
	case X_BUTTON:
	case LB_BUTTON:
		if (drop_modifier_pressed)
			player2->dropWeapon(0);
		else
			player2->punch(0);
		break;
	case Y_BUTTON:
	case RB_BUTTON:
		if (drop_modifier_pressed)
			player2->dropWeapon(1);
		else
			player2->punch(1);
		break;
	}
}
void Game::onGamepadButtonUp(SDL_JoyButtonEvent event) {}

void Game::onResize(int width, int height)
{
	std::cout << "window resized: " << width << "," << height << std::endl;
	window_width = width;
	window_height = height;
	float half_aspect = ((window_width - LINE_WIDTH) * 0.5f) / (float)window_height;
	if (camera1) camera1->aspect = half_aspect;
	if (camera2) camera2->aspect = half_aspect;
}

void Game::setMouseLocked(bool must_lock)
{
	SDL_ShowCursor(!must_lock);
	SDL_SetRelativeMouseMode((SDL_bool)must_lock);
	mouse_locked = must_lock;
}

void Game::checkVictory() {
	if (player1->model.getTranslation().y <= Player::DEADZONE_Y) {
		winner = PLAYER_2;
		Material material;
		victory_mario = new EntityMesh(player2_mesh, material);
		defeat_mario = new EntityMesh(player1_mesh, material);
		winner_title = Texture::Get("data/textures/kevin_title.png");
	}
	else if (player2->model.getTranslation().y <= Player::DEADZONE_Y) {
		winner = PLAYER_1;
		Material material;
		victory_mario = new EntityMesh(player1_mesh, material);
		defeat_mario = new EntityMesh(player2_mesh, material);
		winner_title = Texture::Get("data/textures/mario_title.png");
	}
	else {
		return;
	}

	game_state = VICTORY_SCREEN;

	setMouseLocked(false);
	initVictoryScreen();
}

void Game::updateThirdPersonCamera(Camera* camera, Player* player) {
	Vector3 target = player->model.getTranslation() + Vector3(0.0f,2.0f,0.0f);
	Vector3 offset(0.0f, 6.0f, -10.0f);
	Vector3 camera_position = target + offset;
	
	camera->lookAt(camera_position, target, Vector3(0.0f, 1.0f, 0.0f));
}

void Game::updateOrbitCamera() {
	Vector3 target1 = player1->model.getTranslation() + Vector3(0.0f, 2.0f, 0.0f);
	Vector3 target2 = player2->model.getTranslation() + Vector3(0.0f, 2.0f, 0.0f);

	float distance = 11.0f;
	Vector3 offset1;
	offset1.x = distance * cosf(cam1_pitch) * sinf(cam1_yaw);
	offset1.y = distance * sinf(cam1_pitch);
	offset1.z = -distance * cosf(cam1_pitch) * cosf(cam1_yaw);
	Vector3 offset2;
	offset2.x = distance * cosf(cam2_pitch) * sinf(cam2_yaw);
	offset2.y = distance * sinf(cam2_pitch);
	offset2.z = -distance * cosf(cam2_pitch) * cosf(cam2_yaw);

	Vector3 camera_position = target1 + offset1;
	camera1->lookAt(camera_position, target1, Vector3(0.0f, 1.0f, 0.0f));
	camera_position = target2 + offset2;
	camera2->lookAt(camera_position, target2, Vector3(0.0f, 1.0f, 0.0f));
}

void Game::drawClippedBar(float x, float y, float full_w, float h, float clip_w,
	float r_left, float g_left, float b_left,
	float r_right, float g_right, float b_right,
	float alpha, bool align_right)
{
	if (clip_w <= 0.0f || full_w <= 0.0f || h <= 0.0f) return;
	if (clip_w > full_w) clip_w = full_w;

	float x_start, x_end;
	float r_start, g_start, b_start;
	float r_end, g_end, b_end;

	if (!align_right) {
		float t = clip_w / full_w;
		x_start = x;
		x_end = x + clip_w;

		r_start = r_left;
		g_start = g_left;
		b_start = b_left;

		r_end = r_left + (r_right - r_left) * t;
		g_end = g_left + (g_right - g_left) * t;
		b_end = b_left + (b_right - b_left) * t;
	}
	else {
		float t = (full_w - clip_w) / full_w;
		x_start = x + (full_w - clip_w);
		x_end = x + full_w;

		r_start = r_left + (r_right - r_left) * t;
		g_start = g_left + (g_right - g_left) * t;
		b_start = b_left + (b_right - b_left) * t;

		r_end = r_right;
		g_end = g_right;
		b_end = b_right;
	}

	glBegin(GL_QUADS);
	glColor4f(r_start, g_start, b_start, alpha);
	glVertex2f(x_start, y);
	glVertex2f(x_start, y + h);

	glColor4f(r_end, g_end, b_end, alpha);
	glVertex2f(x_end, y + h);
	glVertex2f(x_end, y);
	glEnd();
}

void Game::renderWeaponSlot(float x, float y, float size, Weapon* weapon)
{
	if (weapon)
		glColor4f(0.12f, 0.34f, 0.46f, 0.95f);
	else
		glColor4f(0.04f, 0.06f, 0.09f, 0.78f);

	glBegin(GL_QUADS);
	glVertex2f(x, y);
	glVertex2f(x + size, y);
	glVertex2f(x + size, y + size);
	glVertex2f(x, y + size);
	glEnd();

	const float border = std::max(2.0f, size * 0.055f);

	if (weapon && weapon->hud_icon)
	{
		float pad = border + 2.0f;
		glEnable(GL_TEXTURE_2D);
		glBindTexture(GL_TEXTURE_2D, weapon->hud_icon->texture_id);
		glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

		glBegin(GL_QUADS);
		glTexCoord2f(0.0f, 0.0f); glVertex2f(x + pad, y + pad);
		glTexCoord2f(1.0f, 0.0f); glVertex2f(x + size - pad, y + pad);
		glTexCoord2f(1.0f, 1.0f); glVertex2f(x + size - pad, y + size - pad);
		glTexCoord2f(0.0f, 1.0f); glVertex2f(x + pad, y + size - pad);
		glEnd();

		glDisable(GL_TEXTURE_2D);
	}

	glColor4f(0.82f, 0.88f, 0.96f, 0.92f);

	glBegin(GL_QUADS);
	glVertex2f(x, y);
	glVertex2f(x + size, y);
	glVertex2f(x + size, y + border);
	glVertex2f(x, y + border);

	glVertex2f(x, y + size - border);
	glVertex2f(x + size, y + size - border);
	glVertex2f(x + size, y + size);
	glVertex2f(x, y + size);

	glVertex2f(x, y + border);
	glVertex2f(x + border, y + border);
	glVertex2f(x + border, y + size - border);
	glVertex2f(x, y + size - border);

	glVertex2f(x + size - border, y + border);
	glVertex2f(x + size, y + border);
	glVertex2f(x + size, y + size - border);
	glVertex2f(x + size - border, y + size - border);
	glEnd();
}

void Game::renderHUD()
{
	glViewport(0, 0, window_width, window_height);

	glUseProgram(0);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_LIGHTING);
	glDisable(GL_TEXTURE_2D);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	glMatrixMode(GL_PROJECTION);
	glPushMatrix();
	glLoadIdentity();
	glOrtho(0, window_width, window_height, 0, -1, 1);

	glMatrixMode(GL_MODELVIEW);
	glPushMatrix();
	glLoadIdentity();

	float margin = 8.0f;
	float bar_h = window_height * health_bar_height_ratio;

	float viewport_w = window_width * 0.5f;

	float slot_size = std::min(bar_h * 1.4f, viewport_w * 0.16f) * 2.0f;
	float slot_gap = std::max(6.0f, margin * 1.5f);
	float slot_y = margin;
	float player1_slot1_x = margin;
	float player1_slot2_x = viewport_w - slot_size - slot_gap * 0.5f;
	float player2_slot1_x = viewport_w + slot_gap * 0.5f;
	float player2_slot2_x = window_width - margin - slot_size;

	renderWeaponSlot(player1_slot1_x, slot_y, slot_size,
		player1 ? player1->weapon_slots[0] : nullptr);
	renderWeaponSlot(player1_slot2_x, slot_y, slot_size,
		player1 ? player1->weapon_slots[1] : nullptr);
	renderWeaponSlot(player2_slot1_x, slot_y, slot_size,
		player2 ? player2->weapon_slots[0] : nullptr);
	renderWeaponSlot(player2_slot2_x, slot_y, slot_size,
		player2 ? player2->weapon_slots[1] : nullptr);

	const float split_width = (window_width - LINE_WIDTH) * 0.5f;
	const float player1_center_x = split_width * 0.5f;
	const float player2_center_x = split_width + LINE_WIDTH + split_width * 0.5f;
	auto renderImpulseValue = [slot_y, slot_size](Player* player, float center_x) {
		if (!player)
			return;

		const float text_scale = slot_size / 16.0f;
		const std::string text = std::to_string(static_cast<int>(std::lround(player->impulse_factor)));
		const float text_width = static_cast<float>(text.length()) * 6.0f * text_scale;
		const float text_x = center_x - text_width * 0.5f;
		drawText(text_x + 1.0f, slot_y + 1.0f, text, Vector3(0.0f, 0.0f, 0.0f), text_scale);
		drawText(text_x, slot_y, text, Vector3(1.0f, 0.85f, 0.25f), text_scale);
	};
	renderImpulseValue(player1, player1_center_x);
	renderImpulseValue(player2, player2_center_x);

	glPopMatrix();
	glMatrixMode(GL_PROJECTION);
	glPopMatrix();
	glMatrixMode(GL_MODELVIEW);

	glDisable(GL_BLEND);
	glEnable(GL_DEPTH_TEST);
}

void Game::updateTitleLayout()
{
	float button_width = 400.0f;
	float button_height = 60.0f;

	float x = (window_width - button_width) / 2.0f;

	start_button->button_x = x;
	start_button->button_y = 300;

	tutorial_button->button_x = x;
	tutorial_button->button_y = 400;
}


void Game::updateMapSelectLayout()
{
	if (!left_arrow || !right_arrow || !play_map_button)
		return;

	left_arrow->button_x = 20.0f;
	left_arrow->button_y = window_height / 2;

	right_arrow->button_x = window_width - 50.0f;
	right_arrow->button_y = window_height / 2;

	play_map_button->button_x = window_width / 8;
	play_map_button->button_y = window_height / 2.0f;
}

void Player::updateAnimation(AnimationState new_state)
{
	if (current_animation == new_state)
		return;

	current_animation = new_state;

	switch (new_state)
	{
	case IDLE:
		animator.playAnimation("data/mario/idle.skanim", true);
		break;

	case RUNNING:
		animator.playAnimation("data/mario/running.skanim", true);
		break;

	case JUMPING:
		animator.playAnimation("data/mario/jump.skanim", false, 0.15f);
		break;

	case PUNCHING:
		animator.playAnimation("data/mario/punch.skanim", false, 0.30f, UPPER_BODY);
		break;

	case SWORD:
		animator.playAnimation("data/mario/sword.skanim", false, 0.15f, UPPER_BODY);
		break;

	case DANCE:
		animator.playAnimation("data/mario/dance.skanim", true);
		break;

	case SAD:
		animator.playAnimation("data/mario/sad.skanim", true);
		break;
	}
}

void Game::playMusic(const char* filename, float volume = 0.4f){
	stopMusic();

	music_channel = Audio::Play(filename, volume, BASS_SAMPLE_LOOP);
	std::cout << "[MUSIC] Playing " << filename << std::endl;
}

void Game::playMenuMusic() {
	if (music_channel != 0 && BASS_ChannelIsActive(music_channel) == BASS_ACTIVE_PLAYING)
		return;

	music_channel = Audio::Play("data/music/gathersundernight.mp3", 0.4f, BASS_SAMPLE_LOOP);
	std::cout << "[MUSIC] Playing menu music" << std::endl;
	
}

void Game::stopMusic() {
	if (music_channel != 0) {
		Audio::Stop(music_channel);
		music_channel = 0;
	}
}