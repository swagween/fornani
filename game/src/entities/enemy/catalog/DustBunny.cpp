
#include <fornani/entities/enemy/catalog/DustBunny.hpp>
#include <fornani/entities/player/Player.hpp>
#include <fornani/service/ServiceProvider.hpp>
#include <fornani/utils/Random.hpp>
#include <fornani/world/Map.hpp>

namespace fornani::enemy {

constexpr auto dust_bunny_framerate = 10;

DustBunny::DustBunny(automa::ServiceProvider& svc, world::Map& map, int variant) : Enemy(svc, map, "dust_bunny"), m_services{&svc}, m_jump{8}, m_tick{120}, m_start{80}, m_roll{200} {
	p_animatable.set_animations({{"idle", {0, 1, dust_bunny_framerate * 2, -1}},
								 {"blink", {1, 2, dust_bunny_framerate * 2, 0}},
								 {"jump", {3, 2, dust_bunny_framerate * 2, 0}},
								 {"turn", {5, 1, dust_bunny_framerate * 2, 0}},
								 {"roll", {5, 2, dust_bunny_framerate * 2, 4}}});
	p_animatable.animation.set_params(get_params("idle"));
	flags.state.set(StateFlags::no_shake);
	flags.general.set(GeneralFlags::hurt_on_contact);
	auto random_start = random::range(0, m_tick.get_native_time());
	m_tick.start(random_start);

	get_collider().physics.set_friction_componentwise({0.98f, 0.99f});
	m_start.start();
}

void DustBunny::update(automa::ServiceProvider& svc, world::Map& map, player::Player& player) {
	Enemy::update(svc, map, player);
	face_player(player);
	flags.state.set(StateFlags::vulnerable);

	get_collider().set_attribute(shape::ColliderAttributes::no_map_collision, !m_start.is_complete());

	m_start.update();
	m_jump.update();
	m_tick.update();
	m_roll.update();
	if (m_tick.is_complete()) { m_tick.start(); }

	if (m_tick.is_almost_complete()) {
		if (random::percent_chance(20)) { request(DustBunnyState::jump); }
	}

	// caution
	auto incoming_projectile = m_caution.projectile_detected(map, physical.alert_range, arms::Team::skycorps);
	if (incoming_projectile.lnr != LNR::neutral) {
		if (incoming_projectile.lnr != directions.actual.lnr && get_collider().grounded()) { request(DustBunnyState::jump); }
	}

	if (m_roll.is_complete() && get_collider().grounded()) { request(DustBunnyState::roll); }

	if (directions.actual.lnr != directions.desired.lnr) { request(DustBunnyState::turn); }

	state_function = state_function();
}

void DustBunny::render(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam) { Enemy::render(svc, win, cam); }

fsm::StateFunction DustBunny::update_idle() {
	p_state.actual = DustBunnyState::idle;
	if (change_state(DustBunnyState::turn, get_params("turn"))) { return DUST_BUNNY_BIND(update_turn); }
	if (change_state(DustBunnyState::blink, get_params("blink"))) { return DUST_BUNNY_BIND(update_blink); }
	if (change_state(DustBunnyState::jump, get_params("jump")) && get_collider().grounded()) { return DUST_BUNNY_BIND(update_jump); }
	if (change_state(DustBunnyState::roll, get_params("roll"))) { return DUST_BUNNY_BIND(update_roll); }
	return DUST_BUNNY_BIND(update_idle);
}

fsm::StateFunction DustBunny::update_blink() {
	p_state.actual = DustBunnyState::blink;
	if (p_animatable.animation.is_complete()) {
		if (change_state(DustBunnyState::jump, get_params("jump")) && get_collider().grounded()) { return DUST_BUNNY_BIND(update_jump); }
		if (change_state(DustBunnyState::turn, get_params("turn"))) { return DUST_BUNNY_BIND(update_turn); }
		if (change_state(DustBunnyState::roll, get_params("roll"))) { return DUST_BUNNY_BIND(update_roll); }
		request(DustBunnyState::idle);
		if (change_state(DustBunnyState::idle, get_params("idle"))) { return DUST_BUNNY_BIND(update_idle); }
	}
	return DUST_BUNNY_BIND(update_blink);
}

fsm::StateFunction DustBunny::update_jump() {
	p_state.actual = DustBunnyState::jump;
	if (p_animatable.animation.just_started()) { m_jump.start(); }
	if (m_jump.running()) { get_collider().physics.acceleration.y = -18.f; }
	get_collider().physics.acceleration.x = directions.actual.as_float() * 0.8f;
	if (p_animatable.animation.is_complete()) {
		request(DustBunnyState::idle);
		if (change_state(DustBunnyState::idle, get_params("idle"))) { return DUST_BUNNY_BIND(update_idle); }
	}
	return DUST_BUNNY_BIND(update_jump);
}

fsm::StateFunction DustBunny::update_turn() {
	p_state.actual = DustBunnyState::turn;
	if (p_animatable.animation.complete()) {
		request_flip();
		if (change_state(DustBunnyState::jump, get_params("jump")) && get_collider().grounded()) { return DUST_BUNNY_BIND(update_jump); }
		if (change_state(DustBunnyState::roll, get_params("roll"))) { return DUST_BUNNY_BIND(update_roll); }
		request(DustBunnyState::idle);
		if (change_state(DustBunnyState::idle, get_params("idle"))) { return DUST_BUNNY_BIND(update_idle); }
	}
	return DUST_BUNNY_BIND(update_turn);
}

fsm::StateFunction DustBunny::update_roll() {
	p_state.actual = DustBunnyState::roll;
	get_collider().physics.acceleration.x = directions.actual.as_float() * 0.8f;
	if (p_animatable.animation.is_complete()) {
		m_roll.start();
		if (change_state(DustBunnyState::jump, get_params("jump")) && get_collider().grounded()) { return DUST_BUNNY_BIND(update_jump); }
		if (change_state(DustBunnyState::turn, get_params("turn"))) { return DUST_BUNNY_BIND(update_turn); }
		request(DustBunnyState::idle);
		if (change_state(DustBunnyState::idle, get_params("idle"))) { return DUST_BUNNY_BIND(update_idle); }
	}
	return DUST_BUNNY_BIND(update_roll);
}

bool DustBunny::change_state(DustBunnyState next, anim::Parameters params) {
	if (p_state.desired == next) {
		p_animatable.animation.set_params(params);
		return true;
	}
	return false;
}

} // namespace fornani::enemy
