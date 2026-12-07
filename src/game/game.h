/*  by Javi Agenjo 2013 UPF  javi.agenjo@gmail.com
	This class encapsulates the game, is in charge of creating the game, getting the user input, process the update and render.
*/

#pragma once

#include "framework/includes.h"
#include "framework/camera.h"
#include "framework/utils.h"
#include "graphics/mesh.h"
#include "graphics/texture.h"
#include "graphics/fbo.h"
#include "graphics/shader.h"
#include "framework/input.h"
#include "world.h"
#include "entityMesh.h"
#include "player.h"
#include "button.h"
#include "framework/entities/entity.h"
#include "weapon.h"
#include "framework/audio.h"
#include <random>

enum CameraMode {
	FREE_CAMERA,
	THIRD_PERSON
};

enum GameState {
	TITLE,
	MAP_SELECT,
	TUTORIAL,
	BATTLE,
	VICTORY_SCREEN
};

enum Winner {
	NO_WINNER,
	PLAYER_1,
	PLAYER_2
};

class Game
{
public:
	static Game* instance;

	Texture* skybox_tex = nullptr;
	Mesh* skybox_mesh = nullptr;
	Shader* skybox_shader = nullptr;
	bool skybox_rotate_faces = false;

	//window
	SDL_Window* window;
	int window_width;
	int window_height;

	//some globals
	long frame;
    float time;
	float elapsed_time;
	int fps;
	bool must_exit;

	//n
	Player* player1 = nullptr;
	float cam1_yaw = 0.0f;
	float cam1_pitch = 0.5f;
	Player* player2 = nullptr;
	float cam2_yaw = 0.0f;
	float cam2_pitch = 0.5f;
	bool player2_dash_trigger_held = false;
	std::vector<Vector3> player_spawn_points;
	std::vector<Vector3> weapon_spawn_points;
	std::vector<Weapon::WeaponType> available_weapon_types;
	float weapon_spawn_timer = 1.0f;
	std::mt19937 weapon_random_engine{ std::random_device{}() };
	CameraMode camera_mode;

	Mesh* player1_mesh = nullptr;
	Mesh* player2_mesh = nullptr;

	//some vars
	GameState game_state = TITLE;

	Camera* camera1 = nullptr;
	Camera* camera2 = nullptr;
	FBO* shadow_fbo = nullptr;
	FBO* player1_shadow_fbo = nullptr;
	FBO* player2_shadow_fbo = nullptr;
	Camera* light_camera = nullptr;
	Vector3 shadow_box_min = Vector3(-35.0f, -10.0f, -35.0f);
	Vector3 shadow_box_max = Vector3(35.0f, 35.0f, 35.0f);
	bool mouse_locked; //tells if the mouse is locked (not seen)

	// title screen
	Texture* title;
	Texture* title_background;
	Button* start_button;
	Button* tutorial_button;
	Texture* tutorial;

	//map selector
	Entity* preview_root = nullptr;
	Camera* preview_camera = nullptr;
	float preview_angle = 10.0f;
	float preview_distance = 100.0f;
	float preview_height = 20.0f;
	Button* left_arrow;
	Button* right_arrow;
	Button* play_map_button;
	Texture* map_select_background;

	//victory screen
	Animator victory_animator;
	Animator defeat_animator;
	Texture* victory_background = nullptr;
	EntityMesh* victory_mario = nullptr;
	EntityMesh* defeat_mario = nullptr;
	Camera* victory_camera = nullptr;
	Button* replay_button;
	Button* return_title_button;
	Texture* winner_title;
	Texture* wins_title;

	Vector3 preview_center = Vector3(0, 0, 0);

	int selected_map = 0;
	std::vector<std::string> map_files;

	//music
	std::vector<std::string> map_music = {
		"data/music/eltnum.mp3",
		"data/music/dedede.mp3",
		"data/music/finaldestination.mp3"
	};
	HCHANNEL music_channel = 0;
	void playMusic(const char* filename, float volume);
	void playMenuMusic();
	void playMapMusic();
	void stopMusic();

	Game( int window_width, int window_height, SDL_Window* window );

	//main functions
	void render( void );
	void renderShadowMap(void);
	void renderScene(Camera* camera);
	void renderHUD();
	void renderTexture(Texture* texture, float x, float y, float width, float height);
	void update( double dt );
	void updateTitleLayout();

	void preloadGameAssets();
	void preloadMaps();

	//game_state flow
	void initTitle();
	void initBattle();
	void initVictoryScreen();
	void checkVictory();
	Winner winner = NO_WINNER;

	//map select
	void initMapSelect();
	void loadMapPreview(const char* filename);
	void updateMapPreview(float delta_time);
	void renderMapPreview();
	void updateMapSelectLayout();

	//victory screen


	bool loadMap(const char* scene_filepath);
	void updateWeaponSpawning(float delta_time);

	void setMouseLocked(bool must_lock);

	float health_bar_height_ratio = 0.05f;
	void renderHealthBar(Player* player, float x, float y, float width, float height, bool mirror = false);
	void drawClippedBar(float x, float y, float full_w, float h, float clip_w,
		float r_left, float g_left, float b_left,
		float r_right, float g_right, float b_right,
		float alpha, bool align_right = false);

	//events
	void onKeyDown( SDL_KeyboardEvent event );
	void onKeyUp(SDL_KeyboardEvent event);
	void onMouseButtonDown( SDL_MouseButtonEvent event );
	void onMouseButtonUp(SDL_MouseButtonEvent event);
	void onMouseWheel(SDL_MouseWheelEvent event);
	void onGamepadButtonDown(SDL_JoyButtonEvent event);
	void onGamepadButtonUp(SDL_JoyButtonEvent event);
	void onResize(int width, int height);

	void updateOrbitCamera();

	void updateThirdPersonCamera(Camera* camera, Player* player);


private:
	static bool transferSkinningDataByPosition(Mesh* target, const Mesh* source);
	void renderWeaponSlot(float x, float y, float size, Weapon* weapon);

};
