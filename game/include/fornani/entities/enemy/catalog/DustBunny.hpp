
#pragma once

#include <fornani/entities/enemy/Enemy.hpp>
#include <fornani/entities/packages/Caution.hpp>

#define DUST_BUNNY_BIND(f) std::bind(&DustBunny::f, this)

namespace fornani::enemy {

enum class DustBunnyState : std::uint8_t { idle, blink, jump, turn, roll };

class DustBunny final : public Enemy, public StateMachine<DustBunnyState> {
  public:
	DustBunny(automa::ServiceProvider& svc, world::Map& map, int variant);
	void update(automa::ServiceProvider& svc, world::Map& map, player::Player& player) override;
	void render(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam) override;

	void debug();

	fsm::StateFunction state_function = std::bind(&DustBunny::update_idle, this);
	fsm::StateFunction update_idle();
	fsm::StateFunction update_blink();
	fsm::StateFunction update_jump();
	fsm::StateFunction update_turn();
	fsm::StateFunction update_roll();

  private:
	util::Cooldown m_jump;
	util::Cooldown m_tick;
	util::Cooldown m_start;
	util::Cooldown m_roll;

	entity::Caution m_caution{};

	bool change_state(DustBunnyState next, anim::Parameters params);

	automa::ServiceProvider* m_services;
};

} // namespace fornani::enemy
