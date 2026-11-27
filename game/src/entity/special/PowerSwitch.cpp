
#include <fornani/core/Debug.hpp>
#include <fornani/entities/player/Player.hpp>
#include <fornani/entity/SpecialBlock.hpp>
#include <fornani/entity/special/PowerSwitch.hpp>
#include <fornani/service/ServiceProvider.hpp>
#include <fornani/world/Map.hpp>

namespace fornani {

PowerSwitch::PowerSwitch(automa::ServiceProvider& svc, dj::Json const& in) : SpecialBlock(svc, in) {
	unserialize(in);
	p_animatable.set_texture_rect(sf::IntRect{{}, m_dimensions});
}

PowerSwitch::PowerSwitch(automa::ServiceProvider& svc, world::Map& map, dj::Json const& in) : SpecialBlock(svc, map, in), m_map{&map} {
	unserialize(in);
	p_animatable.set_animations({{"off", {0, 1, 30, -1}}, {"transitioning", {1, 1, 30, 0}}, {"on", {2, 1, 30, -1}}});
	auto const state = map.is_warmed_up() ? "on" : "off";
	p_animatable.set_animation(state);
	state_function = map.is_warmed_up() ? fsm::StateFunction{[this] { return update_on(); }} : fsm::StateFunction{[this] { return update_off(); }};

	p_animatable.set_texture(svc.assets.get_texture("power_switch"));
	p_animatable.set_texture_rect(sf::IntRect{{}, m_dimensions});
	p_animatable.center();
	if (!has_collider()) { return; }
	get_collider().set_position(get_world_position());
	get_collider().set_trait(shape::ColliderTrait::block);
	get_collider().set_attribute(shape::ColliderAttributes::fixed);
	get_collider().set_attribute(shape::ColliderAttributes::no_collision);
	m_shaker.set_point(get_collider().physics.position);
}

PowerSwitch::PowerSwitch(automa::ServiceProvider& svc, sf::Vector2u dimensions, int id, std::string_view label, util::BitFlags<SpecialBlockAttributes> attributes) : SpecialBlock{svc, dimensions, id, label, attributes} {
	p_animatable.set_texture_rect(sf::IntRect{{}, m_dimensions});
}

void PowerSwitch::expose() {}

void PowerSwitch::on_hit(automa::ServiceProvider& svc, world::Map& map, arms::Projectile& proj) {
	if (!has_collider()) { return; }
	if (ignore_updates()) { return; }
	if (proj.transcendent()) { return; }
	if (proj.reflect() && is_state(PowerSwitchState::transitioning)) {
		proj.get_collider().handle_collision(get_collider().bounding_box);
		return;
	}
	if (proj.get_collider().collides_with(get_collider().bounding_box)) {
		if (!is_state(PowerSwitchState::transitioning)) {
			proj.handle_successful_hit(svc, map);
			m_health.inflict(proj.get_damage());
			m_shaker.shake();
			svc.soundboard.play_sound("breakable_hit");
			if (m_health.is_dead()) {
				svc.soundboard.play_sound("clean_impact");
				map.spawn_frame_effect(svc, "triangle_flash", get_collider().get_center());
				svc.ticker.freeze_frame(0.8f);
				svc.camera_controller.shake(6, 0.3f, 800);
			}
		} else {
			proj.handle_hard_hit(svc, map);
		}
	}
}

void PowerSwitch::serialize(dj::Json& out) { SpecialBlock::serialize(out); }

void PowerSwitch::unserialize(dj::Json const& in) { SpecialBlock::unserialize(in); }

void PowerSwitch::update(automa::ServiceProvider& svc, world::Map& map, SceneContext& context, player::Player& player) {
	SpecialBlock::update(svc, map, context, player);
	if (m_health.is_dead()) { request(PowerSwitchState::transitioning); }
	state_function = state_function();
	if (m_flags.consume(PowerSwitchFlags::switched)) { svc.soundboard.play_sound("power_switch"); }
	if (!has_collider()) { return; }

	m_shaker.tick(get_collider().physics.position);
}

void PowerSwitch::render(sf::RenderWindow& win, sf::Vector2f cam, float size) {
	// debug();
	if (ignore_updates()) { return; }
	highlighted ? drawbox.setFillColor(sf::Color{60, 255, 120, 180}) : drawbox.setFillColor(sf::Color{60, 255, 120, 80});
	SpecialBlock::render(win, cam, size);
	if (m_editor) { return; }
	if (has_collider()) { p_animatable.set_position(get_collider().get_center() - cam + m_offset); }
	win.draw(p_animatable);
	// get_collider().render(win, cam);
}

void PowerSwitch::render(sf::RenderTexture& tex, sf::Vector2f cam) {
	// debug();
	if (ignore_updates()) { return; }
	p_animatable.set_scale(constants::f_scale_vec);
	p_animatable.set_position(get_collider().get_center() + m_offset);
	tex.draw(p_animatable);
	++debug::draw_calls;
}

fsm::StateFunction PowerSwitch::update_off() {
	p_state.actual = PowerSwitchState::off;
	p_state.previous = PowerSwitchState::off;
	if (change_state(PowerSwitchState::transitioning, p_animatable.get_params("transitioning"))) {
		if (m_map != nullptr) { m_map->set_warmed_up(); }
		return POWER_SWITCH_BIND(update_transitioning);
	}
	return POWER_SWITCH_BIND(update_off);
}

fsm::StateFunction PowerSwitch::update_transitioning() {
	p_state.actual = PowerSwitchState::transitioning;
	if (p_animatable.animation.is_complete()) {
		auto const next = p_state.previous == PowerSwitchState::on ? PowerSwitchState::off : PowerSwitchState::on;
		request(next);
		m_health.refill();
		m_flags.set(PowerSwitchFlags::switched);
		if (change_state(PowerSwitchState::on, p_animatable.get_params("on"))) { return POWER_SWITCH_BIND(update_on); }
		if (change_state(PowerSwitchState::off, p_animatable.get_params("off"))) { return POWER_SWITCH_BIND(update_off); }
	}
	return POWER_SWITCH_BIND(update_transitioning);
}

fsm::StateFunction PowerSwitch::update_on() {
	p_state.actual = PowerSwitchState::on;
	p_state.previous = PowerSwitchState::on;
	if (change_state(PowerSwitchState::transitioning, p_animatable.get_params("transitioning"))) {
		if (m_map != nullptr) { m_map->set_warmed_up(false); }
		return POWER_SWITCH_BIND(update_transitioning);
	}
	return POWER_SWITCH_BIND(update_on);
}

bool PowerSwitch::change_state(PowerSwitchState next, anim::Parameters params) {
	if (p_state.desired == next) {
		p_animatable.animation.set_params(params);
		return true;
	}
	return false;
}

} // namespace fornani
