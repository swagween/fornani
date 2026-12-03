
#pragma once

#include <fornani/components/CircleSensor.hpp>
#include <fornani/components/PhysicsComponent.hpp>
#include <fornani/components/SteeringBehavior.hpp>
#include <fornani/entities/Mobile.hpp>
#include <fornani/entities/item/Drop.hpp>
#include <fornani/entities/item/Headgear.hpp>
#include <fornani/entities/item/HeldItem.hpp>
#include <fornani/entities/item/Scarf.hpp>
#include <fornani/entities/packages/Caution.hpp>
#include <fornani/entities/packages/Health.hpp>
#include <fornani/entities/player/Catalog.hpp>
#include <fornani/entities/player/Piggybacker.hpp>
#include <fornani/entities/player/PlayerAnimation.hpp>
#include <fornani/entities/player/PlayerAttributes.hpp>
#include <fornani/entities/player/PlayerController.hpp>
#include <fornani/entities/player/VisitHistory.hpp>
#include <fornani/entities/player/Wallet.hpp>
#include <fornani/events/Subscription.hpp>
#include <fornani/graphics/Animatable.hpp>
#include <fornani/graphics/Indicator.hpp>
#include <fornani/graphics/SpriteHistory.hpp>
#include <fornani/graphics/TextureUpdater.hpp>
#include <fornani/gui/HealthBar.hpp>
#include <fornani/gui/WardrobeWidget.hpp>
#include <fornani/io/Logger.hpp>
#include <fornani/particle/Antenna.hpp>
#include <fornani/physics/RegisteredCollider.hpp>
#include <fornani/shader/FlatShader.hpp>
#include <fornani/utils/BitFlags.hpp>
#include <fornani/utils/Flaggable.hpp>
#include <fornani/utils/QuestCode.hpp>
#include <fornani/weapon/Arsenal.hpp>
#include <fornani/weapon/Hotbar.hpp>
#include <fornani/world/Camera.hpp>
#include <utility>

namespace fornani {
class Game;
}

namespace fornani::gui {
class Console;
class InventoryWindow;
} // namespace fornani::gui

namespace fornani::world {
class Map;
}

namespace fornani::automa {
struct ServiceProvider;
}

namespace fornani::player {

constexpr sf::Vector2f player_dimensions_v = {20.0f, 20.f};
constexpr float head_height_v{8.f};

constexpr float PLAYER_START_X = 100.0f;
constexpr float PLAYER_START_Y = 100.0f;
constexpr float JUMPBOX_HEIGHT = 8.0f;
constexpr float DETECTOR_WIDTH = 8.0f;
constexpr float DETECTOR_HEIGHT = 22.0f;
constexpr float WALL_SLIDE_DETECTOR_OFFSET = 20.0f;
constexpr float DETECTOR_BUFFER = (player_dimensions_v.x - DETECTOR_HEIGHT) / 2;
constexpr int JUMP_BUFFER_TIME = 12;
constexpr auto default_invincibility_time_v = 300;
constexpr int ANCHOR_BUFFER = 50;
constexpr int num_sprites{220};

struct PlayerStats {
	float shield_dampen{0.01f};
};

struct PhysicsStats {
	float grav{};
	float ground_fric{};
	float air_fric{};
	float x_acc{};
	float air_multiplier{};
	float sprint_multiplier{};
	float jump_velocity{};
	float jump_release_multiplier{};
	float hurt_acc{};
	sf::Vector2f maximum_velocity{};
	float mass{};
	float vertical_dash_multiplier{};
	float dash_speed{};
	float dash_dampen{};
	float wallslide_speed{};
	float antenna_friction{0.955f};
	float antenna_force{0.58f};
	float roll_speed{};
	float slide_speed{};
};

struct Counters {
	int invincibility{};
	util::FloatCounter toxicity{};
	util::FloatCounter chill{};
};

struct CornerSensor {
	components::CircleSensor left;
	components::CircleSensor right;
};

struct HurtEffect {
	util::Cooldown timer;
	sf::Color color;
	float damage;
};

enum class PlayerDeathType : std::uint8_t { normal, crushed, drowned, swallowed, fallen, abyss, annihilated, frozen, shot_down };
enum class PlayerFlags : std::uint8_t {
	killed,
	dir_switch,
	show_weapon,
	impart_recoil,
	sleep,
	wake_up,
	busy,
	dash_kick,
	trial,
	cutscene,
	hit_target,
	in_front_of_door,
	health_increase,
	console_open,
	ability_acquisition,
	in_reward_sequence,
	stunned,
	bonus_health_added,
	disable_abilities,
	holding_item,
	drank,
	failed_to_drink,
	boss_fight,
	in_goo,
	special_render,
	intangible,
	no_turn,
	encumbered,
	knocked_over,
	heavy,
	flat_shaded,
	poisoned,
	refresh_weapons,
	laser_collision,
	no_hurt_effects,
	frozen,
	dogfight,
	encased
};
enum class Triggers : std::uint8_t { hurt };

struct Flags {
	util::BitFlags<Triggers> triggers{};
};

struct AbilityUsage {
	util::Counter dash{};
	util::Counter doublejump{};
};

class Player final : public Mobile, public Flaggable<PlayerFlags> {
  public:
	Player(automa::ServiceProvider& svc);

	void serialize(dj::Json& out) const;
	void unserialize(dj::Json const& in);

	void register_with_map(world::Map& map);
	void unregister_with_map();

	friend class PlayerController;
	friend class PlayerAnimation;
	friend class fornani::Game;

	// member functions
	void update(world::Map& map);
	void frame_update();
	void simple_update(); // collider-free update
	void render(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam);
	void render(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam, sf::Vector2f forced_position);
	void render_indicators(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam);
	void assign_texture(sf::Texture& tex);
	void start_tick();
	void end_tick();
	void purchase(int amount);
	void give_bonus_health(int amount);
	void set_invincible(int time = default_invincibility_time_v);

	// animation machine
	void request_animation(AnimState const to) { m_animation_machine.request(to); }
	template <typename Factory>
	void force_animation(AnimState to, std::string_view tag, Factory&& factory) {
		m_animation_machine.force(to, tag);
		m_animation_machine.state_function = std::forward<Factory>(factory)(get_animation());
	}
	void turn();
	void set_animation_flag(AnimTriggers const flag, bool on = true) { on ? m_animation_machine.triggers.set(flag) : m_animation_machine.triggers.reset(flag); }
	void set_sleep_timer(int time = 0) { m_animation_machine.set_sleep_timer(time); }
	void set_death_type(PlayerDeathType const to) { m_death_type = to; }
	[[nodiscard]] auto get_elapsed_animation_ticks() const -> int { return p_animatable.animation.get_elapsed_ticks(); }
	[[nodiscard]] auto get_window_position() const -> sf::Vector2f { return p_animatable.get_window_position(); }

	void update_animation();
	void update_sprite();
	void handle_turning();
	void flash_sprite();
	void set_idle();
	void set_sitting();
	void set_jumping();
	void set_slow_walk();
	void set_knocked_over();
	void set_sleeping(bool on_floor = false);
	void set_dogfight();
	void stall_idle_timer();
	void flat_shade(sf::Color color);
	void set_hurt();
	void set_direction(Direction to);
	void piggyback(int id);
	void set_demo_position(sf::Vector2f const to) { m_demo_position = to; }
	void place_at_demo_position() { set_position(m_demo_position); }
	void reveal_item(int id) { catalog.inventory.reveal_item(id); }
	void add_toxicity(float amount = 0.1f);
	void add_chill(float amount = 0.1f);
	void refresh_headgear();

	// state
	[[nodiscard]] auto alive() const -> bool { return !health.is_dead(); }
	[[nodiscard]] auto is_dead() const -> bool { return m_death_type.has_value(); }
	[[nodiscard]] auto is_death_complete() const -> bool { return m_death_cooldown.is_almost_complete(); }
	[[nodiscard]] auto is_stunned() const -> bool { return has_flag_set(PlayerFlags::stunned); }
	[[nodiscard]] auto is_knocked_over() const -> bool { return has_flag_set(PlayerFlags::knocked_over); }
	[[nodiscard]] auto had_special_death() const -> bool { return m_death_type ? m_death_type.value() != PlayerDeathType::normal : false; }
	[[nodiscard]] auto has_death_type(PlayerDeathType const test) const -> bool { return m_death_type ? m_death_type.value() == test : false; }
	[[nodiscard]] auto get_i_death_type() const -> int { return m_death_type ? static_cast<int>(m_death_type.value()) : -1; }
	[[nodiscard]] auto is_busy() const -> bool { return has_flag_set(PlayerFlags::busy); }
	[[nodiscard]] auto is_in_custom_sleep_event() const -> bool { return m_animation_machine.is_sleep_timer_running(); }
	[[nodiscard]] auto death_animation_over() -> bool { return m_animation_machine.death_over(); }
	[[nodiscard]] auto just_died() const -> bool { return has_flag_set(PlayerFlags::killed); }
	[[nodiscard]] auto height() const -> float { return get_collider().dimensions.y; }
	[[nodiscard]] auto width() const -> float { return get_collider().dimensions.x; }
	[[nodiscard]] auto get_center() const -> sf::Vector2f { return collider.has_value() ? get_collider().get_center() : m_sprite_position; }
	[[nodiscard]] auto get_ear_position() const -> sf::Vector2f { return m_ear.physics.position; }
	[[nodiscard]] auto get_position() const -> sf::Vector2f { return collider.has_value() ? get_collider().physics.position : m_sprite_position; }
	[[nodiscard]] auto arsenal_size() const -> std::size_t { return arsenal ? arsenal.value().size() : 0; }
	[[nodiscard]] auto quick_direction_switch() const -> bool { return has_flag_set(PlayerFlags::dir_switch); }
	[[nodiscard]] auto pushing() const -> bool { return m_animation_machine.is_state(AnimState::push) || m_animation_machine.is_state(AnimState::between_push); }
	[[nodiscard]] auto is_sneaking() const -> bool { return is_in_animation(player::AnimState::crouch) || is_in_animation(player::AnimState::crawl); }
	[[nodiscard]] auto has_item(int id) const -> bool { return catalog.inventory.has_item(id); }
	[[nodiscard]] auto has_item(std::string_view tag) const -> bool { return catalog.inventory.has_item(tag); }
	[[nodiscard]] auto has_item_equipped(std::string_view id) const -> bool { return catalog.inventory.has_item_equipped(id); }
	[[nodiscard]] auto has_weapon(std::string_view tag) const -> bool;
	[[nodiscard]] auto invincible() const -> bool { return health.invincible(); }
	[[nodiscard]] auto has_map() const -> bool { return catalog.inventory.has_item(16); }
	[[nodiscard]] auto has_collider() const -> bool { return collider.has_value() ? collider.value().get().has_collider() : false; }
	[[nodiscard]] auto moving_left() const -> bool { return directions.movement.lnr == LNR::left; }
	[[nodiscard]] auto switched_weapon() -> bool { return hotbar->switched() || consume_flag(PlayerFlags::refresh_weapons); }
	[[nodiscard]] auto firing_weapon() -> bool { return controller.shot(); }
	[[nodiscard]] auto get_piggyback_socket() const -> sf::Vector2f { return m_piggyback_socket; }
	[[nodiscard]] auto get_scarf_socket() const -> sf::Vector2f { return m_scarf_socket; }
	[[nodiscard]] auto get_camera_position() const -> sf::Vector2f { return m_camera.camera.get_position(); }
	[[nodiscard]] auto get_actual_camera_position() const -> sf::Vector2f { return m_camera.camera.get_actual_position(); }
	[[nodiscard]] auto get_camera_center() const -> sf::Vector2f { return m_camera.camera.get_center(); }
	[[nodiscard]] auto get_lantern_position() const -> sf::Vector2f { return m_lighting.physics.position; }
	[[nodiscard]] auto get_camera_focus_point() const -> sf::Vector2f;
	[[nodiscard]] auto get_facing_scale() const -> sf::Vector2f { return controller.facing_left() ? sf::Vector2f{-1.f, 1.f} : sf::Vector2f{1.f, 1.f}; }
	[[nodiscard]] auto is_in_animation(AnimState check) const -> bool { return m_animation_machine.get_state() == check; }
	[[nodiscard]] auto get_desired_direction() const -> SimpleDirection { return SimpleDirection{directions.desired}; }
	[[nodiscard]] auto get_actual_direction() const -> SimpleDirection { return SimpleDirection{directions.actual}; }
	[[nodiscard]] auto get_piggybacker_id() const -> int { return piggybacker ? piggybacker->get_id() : 0; }
	[[nodiscard]] auto get_luck() const -> float { return m_attributes.luck; }
	[[nodiscard]] auto get_item_count(std::string_view tag) -> int;
	[[nodiscard]] bool is_intangible() const;
	[[nodiscard]] bool is_swimming() const;
	[[nodiscard]] auto can_be_stunned() const -> bool;
	[[nodiscard]] auto on_water_surface() const -> bool;
	[[nodiscard]] auto get_roll_multiplier() const -> float;
	[[nodiscard]] auto get_kick_damage() const -> float;
	[[nodiscard]] auto get_arm_strength() const -> float;
	[[nodiscard]] auto get_hurt_effect() const -> HurtEffect const& { return m_hurt_effect; }
	[[nodiscard]] auto get_chill() const -> float { return counters.chill.get(); }
	[[nodiscard]] auto has_magnet() const -> bool;
	[[nodiscard]] auto get_ability_usage() const -> AbilityUsage const& { return m_ability_usage; }

	void set_desired_direction(SimpleDirection to) { directions.desired = Direction{to}; }

	void set_camera_bounds(sf::Vector2f to_bounds) { m_camera.camera.set_bounds(to_bounds); }
	void force_camera_center() { m_camera.camera.force_center(get_camera_focus_point()); }

	void set_position(sf::Vector2f new_pos, bool centered = false);
	void lerp_to_position(sf::Vector2f new_pos, float dt, float speed = 1.f);
	void set_position_on_grid(sf::Vector2i grid_pos);
	void set_draw_position(sf::Vector2f const to);
	void freeze_position();
	void shake_sprite();
	void update_direction();
	void update_camera();
	void update_weapon(world::Map& map);
	void update_weapon_simple();
	void walk();
	void hurt(float amount = 1.f, bool force = false);
	void on_crush(world::Map& map);
	void handle_map_collision(world::Map& map);
	void update_antennae();
	void sync_antennae();
	void apply_impulse(sf::Vector2f impulse);
	void clear_impulses();
	void bhop(float const multiplier = 1.1f);
	void set_busy(bool flag) { set_flag(PlayerFlags::busy, flag); }
	void stun(float multiplier = 1.f);
	void hurt_and_stun(float multiplier = 1.f);
	void knock_over();
	void freeze_solid();
	void set_trigger(Triggers const to_set, bool on = true) { on ? flags.triggers.set(to_set) : flags.triggers.reset(to_set); }

	bool grounded() const;
	bool fire_weapon();

	void update_invincibility();
	void update_wardrobe();
	void start_over();
	void heal(float amount = 1.f);
	void give_drop(item::DropType type, float value);
	void give_item_by_id(int id, int amount);
	void give_item(std::string_view label, int amount, bool from_save = false);
	void hold_item(int id);
	void use_item();
	EquipmentStatus equip_item(int const id, int const swapped = -1);
	void add_to_hotbar(std::string_view tag);
	void remove_from_hotbar(std::string_view tag);
	void set_outfit(std::array<int, static_cast<int>(ApparelType::END)> to_outfit);
	[[nodiscard]] auto get_outfit() -> std::array<int, static_cast<int>(ApparelType::END)> { return catalog.wardrobe.get(); }
	[[nodiscard]] auto get_animation() -> PlayerAnimation& { return m_animation_machine; }

	void reset_flags();
	void reset_water_flags();
	void total_reset();
	void map_reset();
	void exit_water();

	arms::Weapon& equipped_weapon();
	void push_to_loadout(std::string_view tag);
	void pop_from_loadout(std::string_view tag);

	// map helpers
	SimpleDirection entered_from() const;

	// for ledge testing
	entity::Caution caution{};

	// components
	PlayerController controller;
	shape::Shape hurtbox{};
	shape::Shape waterbox{};
	shape::Shape distant_vicinity{};
	Health health;
	Wallet wallet{};
	graphics::Indicator health_indicator;
	graphics::Indicator orb_indicator;

	// weapons
	std::optional<arms::Arsenal> arsenal{};
	std::optional<arms::Hotbar> hotbar{};

	sf::Vector2f anchor_point{};
	sf::Vector2f sprite_offset;

	std::vector<std::unique_ptr<vfx::Antenna>> antennae{};

	PlayerStats player_stats{0.06f};
	PhysicsStats physics_stats{};
	Flags flags{};
	util::Cooldown hurt_cooldown{};	 // for animation
	util::Cooldown force_cooldown{}; // for player hurt forces
	struct {
		util::Cooldown tutorial{400};
		util::Cooldown sprint_tutorial{800};
		util::Cooldown push{32};
		util::Cooldown stun{128};
		util::Cooldown suffocate{360};
		util::Cooldown stun_immunity{400};
		util::Cooldown post_push{20};
		util::Cooldown water_exit{80};
	} cooldowns{};
	Counters counters{};
	std::vector<sf::Vector2f> accumulated_forces{};
	std::optional<util::QuestCode> quest_code{};
	std::optional<Piggybacker> piggybacker{};

	automa::ServiceProvider* m_services;

	// sprites
	graphics::SpriteHistory dash_effect;

	// texture updater
	graphics::TextureUpdater texture_updater{};

	Catalog catalog{};
	gui::WardrobeWidget wardrobe_widget;
	VisitHistory visit_history{};

	[[nodiscard]] auto can_dash_kick() const -> bool;

  private:
	void handle_item_logic();
	void set_facing_direction(SimpleDirection to_direction) { directions.desired = to_direction; }
	[[nodiscard]] auto abilities_disabled() const -> bool;

  private:
	PlayerAnimation m_animation_machine;
	PlayerAttributes m_attributes;
	Animatable m_sprite_overlay;

	dj::Json m_physics_data{};

	std::optional<PlayerDeathType> m_death_type{};
	std::optional<item::HeldItem> m_currently_held_item{};
	std::optional<item::Headgear> m_headgear{};
	std::optional<item::Scarf> m_scarf{};
	std::optional<world::Map*> m_map;

	CornerSensor m_corner_sensor;

	[[nodiscard]] auto can_dash() const -> bool;
	[[nodiscard]] auto can_omnidirectional_dash() const -> bool;
	[[nodiscard]] auto can_doublejump() const -> bool;
	[[nodiscard]] auto can_roll() const -> bool;
	[[nodiscard]] auto can_slide() const -> bool;
	[[nodiscard]] auto can_jump() const -> bool;
	[[nodiscard]] auto can_wallslide() const -> bool;
	[[nodiscard]] auto can_wallcling() const -> bool;
	[[nodiscard]] auto can_walljump() const -> bool;
	[[nodiscard]] auto can_dive() const -> bool;
	[[nodiscard]] auto can_corner_flip() const -> bool;

	struct {
		components::SteeringBehavior steering{};
		components::PhysicsComponent physics{};
	} m_lighting{};

	struct {
		float stop{5.8f};
		float wallslide{-1.5f};
		float suspend{0.9f};
		float landed{0.4f};
		float run{0.02f};
		float quick_turn{0.9f};
	} thresholds{};

	Direction left_squish{};
	Direction right_squish{};

	struct {
		Camera camera{};
		sf::Vector2f target_point{};
	} m_camera{};

	sf::Vector2f m_sprite_position{};
	sf::Vector2f m_shake_offset{};
	sf::Vector2f m_weapon_socket{};
	sf::Vector2f m_piggyback_socket{};
	sf::Vector2f m_scarf_socket{};
	sf::Vector2f m_head_socket{};
	sf::Vector2f m_demo_position{};
	components::SteeringComponent m_ear{};
	std::pair<sf::Vector2f, sf::Vector2f> m_antenna_sockets{};
	util::Cooldown m_sprite_shake;
	util::Cooldown m_hurt_cooldown;
	util::Cooldown m_death_cooldown;

	FlatShader m_flat_shader;
	HurtEffect m_hurt_effect;

	std::vector<sf::Vector2f> accumulated_momentum{};

	AbilityUsage m_ability_usage{};

	Health m_air_supply;
	gui::HealthBar m_air_supply_bar;

	std::shared_ptr<Slot const> slot{std::make_shared<Slot const>()};

	io::Logger m_logger{"player"};
};

} // namespace fornani::player
