
#include "fornani/weapon/Projectile.hpp"
#include <fornani/core/Debug.hpp>
#include "fornani/entities/player/Player.hpp"
#include "fornani/service/ServiceProvider.hpp"
#include "fornani/utils/Math.hpp"
#include "fornani/utils/Random.hpp"
#include "fornani/weapon/Weapon.hpp"
#include "fornani/world/Map.hpp"

static bool is_heading_toward(sf::Vector2f const& position, sf::Vector2f const& velocity, sf::Vector2f const& target) {
	sf::Vector2f to_target = target - position;
	float dot = velocity.x * to_target.x + velocity.y * to_target.y;
	return dot > 0.f;
}

namespace fornani::arms {

Projectile::Projectile(automa::ServiceProvider& svc, std::string_view label, int id, Weapon& weapon, bool enemy)
	: Animatable(svc, "projectile_" + std::string{label}), metadata{.id = id, .label = label.data()}, m_weapon(&weapon),
	  physical{.collider{enemy ? svc.data.enemy_weapon[label]["class_package"]["projectile"]["radius"].as<float>() : svc.data.weapon[label]["class_package"]["projectile"]["radius"].as<float>()}}, m_reflected{48} {

	auto const& in_weapon = enemy ? svc.data.enemy_weapon[label] : svc.data.weapon[label];
	auto const& in_data = in_weapon["class_package"]["projectile"];

	metadata.type = static_cast<ProjectileType>(in_data["type"].as<int>());
	Animatable::set_dimensions({in_data["dimensions"][0].as<int>(), in_data["dimensions"][1].as<int>()});
	Animatable::set_origin(sf::Vector2f{in_data["dimensions"][0].as<float>(), in_data["dimensions"][1].as<float>()} * 0.5f);
	Animatable::set_parameters(anim::Parameters{0, in_data["animation"]["num_frames"].as<int>(), in_data["animation"]["framerate"].as<int>(), -1});
	visual.num_sprites = in_data["animation"]["num_sprites"].as<int>();

	metadata.specifications.base_damage = in_data["attributes"]["base_damage"].as<float>();
	metadata.specifications.power = in_data["attributes"]["power"] ? in_data["attributes"]["power"].as<float>() : 1.f;
	metadata.specifications.speed = in_data["attributes"]["speed"].as<float>();
	metadata.specifications.speed_variance = in_data["attributes"]["speed_variance"].as<float>();
	metadata.specifications.max_hits = in_data["attributes"]["max_hits"].as<int>();
	metadata.specifications.speed += random::range_float(-metadata.specifications.speed_variance, metadata.specifications.speed_variance);
	metadata.specifications.variance = in_data["attributes"]["variance"].as<float>();
	metadata.specifications.stun_multiplier = in_data["attributes"]["stun_multiplier"].as<float>();
	metadata.specifications.knockback = in_data["attributes"]["knockback"].as<float>();
	metadata.specifications.acceleration_factor = in_data["attributes"]["acceleration_factor"].as<float>();
	metadata.specifications.dampen_factor = in_data["attributes"]["dampen_factor"].as<float>();
	metadata.specifications.dampen_variance = in_data["attributes"]["dampen_variance"].as<float>();
	metadata.specifications.gravity = in_data["attributes"]["gravity"].as<float>();
	metadata.specifications.elasticty = in_data["attributes"]["elasticity"].as<float>();
	metadata.specifications.spin = in_data["attributes"]["spin"].as<float>();
	metadata.specifications.spin_dampen = in_data["attributes"]["spin_dampen"].as<float>();

	if (in_data["attributes"]["persistent"].as_bool()) { metadata.attributes.set(ProjectileAttributes::persistent); }
	if (in_data["attributes"]["transcendent"].as_bool()) { metadata.attributes.set(ProjectileAttributes::transcendent); }
	if (in_data["attributes"]["constrained"].as_bool()) { metadata.attributes.set(ProjectileAttributes::constrained); }
	if (in_data["attributes"]["omnidirectional"].as_bool()) { metadata.attributes.set(ProjectileAttributes::omnidirectional); }
	if (in_data["attributes"]["explode_on_impact"].as_bool()) { metadata.attributes.set(ProjectileAttributes::explode_on_impact); }
	if (in_data["attributes"]["wander"].as_bool()) { metadata.attributes.set(ProjectileAttributes::wander); }
	if (in_data["attributes"]["reflect"].as_bool()) { metadata.attributes.set(ProjectileAttributes::reflect); }
	if (in_data["attributes"]["sprite_flip"].as_bool()) { metadata.attributes.set(ProjectileAttributes::sprite_flip); }
	if (in_data["attributes"]["sticky"].as_bool()) { metadata.attributes.set(ProjectileAttributes::sticky); }
	if (in_data["attributes"]["hitstun"].as_bool()) { metadata.attributes.set(ProjectileAttributes::hitstun); }
	if (in_weapon["gameplay"]["attributes"]["automatic"].as_bool()) { metadata.attributes.set(ProjectileAttributes::automatic); }

	if (in_data["explosion"]) {
		metadata.explosion = ExplosionAttributes{};
		metadata.explosion->tag = in_data["explosion"]["tag"].as_string();
		metadata.explosion->emitter = in_data["explosion"]["emitter"] ? in_data["explosion"]["emitter"].as_string() : metadata.explosion->tag;
		metadata.explosion->radius = in_data["explosion"]["radius"].as<float>();
		metadata.explosion->channel = in_data["explosion"]["channel"].as<int>();
		metadata.explosion->volatility = in_data["explosion"]["volatility"].as<int>();
		metadata.explosion->stun = in_data["explosion"]["stun"].as_bool();
	}
	if (in_data["impact"]) {
		metadata.impact.emplace(in_data["impact"]);
		metadata.attributes.set(ProjectileAttributes::impact);
	}
	if (auto const& i = in_data["boomerang"]) { m_boomerang.emplace(Boomerang{i["friction"].as<float>(), i["force"].as<float>()}); }
	if (auto const& s = in_data["sine"]) { m_sine.emplace(Sine{s["amplitude"].as<float>(), s["frequency"].as<float>()}); }

	visual.num_angles = in_data["animation"]["angles"].as<int>();
	visual.effect_type = in_data["visual"]["effect_type"].as<int>();
	for (auto const& he : in_data["visual"]["hit_emitters"].as_array()) { visual.hit_emitters.push_back(Emitter{he["tag"].as_string()}); }
	for (auto const& te : in_data["visual"]["travel_emitters"].as_array()) { visual.travel_emitters.push_back(Emitter{te["tag"].as_string(), util::Cooldown{te["frequency"].as<int>()}}); }

	audio.hit_tag = "hit_" + std::string{label};

	metadata.specifications.lifespan = in_data["attributes"]["lifespan"].as<int>();
	metadata.specifications.lifespan_variance = in_data["attributes"]["lifespan_variance"].as<int>();
	auto var = random::range(-metadata.specifications.lifespan_variance, metadata.specifications.lifespan_variance);
	lifetime = util::Cooldown{metadata.specifications.lifespan + var};
	damage_timer = util::Cooldown{in_data["attributes"]["damage_rate"].as<int>()};

	physical.collider.physics = components::PhysicsComponent({1.0f, 1.0f}, 1.0f);
	physical.collider.physics.elasticity = in_data["attributes"]["elasticity"].as<float>();
	physical.collider.physics.gravity = metadata.specifications.gravity;
	physical.collider.set_attribute(shape::ColliderAttributes::sticky, metadata.attributes.test(ProjectileAttributes::sticky));
	if (metadata.specifications.dampen_factor != 0.f) {
		auto var = random::range_float(-metadata.specifications.dampen_variance, metadata.specifications.dampen_variance);
		physical.collider.physics.set_global_friction(metadata.specifications.dampen_factor + var);
	}

	// circle
	if (metadata.attributes.test(ProjectileAttributes::circle)) { physical.sensor = components::CircleSensor(physical.collider.get_radius()); }

	variables.state.set(ProjectileState::initialized);
	cooldown.start(40);
	lifetime.start();
	seed(svc);
}

void Projectile::update(automa::ServiceProvider& svc, player::Player& player) {
	tick();
	cooldown.update();
	lifetime.update();
	m_reflected.update();
	damage_timer.update();
	variables.counter.update(svc.ticker.dt.count());

	if (variables.state.test(ProjectileState::destruction_initiated) && !metadata.attributes.test(ProjectileAttributes::constrained)) { destroy(true); }

	if (boomerang()) {
		physical.collider.physics.set_global_friction(m_boomerang->friction);
		physical.steering.target(physical.collider.physics, player.get_collider().get_center(), m_boomerang->force);
		physical.collider.physics.simple_update();
		variables.damage_multiplier = is_heading_toward(physical.collider.physics.position, physical.collider.physics.velocity, player.get_collider().get_center()) ? 2.f : 1.f;
	} else if (wander()) {
		physical.collider.physics.set_global_friction(0.998f);
		physical.steering.smooth_random_walk(physical.collider.physics, get_inverse_hv_from_vector(physical.collider.physics.velocity), 0.002f, 24.f);
		physical.collider.physics.simple_update();
	} else {
		auto& dir = get_direction().up_or_down() ? physical.collider.physics.acceleration.y : physical.collider.physics.acceleration.x;
		auto const sign = get_direction().up() || get_direction().left() ? -1.f : 1.f;
		if (auto const& a = metadata.specifications.acceleration_factor > constants::small_value) { dir = a * sign; }
	}

	if (is_sine()) {
		auto& axis = get_direction().up_or_down() ? physical.collider.physics.position.x : physical.collider.physics.position.y;
		auto& start = get_direction().up_or_down() ? variables.fired_point.x : variables.fired_point.y;
		axis = start - std::sin(variables.counter.get() * m_sine->frequency) * m_sine->amplitude;
	}
	if (persistent()) {
		if (variables.hits.get_count() > metadata.specifications.max_hits) { destroy(false); }
	}

	// animation
	static auto rotation = metadata.specifications.spin;
	static auto dampened = metadata.specifications.spin;
	rotation += metadata.specifications.spin;
	dampened *= metadata.specifications.spin_dampen;
	auto rotation_angle = metadata.specifications.spin > 0.f ? physical.collider.physics.velocity.rotatedBy(sf::radians(rotation + dampened)) : physical.collider.physics.velocity;
	if (visual.num_angles > 0 && !sprite_flip() && !is_stuck()) { visual.rotator.handle_rotation(get_sprite(), rotation_angle, visual.num_angles); }
	set_channel(visual.rotator.get_sprite_angle_index());
	if (visual.num_sprites > 1) { set_channel(visual.sprite_index); }
	if (physical.sensor) { physical.sensor->set_position(physical.collider.get_global_center()); }

	if (lifetime.is_complete()) {
		variables.state.set(ProjectileState::whiffed);
		destroy(false, true);
	}

	if (variables.state.test(arms::ProjectileState::destroyed)) { m_weapon->decrement_projectiles(); }
}

void Projectile::handle_impact(automa::ServiceProvider& svc, world::Map& map) {
	for (auto& p : map.active_projectiles) {
		if (&p == this) { continue; }
		if (p.get_team() == get_team()) { continue; }
		if (p.get_collider().is_very_near(get_collider())) {
			destroy(false);
			p.handle_successful_hit(svc, map);
			if (metadata.impact) {
				auto const& i = *metadata.impact;
				auto const pos = get_collider().get_global_center();
				map.spawn_effect(svc, i.effect, pos, {}, i.channel);
				map.spawn_emitter(svc, i.emitter, pos, {}, {4.f, 4.f}, colors::white, i.channel);
				if (i.result) {
					if (i.result->block_type) {
						auto const block_pos = pos - constants::f_cell_vec * 0.5f;
						if (i.result->block_type.value() == "brittle") { map.brittle_blocks.push_back(std::make_unique<world::BrittleBlock>(svc, map, block_pos, map.get_chunk_id_from_position(block_pos), true)); }
					}
				}
			}
		}
	}
}

void Projectile::handle_collision(automa::ServiceProvider& svc, world::Map& map) {
	for (auto& te : visual.travel_emitters) {
		if (te.frequency) {
			te.frequency->update();
			if (te.frequency->is_complete()) {
				te.frequency->start();
				map.spawn_emitter(svc, te.tag, physical.collider.get_global_center(), get_direction(), {4.f, 4.f}, colors::white, effect_type());
			}
		}
	}
	if (!is_stuck()) { physical.collider.update(svc); }
	if (transcendent()) { return; }
	if (is_impactable()) { handle_impact(svc, map); }
	if (reflect()) {
		physical.collider.handle_map_collision(map);
		if (physical.collider.collided() && !m_reflected.running()) {
			m_reflected.start();
			svc.soundboard.play_sound(audio.hit_tag, physical.collider.get_global_center());
		}
		physical.collider.physics.acceleration = {};
		if (metadata.attributes.test(ProjectileAttributes::explode_on_impact) && lifetime.is_almost_complete()) { on_explode(svc, map); }
		return;
	}
	if (sticky()) {
		physical.collider.handle_map_collision(map);
		if ((physical.collider.collided() || physical.collider.is_touching()) && !is_stuck()) {
			svc.soundboard.play_sound(audio.hit_tag, physical.collider.get_global_center());
			variables.state.set(ProjectileState::stuck);
		}
		return;
	}
	if (metadata.attributes.test(ProjectileAttributes::explode_on_impact)) {
		physical.collider.handle_map_collision(map);
		if (physical.collider.collided()) { on_explode(svc, map); }
		if (lifetime.is_almost_complete()) { on_explode(svc, map); }
		physical.collider.physics.acceleration = {};
		return;
	}
	if (map.check_cell_collision_circle(physical.collider, false) && lifetime.get() < lifetime.get_native_time() - 2) {
		if (!destroyed()) {
			auto spot = physical.direction.as_vector() * physical.collider.get_radius();
			if (omnidirectional()) {
				map.effects.push_back(entity::Effect(svc, "wall_hit", physical.collider.get_global_center(), {}, effect_type()));
			} else {
				map.effects.push_back(entity::Effect(svc, "bullet_hit", physical.collider.get_global_center() + spot, {}, effect_type()));
				if (physical.direction.up_or_down()) { map.effects.back().rotate(); }
			}
			trigger_hit_emitters(svc, map);
		}
		destroy(false);
	}
}

void Projectile::on_player_hit(automa::ServiceProvider& svc, world::Map& map, player::Player& player) {
	if (boomerang() && metadata.team == arms::Team::nani) {
		if (physical.collider.collides_with(player.get_collider().bounding_box) && cooldown.is_complete()) {
			destroy(false);
			svc.soundboard.flags.weapon.set(audio::Weapon::tomahawk_catch);
			m_weapon->receive();
			return;
		}
	}
	if (metadata.team == arms::Team::nani || is_stuck()) { return; }
	if (player.is_dead()) { return; }
	if (player.has_flag_set(player::PlayerFlags::dogfight)) { return; }
	if (physical.sensor) {
		if (physical.sensor.value().within_bounds(player.hurtbox)) { handle_player_hit(svc, map, player); }
		return;
	}
	if (player.is_intangible()) { return; }
	if (physical.collider.collides_with(player.hurtbox)) {
		handle_player_hit(svc, map, player);
		destroy(false);
	}
}

void Projectile::on_explode(automa::ServiceProvider& svc, world::Map& map) {
	if (!metadata.explosion) { return; }
	if (!has_attribute(arms::ProjectileAttributes::explode_on_impact)) { return; }
	map.spawn_explosion(svc, metadata.explosion->tag, metadata.explosion->emitter, get_team(), get_position(), metadata.explosion->radius, metadata.explosion->channel, metadata.explosion->volatility, metadata.explosion->stun);
	destroy(false);
}

void Projectile::handle_successful_hit(automa::ServiceProvider& svc, world::Map& map) {
	if (has_attribute(arms::ProjectileAttributes::explode_on_impact)) {
		on_explode(svc, map);
		return;
	}
	if (!destruction_initiated()) {
		map.spawn_effect(svc, "hit_flash", get_collider().get_global_center());
		svc.soundboard.play_sound("projectile_hit", get_collider().get_global_center());
		trigger_hit_emitters(svc, map);
	}
	destroy(false);
}

void Projectile::handle_hard_hit(automa::ServiceProvider& svc, world::Map& map) {
	if (has_attribute(arms::ProjectileAttributes::explode_on_impact)) {
		on_explode(svc, map);
		return;
	}
	if (!destruction_initiated()) {
		map.spawn_effect(svc, "inv_hit", get_collider().get_global_center(), {}, effect_type());
		svc.soundboard.play_sound("hard_hit", get_collider().get_global_center());
		trigger_hit_emitters(svc, map);
	}
	destroy(false);
}

void Projectile::render(automa::ServiceProvider& svc, player::Player& player, sf::RenderWindow& win, sf::Vector2f cam) {

	Animatable::set_position(physical.collider.get_global_center() - cam);
	if (!lifetime.just_started()) {
		win.draw(*this);
		++debug::draw_calls;
	}

	// proj bounding box for debug
	if (debug::is_greyblock()) {
		if (physical.sensor) { physical.sensor.value().render(win, cam); }
		physical.collider.render(win, cam);
		sf::RectangleShape box{{2.f, 2.f}};
		box.setOrigin({1.f, 1.f});
		box.setFillColor(colors::bright_orange);
		box.setPosition(physical.collider.get_global_center() - cam);
		win.draw(box);
	}
}

void Projectile::destroy(bool completely, bool whiffed) {
	if (!whiffed) { variables.state.set(ProjectileState::contact); }
	variables.state.set(ProjectileState::destroyed);
	m_weapon->receive();
}

void Projectile::seed(automa::ServiceProvider& svc, sf::Vector2f target, float speed_multiplier, float damage_multiplier) {
	float var = random::range_float(-metadata.specifications.variance, metadata.specifications.variance);
	if (visual.num_sprites > 1) { visual.sprite_index = random::range(0, visual.num_sprites - 1); }
	metadata.specifications.speed *= speed_multiplier;
	variables.damage_multiplier *= damage_multiplier;
	if (omnidirectional()) {
		physical.collider.physics.velocity = util::unit(target) * metadata.specifications.speed;
		return;
	}
	switch (physical.direction.get()) {
	case UDLR::left: physical.collider.physics.velocity = {-metadata.specifications.speed, var}; break;
	case UDLR::right: physical.collider.physics.velocity = {metadata.specifications.speed, var}; break;
	case UDLR::up: physical.collider.physics.velocity = {var, -metadata.specifications.speed}; break;
	case UDLR::down: physical.collider.physics.velocity = {var, metadata.specifications.speed}; break;
	default: break;
	}
	if (sprite_flip()) {
		auto scale = physical.direction.left_or_right() ? sf::Vector2f{1.f, -1.f} : sf::Vector2f{-1.f, 1.f};
		if (random::percent_chance(50)) { set_scale(scale * constants::f_scale_factor); }
	}
}

void Projectile::set_position(sf::Vector2f pos) {
	physical.collider.physics.position = pos;
	variables.fired_point = pos;
}

void Projectile::set_team(Team to_team) { metadata.team = to_team; }

void Projectile::set_firing_direction(CardinalDirection to_direction) { physical.direction = to_direction; }

void Projectile::poof() { variables.state.set(arms::ProjectileState::poof); }

void Projectile::damage_over_time() {
	if (damage_timer.is_complete()) { damage_timer.start(); }
}

void Projectile::bounce_off_surface(sf::Vector2i direction) {
	return;
	if (std::abs(direction.x) > 0) {
		physical.collider.physics.acceleration.x *= -1.f * metadata.specifications.elasticty;
		physical.collider.physics.velocity.x *= -1.f * metadata.specifications.elasticty;
	}
	if (std::abs(direction.y) > 0) {
		physical.collider.physics.acceleration.y *= -1.f * metadata.specifications.elasticty;
		physical.collider.physics.velocity.y *= -1.f * metadata.specifications.elasticty;
	}
}

void Projectile::set_direction(CardinalDirection to) {
	auto rot = get_rotation_from_directions(physical.direction, to);
	auto const angle = sf::radians(rot);

	physical.collider.physics.velocity = physical.collider.physics.velocity.rotatedBy(angle);
	physical.collider.physics.acceleration = physical.collider.physics.acceleration.rotatedBy(angle);
	set_firing_direction(to);
}

void Projectile::handle_player_hit(automa::ServiceProvider& svc, world::Map& map, player::Player& player) {
	if (player.is_intangible()) { return; }
	if (metadata.attributes.test(ProjectileAttributes::explode_on_impact)) {
		on_explode(svc, map);
		player.hurt(metadata.specifications.base_damage);
	} else if (metadata.specifications.stun_multiplier > constants::small_value) {
		player.stun(metadata.specifications.stun_multiplier);
	} else {
		player.hurt(metadata.specifications.base_damage);
	}
}

void Projectile::trigger_hit_emitters(automa::ServiceProvider& svc, world::Map& map) {
	for (auto const& he : visual.hit_emitters) {
		auto to_dir = get_direction();
		to_dir.flip();
		map.spawn_emitter(svc, he.tag, physical.collider.get_global_center(), to_dir, {4.f, 4.f}, colors::white, effect_type());
	}
}

ImpactAttributes::ImpactAttributes(dj::Json const& in) {
	effect = in["effect"].as_string();
	emitter = in["emitter"].as_string();
	channel = in["channel"].as<int>();
	if (in["result"]) {
		result.emplace();
		if (in["result"]["block"]) { result->block_type = in["result"]["block"].as_string(); }
		if (in["result"]["enemy"]) { result->enemy_spawn = in["result"]["enemy"].as<int>(); }
	}
}

} // namespace fornani::arms
