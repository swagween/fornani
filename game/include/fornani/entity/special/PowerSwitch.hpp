
#pragma once

#include <fornani/entities/animation/StateMachine.hpp>
#include <fornani/entities/packages/Health.hpp>
#include <fornani/entity/SpecialBlock.hpp>
#include <fornani/utils/BitFlags.hpp>
#include <fornani/utils/Shaker.hpp>
#include <fornani/utils/StateFunction.hpp>
#define POWER_SWITCH_BIND(f) std::bind(&PowerSwitch::f, this)

namespace fornani {

enum class PowerSwitchState { off, transitioning, on };
enum class PowerSwitchFlags { switched };
enum class PowerSwitchAttributes { unlit };

class PowerSwitch : public SpecialBlock, public StateMachine<PowerSwitchState> {
  public:
	PowerSwitch(automa::ServiceProvider& svc, dj::Json const& in);
	PowerSwitch(automa::ServiceProvider& svc, world::Map& map, dj::Json const& in);
	PowerSwitch(automa::ServiceProvider& svc, sf::Vector2u dimensions, int id, std::string_view label, util::BitFlags<SpecialBlockAttributes> attributes = {});
	void expose() override;
	void on_hit(automa::ServiceProvider& svc, world::Map& map, arms::Projectile& proj) override;
	[[nodiscard]] auto get_type() const -> std::string_view override { return "power_switch"; }
	[[nodiscard]] auto is_unlit() const -> bool { return m_attributes.test(PowerSwitchAttributes::unlit); }

	void serialize(dj::Json& out) override;
	void unserialize(dj::Json const& in) override;
	void update(automa::ServiceProvider& svc, world::Map& map, SceneContext& context, player::Player& player) override;
	void render(sf::RenderWindow& win, sf::Vector2f cam, float size) override;
	void render(sf::RenderTexture& tex, sf::Vector2f cam);

  private:
	fsm::StateFunction update_off();
	fsm::StateFunction update_transitioning();
	fsm::StateFunction update_on();
	bool change_state(PowerSwitchState next, anim::Parameters params);

  private:
	fsm::StateFunction state_function = std::bind(&PowerSwitch::update_off, this);
	util::BitFlags<PowerSwitchAttributes> m_attributes{};
	util::BitFlags<PowerSwitchFlags> m_flags{};
	sf::Vector2i m_dimensions{18, 32};
	sf::Vector2f m_offset{0.f, 0.f};
	Health m_health{68.f};
	Shaker m_shaker{{}};

	world::Map* m_map;
};

} // namespace fornani
