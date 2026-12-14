
#pragma once

#include <fornani/components/PhysicsComponent.hpp>
#include <fornani/io/Logger.hpp>
#include <fornani/physics/PhysicsProperties.hpp>
#include <fornani/physics/Shape.hpp>
#include <fornani/systems/Register.hpp>
#include <fornani/utils/Flaggable.hpp>
#include <fornani/utils/Polymorphic.hpp>

namespace fornani::world {
class Map;
class Tile;
} // namespace fornani::world

namespace fornani::automa {
struct ServiceProvider;
}

namespace fornani::shape {

constexpr auto vicinity_pad_v = 31.f;

class Collider;
class CircleCollider;

enum class ColliderFlags : std::uint8_t {
	custom_properties,
	changed,
	intangible,
	simple,
	no_physics,
	registered,
	crushed,
	landed,
	in_water,
	submerged,
	sinking,
	no_update,
	left_walljump,
	right_walljump,
	gravity,
	in_goo,
	momentum,
	encumbered,
	sink,
	on_ramp,
	on_ice
};
enum class ColliderType : std::uint8_t { rectangle, circle };
enum class ColliderAttributes : std::uint8_t { fixed, soft, top_only, no_collision, no_map_collision, sturdy, crusher, custom_resolution, sticky, no_wallslide, soft_horizontal };
enum class ColliderTrait : std::uint8_t { circle, player, enemy, npc, secondary, block, particle, platform, pushable, chest, prop, breakable };

class ICollider : public Polymorphic, public Flaggable<ColliderFlags> {
  public:
	ICollider(sf::Vector2f dimensions);

	virtual void handle_collision(ICollider& other);
	virtual void update(automa::ServiceProvider& svc);
	virtual void handle_map_collision(world::Map& map);
	virtual void handle_map_collision(world::Tile const& tile);
	virtual void detect_map_collision(world::Map& map);
	virtual void handle_collision(Shape const& shape, bool soft);
	virtual void handle_shape_collision(Shape const& collider, bool soft = false, float force = 0.01f);
	virtual void handle_collider_collision(Collider const& collider, bool momentum = false);
	virtual void handle_collider_collision(CircleCollider& collider);
	virtual void render(sf::RenderWindow& win, sf::Vector2f cam);

	void load_properties(dj::Json const& in);

	void register_chunks(world::Map& map);
	void clear_chunks() { m_chunks.clear(); }
	void set_top_only() { m_attributes.set(ColliderAttributes::top_only); }
	void set_attribute(ColliderAttributes const to_set, bool on = true) { on ? m_attributes.set(to_set) : m_attributes.reset(to_set); }

	void set_trait(ColliderTrait const to_set, bool on = true) { on ? m_traits.set(to_set) : m_traits.reset(to_set); }
	void set_exclusion_target(ColliderTrait const to_set, bool on = true) { on ? m_exclusion_targets.set(to_set) : m_exclusion_targets.reset(to_set); }
	void set_resolution_exclusion_target(ColliderTrait const to_set, bool on = true) { on ? m_resolution_exclusion_targets.set(to_set) : m_resolution_exclusion_targets.reset(to_set); }
	void set_soft_target(ColliderTrait const to_set, bool on = true) { on ? m_soft_targets.set(to_set) : m_soft_targets.reset(to_set); }

	[[nodiscard]] bool should_exclude(ICollider const& other) const;
	[[nodiscard]] bool should_exclude_resolution_with(ICollider const& other) const;
	[[nodiscard]] bool should_softly_collide_with(ICollider const& other) const;
	[[nodiscard]] auto get_traits() const& -> util::BitFlags<ColliderTrait> { return m_traits; }

	std::vector<int> compute_chunks(world::Map& map);
	std::vector<int> get_chunks() const;
	[[nodiscard]] auto get_id() const -> std::uint64_t { return m_id; }

	[[nodiscard]] auto was_changed() const -> bool { return has_flag_set(ColliderFlags::changed); }
	[[nodiscard]] auto is_intangible() const -> bool { return has_flag_set(ColliderFlags::intangible); }
	[[nodiscard]] auto has_attribute(ColliderAttributes const test) const -> bool { return m_attributes.test(test); }
	[[nodiscard]] auto has_exclusion_target(ColliderTrait const test) const -> bool { return m_exclusion_targets.test(test); }
	[[nodiscard]] auto has_soft_target(ColliderTrait const test) const -> bool { return m_soft_targets.test(test); }
	[[nodiscard]] auto has_resolution_exclusion_target(ColliderTrait const test) const -> bool { return m_resolution_exclusion_targets.test(test); }
	[[nodiscard]] auto has_trait(ColliderTrait const test) const -> bool { return m_traits.test(test); }
	[[nodiscard]] auto is(ColliderType const test) const -> bool { return p_type == test; }
	[[nodiscard]] auto get_vicinity_rect() const -> sf::FloatRect { return p_vicinity.as_rect(); }
	[[nodiscard]] auto is_swimming() const -> bool { return has_flag_set(ColliderFlags::submerged) && !has_flag_set(ColliderFlags::sink); }

	components::PhysicsComponent physics{};
	PhysicsProperties p_physics_properties{};

	// debug
	std::vector<std::string> print_chunks();

  protected:
	shape::Shape p_vicinity;
	ColliderType p_type{};

	io::Logger p_logger{"Collider"};

  private:
	inline static std::uint64_t s_next_id{};
	std::uint64_t m_id{};
	Register<int> m_chunks;
	util::BitFlags<ColliderAttributes> m_attributes{};

	util::BitFlags<ColliderTrait> m_traits{};
	util::BitFlags<ColliderTrait> m_exclusion_targets{};
	util::BitFlags<ColliderTrait> m_resolution_exclusion_targets{};
	util::BitFlags<ColliderTrait> m_soft_targets{};
};

} // namespace fornani::shape
