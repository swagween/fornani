
#include <fornani/entities/enemy/catalog/Wraith.hpp>
#include <fornani/entities/player/Player.hpp>
#include <fornani/service/ServiceProvider.hpp>
#include <fornani/utils/Random.hpp>
#include <fornani/world/Map.hpp>

namespace fornani::enemy {

constexpr auto wraith_framerate = 30;

Wraith::Wraith(automa::ServiceProvider& svc, world::Map& map, int variant) : Enemy(svc, map, "wraith"), m_services{&svc}, m_toss_time{1000}, m_switch_sides{2400}, m_hidden{500} {
	p_animatable.set_animations({{"idle", {4, 4, wraith_framerate * 2, -1}},
								 {"turn", {8, 3, wraith_framerate * 2, 0}},
								 {"toss", {13, 4, wraith_framerate * 2, 0}},
								 {"appear", {0, 4, wraith_framerate, 0}},
								 {"disappear", {17, 4, wraith_framerate, 0}},
								 {"giggle", {11, 2, wraith_framerate, 3}}});
	p_animatable.animation.set_params(get_params("idle"));
	p_state.actual = WraithState::idle;

	flags.general.reset(GeneralFlags::gravity);
	get_collider().set_flag(shape::ColliderFlags::simple);

	m_variant = static_cast<WraithVariant>(variant);
	m_shards = entity::WeaponPackage{svc, "ice_shard"};
	m_shards->get().set_team(arms::Team::guardian);

	get_collider().physics.set_friction_componentwise({0.96f, 0.96f});

	m_toss_time.randomize();
}

void Wraith::update(automa::ServiceProvider& svc, world::Map& map, player::Player& player) {

	Enemy::update(svc, map, player);
	face_player(player);
	flags.state.set(StateFlags::vulnerable);
	m_toss_time.update();
	m_switch_sides.update();
	m_hidden.update();
	if (m_switch_sides.is_complete()) { m_switch_sides.start(); }

	if (m_shards) { m_shards->update(svc, map, *this); }

	if (is_alert()) {
		auto side = m_switch_sides.halfway() ? -1.f : 1.f;
		m_steering.seek(Enemy::get_collider().physics, player.get_collider().get_center() + sf::Vector2f{150.f * side, -140.f - 80.f * std::sin(3.f * svc.ticker.total_seconds_passed.count())}, 0.00006f);
		if (m_shards) {
			if (m_toss_time.is_complete()) { request(WraithState::toss); }
		}
	}

	// shoot
	if (has_flag_set(WraithFlags::toss) && !health.is_dead()) {
		auto const bp = sf::Vector2f{directions.actual.as_float() * 10.f, 24.f};
		auto const origin = get_collider().get_center() + bp;
		auto const target = player.get_collider().get_center() - get_collider().get_center() + bp;

		constexpr auto theta = sf::degrees(15.f);

		m_shards->get().set_barrel_point(origin);

		for (auto const angle : {-theta, sf::degrees(0.f), theta}) {
			auto const direction = target.rotatedBy(angle);
			m_shards->get().shoot(svc, map, direction);
		}

		m_toss_time.start();
		set_flag(WraithFlags::toss, false);
	}

	if (directions.actual.lnr != directions.desired.lnr) { request(WraithState::turn); }

	m_hidden.running() ? flags.state.set(StateFlags::invisible) : flags.state.reset(StateFlags::invisible);

	state_function = state_function();
}

void Wraith::render(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam) {
	Enemy::render(svc, win, cam);
	if (health.is_dead()) { return; }
}

fsm::StateFunction Wraith::update_idle() {
	p_state.actual = WraithState::idle;
	if (change_state(WraithState::turn, get_params("turn"))) { return WRAITH_BIND(update_turn); }
	if (change_state(WraithState::toss, get_params("toss"))) { return WRAITH_BIND(update_toss); }
	return WRAITH_BIND(update_idle);
}

fsm::StateFunction Wraith::update_toss() {
	p_state.actual = WraithState::toss;
	if (p_animatable.frame_action(2)) { set_flag(WraithFlags::toss); }
	if (p_animatable.animation.is_complete()) {
		m_toss_time.start(m_toss_time.get_native_time() + random::range(-100, 100));
		request(WraithState::giggle);
		if (change_state(WraithState::giggle, get_params("giggle"))) { return WRAITH_BIND(update_giggle); }
	}
	return WRAITH_BIND(update_toss);
}

fsm::StateFunction Wraith::update_turn() {
	p_state.actual = WraithState::turn;
	if (p_animatable.animation.complete()) {
		request_flip();
		request(WraithState::idle);
		if (change_state(WraithState::idle, get_params("idle"))) { return WRAITH_BIND(update_idle); }
	}
	return WRAITH_BIND(update_turn);
}

fsm::StateFunction Wraith::update_appear() {
	p_state.actual = WraithState::appear;
	p_animatable.animation.linger_on_frame(0, flags.state.test(StateFlags::invisible));
	if (p_animatable.animation.complete()) {
		request(WraithState::idle);
		if (change_state(WraithState::idle, get_params("idle"))) { return WRAITH_BIND(update_idle); }
	}
	return WRAITH_BIND(update_appear);
}

fsm::StateFunction Wraith::update_disappear() {
	p_state.actual = WraithState::disappear;
	if (p_animatable.animation.complete()) {
		m_hidden.start();
		teleport();
		flags.state.set(StateFlags::invisible);
		request(WraithState::appear);
		if (change_state(WraithState::appear, get_params("appear"))) { return WRAITH_BIND(update_appear); }
	}
	return WRAITH_BIND(update_disappear);
}

fsm::StateFunction Wraith::update_giggle() {
	p_state.actual = WraithState::giggle;
	if (p_animatable.animation.complete()) {
		request(WraithState::disappear);
		if (change_state(WraithState::disappear, get_params("disappear"))) { return WRAITH_BIND(update_disappear); }
	}
	return WRAITH_BIND(update_giggle);
}

bool Wraith::change_state(WraithState next, anim::Parameters params) {
	if (p_state.desired == next) {
		p_animatable.animation.set_params(params);
		return true;
	}
	return false;
}

void Wraith::teleport() { get_collider().set_position(get_collider().get_position() + random::vector_float(-300.f, 300.f)); }

} // namespace fornani::enemy
