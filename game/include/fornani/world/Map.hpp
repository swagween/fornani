
#pragma once

#include <fornani/audio/Ambience.hpp>
#include <fornani/core/Fwd.hpp>
#include <fornani/entities/atmosphere/Atmosphere.hpp>
#include <fornani/entities/enemy/EnemyCatalog.hpp>
#include <fornani/entities/item/Loot.hpp>
#include <fornani/entities/world/Bed.hpp>
#include <fornani/entities/world/Chest.hpp>
#include <fornani/entities/world/Explosion.hpp>
#include <fornani/entities/world/Fire.hpp>
#include <fornani/entities/world/Laser.hpp>
#include <fornani/entities/world/Mine.hpp>
#include <fornani/entities/world/TestMobile.hpp>
#include <fornani/entities/world/Waterfall.hpp>
#include <fornani/entity/EntitySet.hpp>
#include <fornani/entity/NPC.hpp>
#include <fornani/graphics/Background.hpp>
#include <fornani/graphics/Biome.hpp>
#include <fornani/graphics/CameraController.hpp>
#include <fornani/graphics/DayNightShifter.hpp>
#include <fornani/graphics/Scenery.hpp>
#include <fornani/graphics/WeatherSpecifications.hpp>
#include <fornani/io/Logger.hpp>
#include <fornani/particle/Effect.hpp>
#include <fornani/particle/Emitter.hpp>
#include <fornani/physics/CircleCollider.hpp>
#include <fornani/physics/Shape.hpp>
#include <fornani/shader/FlatShader.hpp>
#include <fornani/shader/Palette.hpp>
#include <fornani/systems/Register.hpp>
#include <fornani/utils/Constants.hpp>
#include <fornani/utils/Stopwatch.hpp>
#include <fornani/weapon/Projectile.hpp>
#include <fornani/world/Breakable.hpp>
#include <fornani/world/BrittleBlock.hpp>
#include <fornani/world/CameraAnchor.hpp>
#include <fornani/world/Checkpoint.hpp>
#include <fornani/world/CompositeLayer.hpp>
#include <fornani/world/HazardMap.hpp>
#include <fornani/world/Incinerite.hpp>
#include <fornani/world/Layer.hpp>
#include <fornani/world/Platform.hpp>
#include <fornani/world/Pushable.hpp>
#include <fornani/world/Spawner.hpp>
#include <fornani/world/Spike.hpp>
#include <fornani/world/SwitchBlock.hpp>
#include <fornani/world/TimerBlock.hpp>
#include <optional>
#include <unordered_set>
#include <vector>

namespace fornani {
class LightShader;
} // namespace fornani

namespace fornani::gui {
class Portrait;
class InventoryWindow;
} // namespace fornani::gui

namespace fornani::vfx {
class Weather;
struct WeatherSpecifications;
} // namespace fornani::vfx

namespace fornani::world {

class FallingBlock;

enum class LevelState : std::uint8_t { camera_shake, spawn_enemy };
enum class MapState : std::uint8_t { unobscure, has_middleground, no_collision, warmed_up };
enum class LayerProperties : std::uint8_t { has_obscuring_layer, has_reverse_obscuring_layer };
enum class MapProperties : std::uint8_t { minimap, environmental_randomness, day_night_shift, timer, lighting, interior, toxic, cold, temperature_shift };

struct EnemySpawn {
	sf::Vector2f pos{};
	int id{};
	int variant{};
	bool effect{};
};

struct SurfacePoint {
	sf::Vector2f position{};
	bool exposed{};
};

struct MapAttributes {
	MapAttributes() = default;
	MapAttributes(dj::Json const& in);
	util::BitFlags<MapProperties> properties{};
	graphics::ShakeProperties shake_properties{};
	util::Cooldown shake_cooldown{};
	std::string ambience{};
	std::string music{};
	Register<std::string> atmosphere{};
	int special_drop_id{};
	sf::Color border_color{};
	int sky_limit{};

	void serialize(dj::Json& out);

  private:
	io::Logger m_logger{"Map"};
};

class Map {

  public:
	// debug
	std::optional<TestMobile> test_mobile{};

  private:
	std::vector<std::unique_ptr<shape::ICollider>> m_colliders{};
	std::vector<std::vector<shape::ICollider*>> m_chunks;

  public:
	Map(automa::ServiceProvider& svc, player::Player& player);
	~Map();

	// methods
	void load(automa::ServiceProvider& svc, [[maybe_unused]] SceneContext& context, int room_number);
	void unserialize(automa::ServiceProvider& svc, int room_number, bool live = false);
	void update(automa::ServiceProvider& svc, SceneContext& context);
	void render(Renderer& renderer, automa::ServiceProvider& svc, sf::RenderWindow& win, std::optional<LightShader>& shader, sf::Vector2f cam);
	void render_background(Renderer& renderer, automa::ServiceProvider& svc, sf::RenderWindow& win, std::optional<LightShader>& shader, sf::Vector2f cam);
	bool handle_entry(player::Player& player, util::Cooldown& enter_room);
	void clear_weather();
	void determine_weather();

	// spawns
	void spawn_projectile_at(automa::ServiceProvider& svc, arms::Weapon& weapon, sf::Vector2f pos, sf::Vector2f target = {}, float speed_multiplier = 1.f, float damage_multiplier = 1.f);
	void spawn_laser(automa::ServiceProvider& svc, Turret& parent, sf::Vector2f position, LaserType type, util::BitFlags<LaserAttributes> attributes, CardinalDirection direction, int active = 128, int cooldown = 128, float size = 1.f);
	void spawn_laser(automa::ServiceProvider& svc, sf::Vector2f position, CardinalDirection direction, arms::LaserSpecifications specs);
	void spawn_effect(automa::ServiceProvider& svc, std::string_view tag, sf::Vector2f pos, sf::Vector2f vel = {}, int channel = 0, float scale = 1.f);
	void spawn_frame_effect(automa::ServiceProvider& svc, std::string_view tag, sf::Vector2f pos, sf::Vector2f vel = {}, int channel = 0, float scale = 1.f);
	void spawn_emitter(automa::ServiceProvider& svc, std::string_view tag, sf::Vector2f pos, Direction dir, sf::Vector2f dim = {16.f, 16.f}, sf::Color color = colors::nani_white, int channel = 0);
	void spawn_explosion(automa::ServiceProvider& svc, std::string_view tag, std::string_view emitter, arms::Team team, sf::Vector2f pos, float radius, int channel, int volatility = 0, bool stun = false);
	void spawn_enemy(int id, sf::Vector2f pos, int variant = 0, bool allow_proximity_to_player = false, bool effect = true, bool anywhere = false);
	void spawn_chest(automa::ServiceProvider& svc, enemy::Treasure const& treasure, sf::Vector2f pos, sf::Vector2f vel = {});
	void spawn_falling_block(automa::ServiceProvider& svc, sf::Vector2f position);

	void reveal_npc(std::string_view label);
	void manage_projectiles(automa::ServiceProvider& svc);
	void generate_collidable_layer(bool live = false);
	void generate_layer_textures(automa::ServiceProvider& svc);
	void set_water_level(float const to) { m_target_water_level = to; }
	void set_no_collision(bool const to) { to ? flags.map_state.set(MapState::no_collision) : flags.map_state.reset(MapState::no_collision); }

	void register_collider(std::unique_ptr<shape::ICollider> collider);
	void unregister_collider(shape::ICollider* collider);
	shape::Collider* create_collider(sf::Vector2f dim);
	shape::CircleCollider* create_collider(float radius);
	void destroy_collider(shape::ICollider* collider);
	void refresh_collider_chunks(Register<int> const& old_chunks, Register<int> const& new_chunks, shape::ICollider* ptr);

	bool check_cell_collision(shape::Collider& collider, bool foreground = false);
	bool check_cell_collision_circle(shape::CircleCollider& collider, bool collide_with_platforms = true);
	bool overlaps_corner(components::CircleSensor& sensor, LR dir);
	sf::Vector2i get_circle_collision_result(shape::CircleCollider& collider, bool collide_with_platforms = true);
	void handle_cell_collision(shape::CircleCollider& collider);
	void handle_breakable_collision(shape::CircleCollider& collider);
	void clear_projectiles();
	void clear_enemies(std::unordered_set<int> const exceptions);
	void shake_camera();
	void clear();
	void wrap(sf::Vector2f& position) const;
	void set_target_balance(float const to, audio::BalanceTarget const target);
	void set_balance(float const to, audio::BalanceTarget const target);
	void update_balance(automa::ServiceProvider& svc);
	void sound_impact();
	void set_warmed_up(bool const to = true);
	std::vector<std::unique_ptr<world::Layer>>& get_layers();
	std::unique_ptr<world::Layer>& get_middleground();
	std::unique_ptr<world::Layer>& get_obscuring_layer();
	sf::Vector2f get_nearest_target_point(sf::Vector2f from);
	sf::Vector2f get_switch_block_position(int id) const;
	sf::Vector2f last_checkpoint();
	std::vector<Explosion> const& get_explosions() { return m_explosions; }

	void debug();

	bool nearby(shape::Shape& first, shape::Shape& second) const;
	bool within_bounds(sf::Vector2f test) const;
	bool overlaps_middleground(shape::Shape& test);
	bool overlaps_middleground(sf::Vector2f test);
	sf::Vector2f compute_mtv(sf::Vector2f test);
	std::optional<float> get_middleground_surface_y(float x, float y, float upward_search_range, float downward_search_range);

	[[nodiscard]] auto get_style_id() const -> int { return m_biome.get_id(); }
	[[nodiscard]] auto get_zone_id() const -> std::uint8_t { return m_zone_id; }
	[[nodiscard]] auto get_special_drop_id() const -> int { return m_attributes.special_drop_id; }
	[[nodiscard]] auto get_chunk_id_from_position(sf::Vector2f pos) const -> std::uint8_t;
	[[nodiscard]] auto get_chunk_dimensions() const -> sf::Vector2u { return dimensions / constants::u32_chunk_size; };
	[[nodiscard]] auto off_the_bottom(sf::Vector2f point) const -> bool { return point.y > real_dimensions.y + abyss_distance; }
	[[nodiscard]] auto camera_shake() const -> bool { return flags.state.test(LevelState::camera_shake); }
	[[nodiscard]] auto get_echo_count() const -> int { return sound.echo_count; }
	[[nodiscard]] auto get_echo_rate() const -> int { return sound.echo_rate; }
	[[nodiscard]] auto has_property(MapProperties check) const -> bool { return m_attributes.properties.test(check); }
	[[nodiscard]] auto is_interior() const -> bool { return m_attributes.properties.test(MapProperties::interior); }
	[[nodiscard]] auto is_minimap() const -> bool { return m_attributes.properties.test(MapProperties::minimap); }
	[[nodiscard]] auto has_obscuring_layer() const -> bool { return m_layer_properties.test(LayerProperties::has_obscuring_layer); }
	[[nodiscard]] auto has_reverse_obscuring_layer() const -> bool { return m_layer_properties.test(LayerProperties::has_reverse_obscuring_layer); }
	[[nodiscard]] auto is_toxic() const -> bool;
	[[nodiscard]] auto is_cold() const -> bool { return m_attributes.properties.test(MapProperties::cold); }
	[[nodiscard]] auto get_biome_string() const -> std::string_view { return m_biome.get_label(); }
	[[nodiscard]] auto get_room_string() const -> std::string { return m_metadata.room; }
	[[nodiscard]] auto get_player_start() const -> sf::Vector2f { return m_player_start; }
	[[nodiscard]] auto has_entities() const -> bool { return m_entities.has_value(); }
	[[nodiscard]] auto enemies_cleared() const -> bool { return enemy_catalog.enemies.empty() && cooldowns.loading.is_complete(); }
	[[nodiscard]] auto num_colliders() const -> std::size_t { return m_colliders.size(); }
	[[nodiscard]] auto num_registered_chunks() const -> std::size_t { return m_chunks.size(); }
	[[nodiscard]] auto num_colliders_in_chunk(std::size_t const which) const -> std::size_t { return m_chunks.at(which).size(); }
	[[nodiscard]] auto get_active_emitters_size() const -> std::size_t { return active_emitters.size(); }
	[[nodiscard]] auto get_ambience_balance() const -> float;
	[[nodiscard]] auto get_music_balance() const -> float;
	[[nodiscard]] auto get_closest_home_point(sf::Vector2f const check) const -> sf::Vector2f;
	[[nodiscard]] auto get_random_home_point(std::vector<sf::Vector2f> exclusions = {}) const -> sf::Vector2f;
	[[nodiscard]] auto get_actual_tile_color(int index) const -> sf::Color;
	[[nodiscard]] auto get_tile_color(int cycle, int index) const -> sf::Color;
	[[nodiscard]] auto get_effect_channel() const -> int;
	[[nodiscard]] auto get_biome_properties() const -> dj::Json const&;
	[[nodiscard]] auto get_water_level() const -> float { return m_water_level; }
	[[nodiscard]] auto get_temperature() const -> float { return m_temperature_shift ? m_temperature_shift->get_normalized() : 1.f; }
	[[nodiscard]] auto is_frozen() const -> bool;
	[[nodiscard]] auto is_warmed_up() const -> bool;
	[[nodiscard]] auto get_darken_factor() const -> float;

	dj::Json const& get_json_data(automa::ServiceProvider& svc) const;

	std::size_t get_index_at_position(sf::Vector2f position);
	int get_tile_value_at_position(sf::Vector2f position);
	Tile& get_cell_at_position(sf::Vector2f position);

	enemy::Enemy* get_enemy(int id);

	template <typename T>
	std::vector<T*> get_entities() {
		std::vector<T*> ret;
		if (m_entities) {
			for (auto const& entity : m_entities.value().variables.entities) {
				if (auto* e = dynamic_cast<T*>(entity.get())) { ret.push_back(e); }
			}
		}
		return ret;
	}

	// layers
	sf::Vector2<int> metagrid_coordinates{};
	sf::Vector2f real_dimensions{}; // pixel dimensions (maybe useless)
	sf::Vector2u dimensions{};		// points on the 32x32-unit grid

	// entities
	std::vector<arms::Projectile> active_projectiles{};
	// std::vector<entity::Portal> portals{};
	// std::vector<entity::Inspectable> inspectables{};
	std::vector<entity::Bed> beds{};
	// std::vector<entity::Animator> animators{};
	std::vector<entity::Effect> effects{};
	std::vector<entity::Effect> frame_effects{};
	std::array<std::vector<std::unique_ptr<vfx::Scenery>>, 6> scenery_layers{};
	std::vector<item::Loot> active_loot{};
	std::vector<Laser> lasers{};

	std::vector<Spawner> spawners{};
	std::vector<Spike> spikes{};
	std::vector<std::unique_ptr<SwitchButton>> switch_buttons{};
	std::vector<Checkpoint> checkpoints{};
	std::vector<TimerBlock> timer_blocks{};
	std::vector<EnemySpawn> enemy_spawns{};
	std::vector<vfx::Atmosphere> atmosphere{};
	std::vector<sf::Vector2f> target_points{};
	std::vector<sf::Vector2f> home_points{};
	std::vector<std::unique_ptr<Waterfall>> waterfalls{};
	std::vector<std::unique_ptr<entity::Mine>> mines{};

	// vfx
	std::vector<Fire> fire{};

	std::unique_ptr<graphics::Background> background{};

	sf::RectangleShape center_box{};

	float collision_barrier{2.5f};

	int room_id{}; // should be assigned to its constituent chunks
	bool debug_mode{};
	bool game_over{};
	bool use_template{};

	player::Player* player;
	automa::ServiceProvider* m_services;

	util::Cooldown spawning{2};
	util::Counter spawn_counter{};
	struct {
		util::Cooldown fade_obscured{};
		util::Cooldown loading{};
		util::Cooldown enter_from_bottom;
	} cooldowns{};

	// debug
	util::Stopwatch stopwatch{};
	util::Cooldown end_demo{500};
	std::vector<PointLight> point_lights{};
	float darken_factor{};

	// debug
	int num_collision_checks{};

	audio::SoundBalance music_balance{};
	audio::SoundBalance ambience_balance{};

	sf::RenderTexture m_entity_texture{};
	sf::RenderTexture m_static_entity_texture{};

  private:
	void draw_npc_facing_debug(std::vector<NPC*> const& npcs, player::Player& player);

  private:
	MapAttributes m_attributes{};
	util::BitFlags<LayerProperties> m_layer_properties{};

	std::optional<EntitySet> m_entities{};
	std::optional<HazardMap> m_hazards{};
	std::vector<std::unique_ptr<vfx::Emitter>> active_emitters{};
	std::vector<Explosion> m_explosions{};
	std::vector<ExplosionSpecifications> m_chain_explosions{};

	std::vector<CompositeLayer> m_composite_layers{};

	// weather
	std::optional<vfx::WeatherSpecifications> m_weather_specs{};
	std::unique_ptr<vfx::Weather> m_weather{};
	std::vector<SurfacePoint> m_surface_points{};

	// temperature
	std::optional<util::Cooldown> m_temperature_shift{};

	FlatShader m_flat_shader;
	std::optional<Palette> m_palette{};
	int abyss_distance{512};
	sf::Vector2f m_player_start{};

	std::uint8_t m_zone_id{};
	Biome m_biome{};
	struct {
		std::string room{};
	} m_metadata{};

	struct {
		graphics::DayNightShifter shifter{};
	} m_camera_effects{};

	struct {
		int echo_rate{};
		int echo_count{};
	} sound{};

	struct {
		util::BitFlags<LevelState> state{};
		util::BitFlags<MapState> map_state{};
	} flags{};
	int m_middleground{};

	float m_water_level{};
	float m_target_water_level{};

	SceneContext* m_context = nullptr;

	io::Logger m_logger{"Map"};
	bool m_destroying{false};

  public:
	enemy::EnemyCatalog enemy_catalog;
	std::vector<std::unique_ptr<FallingBlock>> falling_blocks{};
	std::vector<std::unique_ptr<Breakable>> breakables{};
	std::vector<std::unique_ptr<Platform>> platforms{};
	std::vector<std::unique_ptr<SwitchBlock>> switch_blocks{};
	std::vector<std::unique_ptr<Incinerite>> incinerite_blocks{};
	std::vector<std::unique_ptr<BrittleBlock>> brittle_blocks{};
	std::vector<std::unique_ptr<entity::Chest>> chests{};
	std::vector<std::unique_ptr<Pushable>> pushables{};
	std::vector<CameraAnchor> m_camera_anchors{};
	sf::Image m_tileset_image{};
};

} // namespace fornani::world
