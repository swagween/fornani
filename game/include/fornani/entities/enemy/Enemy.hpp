
#pragma once

#include <fornani/audio/Soundboard.hpp>
#include <fornani/core/Debug.hpp>
#include <fornani/entities/Entity.hpp>
#include <fornani/entities/Mobile.hpp>
#include <fornani/entities/animation/StateMachine.hpp>
#include <fornani/entities/packages/FloatingPart.hpp>
#include <fornani/entities/packages/Health.hpp>
#include <fornani/entities/world/Chest.hpp>
#include <fornani/graphics/Animatable.hpp>
#include <fornani/graphics/Indicator.hpp>
#include <fornani/gui/HealthBar.hpp>
#include <fornani/io/Logger.hpp>
#include <fornani/utils/BitFlags.hpp>
#include <fornani/utils/Flaggable.hpp>
#include <fornani/utils/ID.hpp>
#include <fornani/utils/StateFunction.hpp>
#include <string_view>

namespace fornani::player {
class Player;
}

namespace fornani::world {
class Map;
}

namespace fornani::arms {
class Projectile;
}

namespace fornani {
class FlatShader;
}

namespace fornani::enemy {

struct EnemyParameters;

using EntityHandle = std::uint64_t;

enum class EnemyChannel : std::uint8_t { standard, hurt_1, hurt_2, invincible, extra_1, extra_2 };
enum class EnemySize : std::uint8_t { tiny, small, medium, large, giant };

enum class GeneralFlags : std::uint8_t {
	mobile,
	gravity,
	player_collision,
	hurt_on_contact,
	map_collision,
	post_death_render,
	no_loot,
	custom_sounds,
	uncrushable,
	foreground,
	background,
	spawned,
	transcendent,
	rare_drops,
	permadeath,
	has_invincible_channel,
	invincible_secondary,
	spike_collision,
	custom_channels,
	semipermanent,
	no_tick,
	boss,
	kick_immune,
	tick_slowdown,
	no_death_flare,
	no_carnage
};

enum class StateFlags : std::uint8_t {
	alive,
	alert,
	hostile,
	shot,
	vulnerable,
	hurt,
	shaking,
	special_death_mode,
	invisible,
	advance,
	no_shake,
	out_of_zone,
	intangible,
	health_exposed,
	despawn,
	pre_battle_invincibility,
	special_event,
	blocked_projectile,
	killed,
	damaged,
	dash_kicked
};

enum class Triggers : std::uint8_t { hostile, alert };
enum class Variant : std::uint8_t { beast, soldier, elemental, worker, guardian };

struct Attributes {
	float base_hp{};
	float base_damage{};
	float speed{};
	float loot_multiplier{};
	sf::Vector2<int> drop_range{};
	int rare_drop_id{};
	int respawn_distance{};
	float gravity{};
	EnemySize size{EnemySize::medium};
	float treasure_chance{};
	float gem_multiplier = 1.f;
	arms::Team team{arms::Team::skycorps};
	float damage_tolerance{32.f};
};

struct Treasure {
	entity::ChestType type{};
	float drop_chance{};
	std::string tag{};
	bool mythic{};
};

struct EnemySounds {
	std::vector<std::string> hurt{};
	std::vector<std::string> death{};
};

struct Flags {
	util::BitFlags<GeneralFlags> general{};
	util::BitFlags<StateFlags> state{};
	util::BitFlags<Triggers> triggers{};
};

class Enemy : public Mobile {
  public:
	Enemy(automa::ServiceProvider& svc, world::Map& map, std::string_view label, bool spawned = false, int variant = 0, sf::Vector2<int> start_direction = {-1, 0});
	Enemy(automa::ServiceProvider& svc, world::Map& map, std::string_view label, EnemyParameters const& params);

	void set_stable_id(std::pair<int, sf::Vector2<int>> code);

	virtual void update(automa::ServiceProvider& svc, world::Map& map, player::Player& player);
	virtual void render(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam);
	virtual void gui_render([[maybe_unused]] automa::ServiceProvider& svc, [[maybe_unused]] sf::RenderWindow& win, [[maybe_unused]] sf::Vector2f cam) {};
	void post_update(automa::ServiceProvider& svc, world::Map& map, player::Player& player, bool tick = true) override;
	void submit(FlatShader& shader, sf::RenderWindow& win);

	void render_indicators(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam);

	void handle_player_collision(player::Player& player) const;
	void handle_collision(shape::Collider& other);
	void on_hit(automa::ServiceProvider& svc, world::Map& map, arms::Projectile& proj, player::Player& player);
	void kill(automa::ServiceProvider& svc, world::Map& map, sf::Vector2f direction = {});
	void spawn_treasure(automa::ServiceProvider& svc, world::Map& map);
	void on_crush(world::Map& map);
	bool seek_home(world::Map& map);
	void set_channel(EnemyChannel to) { p_animatable.set_channel(static_cast<int>(to)); }
	void despawn() { flags.state.set(StateFlags::despawn); }
	void set_handle(EntityHandle to) { metadata.handle = to; }
	void center_at_position();
	void set_special_event(bool to = true) { to ? flags.state.set(StateFlags::special_event) : flags.state.reset(StateFlags::special_event); }
	void respond_to_damage();
	void set_disappeared(bool const to);
	void set_reference_point(sf::Vector2f const to) { p_reference_point = to; }

	[[nodiscard]] auto is_hostile() const -> bool { return flags.state.test(StateFlags::hostile); }
	[[nodiscard]] auto is_alert() const -> bool { return flags.state.test(StateFlags::alert); }
	[[nodiscard]] auto is_hurt() const -> bool { return hurt_effect.running(); }
	[[nodiscard]] auto is_invincible() const -> bool { return !flags.state.test(StateFlags::vulnerable) || flags.state.test(StateFlags::pre_battle_invincibility); }
	[[nodiscard]] auto is_intangible() const -> bool { return flags.state.test(StateFlags::intangible); }
	[[nodiscard]] auto despawn_requested() const -> bool { return flags.state.test(StateFlags::despawn); }
	[[nodiscard]] auto hostility_triggered() const -> bool { return flags.triggers.test(Triggers::hostile); }
	[[nodiscard]] auto alertness_triggered() const -> bool { return flags.triggers.test(Triggers::alert); }
	[[nodiscard]] auto get_attributes() const -> Attributes { return attributes; }
	[[nodiscard]] auto get_flags() const -> Flags { return flags; }
	[[nodiscard]] auto get_id() const -> int { return metadata.id; }
	[[nodiscard]] auto get_stable_id() const -> StableID { return metadata.stable_id; }
	[[nodiscard]] auto get_handle() const -> int { return metadata.handle; }
	[[nodiscard]] auto get_team() const -> arms::Team { return attributes.team; }
	[[nodiscard]] auto has_secondary_collider() const -> bool { return secondary_collider.has_value(); }
	[[nodiscard]] auto get_secondary_collider() const -> shape::Collider& { return secondary_collider.value().get().get_reference(); }
	[[nodiscard]] auto died() const -> bool { return health.is_dead(); }
	[[nodiscard]] auto just_died() const -> bool { return health.is_dead() && post_death.get() == afterlife; }
	[[nodiscard]] auto gone() const -> bool { return post_death.is_complete(); }
	[[nodiscard]] auto half_health() const -> bool { return health.get_normalized() < 0.5f; }
	[[nodiscard]] auto player_collision() const -> bool { return flags.general.test(GeneralFlags::player_collision); }
	[[nodiscard]] auto has_map_collision() const -> bool { return flags.general.test(GeneralFlags::map_collision); }
	[[nodiscard]] auto spawn_loot() const -> bool { return !flags.general.test(GeneralFlags::no_loot); }
	[[nodiscard]] auto is_background() const -> bool { return flags.general.test(GeneralFlags::background); }
	[[nodiscard]] auto is_foreground() const -> bool { return flags.general.test(GeneralFlags::foreground); }
	[[nodiscard]] auto is_transcendent() const -> bool { return flags.general.test(GeneralFlags::transcendent); }
	[[nodiscard]] auto permadeath() const -> bool { return flags.general.test(GeneralFlags::permadeath); }
	[[nodiscard]] auto was_damaged() -> bool { return flags.state.consume(StateFlags::damaged); }
	[[nodiscard]] auto was_dash_kicked() -> bool { return flags.state.consume(StateFlags::dash_kicked); }
	[[nodiscard]] auto get_damage_threshold() const -> float { return attributes.damage_tolerance > 0.f ? p_damage_over_time.get() / attributes.damage_tolerance : 0.f; }

	shape::Shape const& get_alert_range() const { return physical.alert_range; }

	void intangible_start(int time) { intangibility.start(time); }
	void set_position(sf::Vector2f pos) {
		get_collider().physics.position = pos;
		get_collider().sync_components();
		health_indicator.set_position(pos);
	}
	void cancel_shake() {
		energy = {};
		m_random_offset = {};
	}

	void set_position_from_scaled(sf::Vector2f pos);
	void hurt(float amount = 1.f);
	void hurt(automa::ServiceProvider& svc, float amount = 1.f);
	void shake() { energy = hit_energy; }
	void stop_shaking() { flags.state.reset(StateFlags::shaking); }
	void kill();

	Health health;
	graphics::Indicator health_indicator;

	void debug();

  protected:
	std::string label{};
	std::optional<shape::RegisteredCollider> secondary_owned_collider;
	std::optional<std::reference_wrapper<shape::RegisteredCollider>> secondary_collider;
	Flags flags{};
	Attributes attributes{};
	util::Cooldown post_death{};
	util::Cooldown hitstun{};
	util::Cooldown impulse{};
	util::Cooldown intangibility{};
	util::Cooldown m_weakness;
	int afterlife{200};
	sf::Vector2f m_death_position{};
	sf::Vector2f p_reference_point{};

	util::Cooldown hurt_effect{};
	util::Cooldown hurt_flash_effect{};
	util::Cooldown m_crush;

	EnemyChannel m_custom_channel{};
	std::optional<Animatable> m_effects_overlay{};
	EnemySounds p_sounds{};
	util::FloatCounter p_damage_over_time{};

	std::optional<std::vector<Treasure>> m_treasure{};

	struct {
		int id{};
		int variant{};
		StableID stable_id{};
		EntityHandle handle{};
	} metadata{};

	struct {
		std::vector<shape::Shape> hurtbox_atlas{};
		std::vector<shape::Shape> hurtboxes{};
		shape::Shape alert_range{};
		shape::Shape hostile_range{};
		shape::Shape home_detector{};
	} physical{};

	struct {
		int effect_type{};
		int effect_size{};
	} visual;

	struct {
		util::Cooldown hurt_sound_cooldown{24};
	} sound{};

	// shake
	float energy{};
	float dampen{0.1f};
	float hit_energy{6.f};

	fornani::io::Logger m_logger{"Enemy"};

  private:
	util::Cooldown m_freeze;
	sf::Vector2f m_random_offset{};
	sf::Vector2f m_native_offset{};
	gui::HealthBar m_health_bar;
};

} // namespace fornani::enemy
