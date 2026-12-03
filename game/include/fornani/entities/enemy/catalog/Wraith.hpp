
#pragma once

#include <fornani/entities/enemy/Enemy.hpp>
#include <fornani/entities/packages/Caution.hpp>
#include <fornani/entities/packages/WeaponPackage.hpp>
#include <fornani/utils/Flaggable.hpp>

#define WRAITH_BIND(f) std::bind(&Wraith::f, this)

namespace fornani::enemy {

enum class WraithState : std::uint8_t { idle, turn, toss, appear, disappear, giggle };
enum class WraithVariant : std::uint8_t { grenade };
enum class WraithFlags : std::uint8_t { toss, disappear };

class Wraith final : public Enemy, public StateMachine<WraithState>, public Flaggable<WraithFlags> {
  public:
	Wraith(automa::ServiceProvider& svc, world::Map& map, int variant);
	void update(automa::ServiceProvider& svc, world::Map& map, player::Player& player) override;
	void render(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam) override;

	void debug();

	fsm::StateFunction state_function = std::bind(&Wraith::update_idle, this);
	fsm::StateFunction update_idle();
	fsm::StateFunction update_turn();
	fsm::StateFunction update_toss();
	fsm::StateFunction update_appear();
	fsm::StateFunction update_disappear();
	fsm::StateFunction update_giggle();

  private:
	bool change_state(WraithState next, anim::Parameters params);
	void teleport();

  private:
	WraithVariant m_variant{};

	components::SteeringBehavior m_steering{};
	util::Cooldown m_toss_time;
	util::Cooldown m_switch_sides;
	util::Cooldown m_hidden;
	std::optional<entity::WeaponPackage> m_shards{};

	automa::ServiceProvider* m_services;
};

} // namespace fornani::enemy
