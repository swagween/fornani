
#include "fornani/entities/enemy/Enemy.hpp"
#include <imgui.h>
#include <fornani/core/Debug.hpp>
#include <fornani/entities/enemy/EnemyRegistry.hpp>
#include <fornani/world/Map.hpp>
#include <algorithm>
#include "fornani/entities/player/Player.hpp"
#include "fornani/service/ServiceProvider.hpp"
#include "fornani/utils/Random.hpp"

namespace fornani::enemy {

Enemy::Enemy(automa::ServiceProvider& svc, world::Map& map, std::string_view label, bool spawned, int variant, sf::Vector2<int> start_direction)
	: Mobile(svc, map, "enemy_" + std::string{label}, sf::Vector2i{svc.data.enemy[label]["physical"]["sprite_dimensions"][0].as<int>(), svc.data.enemy[label]["physical"]["sprite_dimensions"][1].as<int>()}), metadata{.variant{variant}},
	  label(label), health_indicator{svc}, hurt_effect{128}, hurt_flash_effect{16}, m_freeze{12}, m_health_bar{svc, colors::mythic_green}, health{svc.data.enemy[label]["attributes"]["base_hp"].as<float>()}, m_weakness{160}, m_crush{6} {

	get_collider().set_trait(shape::ColliderTrait::enemy);
	if (spawned) { flags.general.set(GeneralFlags::spawned); }
	directions.actual = Direction{start_direction};
	directions.desired = Direction{start_direction};

	auto const& in_data = svc.data.enemy[label];
	auto const& in_metadata = in_data["metadata"];
	auto const& in_physical = in_data["physical"];
	auto const& in_attributes = in_data["attributes"];
	auto const& in_visual = in_data["visual"];
	auto const& in_audio = in_data["audio"];
	auto const& in_animation = in_data["animation"];
	auto const& in_general = in_data["general"];
	auto const& in_treasure = in_data["treasure"];

	auto dimensions = sf::Vector2f{in_physical["dimensions"][0].as<float>(), in_physical["dimensions"][1].as<float>()};

	get_collider().set_dimensions(dimensions);
	get_collider().physics.set_global_friction(in_physical["friction"].as<float>());
	get_collider().flags.general.set(shape::General::complex);
	get_collider().clear_chunks();
	attributes.gravity = in_physical["gravity"].as<float>();

	m_native_offset = sf::Vector2f{in_physical["offset"][0].as<float>(), in_physical["offset"][1].as<float>()};

	metadata.id = in_metadata["id"].as<int>();

	physical.alert_range.set_dimensions({in_physical["alert_range"][0].as<float>(), in_physical["alert_range"][1].as<float>()});
	physical.hostile_range.set_dimensions({in_physical["hostile_range"][0].as<float>(), in_physical["hostile_range"][1].as<float>()});
	physical.home_detector.set_dimensions({in_physical["home_detector"][0].as<float>(), in_physical["home_detector"][1].as<float>()});

	attributes.base_damage = in_attributes["base_damage"].as<float>();
	attributes.base_hp = in_attributes["base_hp"].as<float>();
	attributes.loot_multiplier = in_attributes["loot_multiplier"].as<float>();
	attributes.speed = in_attributes["speed"].as<float>();
	attributes.drop_range.x = in_attributes["drop_range"][0].as<int>();
	attributes.drop_range.y = in_attributes["drop_range"][1].as<int>();
	attributes.rare_drop_id = in_attributes["rare_drop_id"].as<int>();
	attributes.respawn_distance = in_attributes["respawn_distance"].as<int>();
	attributes.team = static_cast<arms::Team>(in_attributes["team"].as<int>());
	if (in_attributes["permadeath"].as_bool()) { flags.general.set(GeneralFlags::permadeath); };
	if (in_attributes["size"]) { attributes.size = static_cast<EnemySize>(in_attributes["size"].as<int>()); }
	if (in_attributes["damage_tolerance"]) { attributes.damage_tolerance = in_attributes["damage_tolerance"].as<float>(); }

	visual.effect_size = in_visual["effect_size"].as<int>();
	visual.effect_type = in_visual["effect_type"].as<int>();

	anim::Parameters params{};
	params.duration = in_animation["duration"].as<int>();
	params.framerate = in_animation["framerate"].as<int>();
	p_animatable.animation.set_params(params);

	switch (in_audio["custom_sounds"].as_bool()) { flags.general.set(GeneralFlags::custom_sounds); }

	for (auto const& s : in_audio["hurt_sounds"].as_array()) { p_sounds.hurt.push_back(s.as_string()); }
	for (auto const& s : in_audio["death_sounds"].as_array()) { p_sounds.death.push_back(s.as_string()); }

	post_death.set_and_start(afterlife);

	if (in_general["mobile"].as_bool()) { flags.general.set(GeneralFlags::mobile); }
	if (in_general["gravity"].as_bool()) { flags.general.set(GeneralFlags::gravity); }
	if (in_general["map_collision"].as_bool()) { flags.general.set(GeneralFlags::map_collision); }
	if (in_general["player_collision"].as_bool()) { flags.general.set(GeneralFlags::player_collision); }
	if (in_general["hurt_on_contact"].as_bool()) { flags.general.set(GeneralFlags::hurt_on_contact); }
	if (in_general["uncrushable"].as_bool()) { flags.general.set(GeneralFlags::uncrushable); }
	if (in_general["background"].as_bool()) { flags.general.set(GeneralFlags::background); }
	if (in_general["foreground"].as_bool()) { flags.general.set(GeneralFlags::foreground); }
	if (in_general["rare_drops"].as_bool()) { flags.general.set(GeneralFlags::rare_drops); }
	if (in_general["spike_collision"].as_bool()) { flags.general.set(GeneralFlags::spike_collision); }
	if (in_general["sturdy"].as_bool()) { get_collider().set_attribute(shape::ColliderAttributes::sturdy); }
	if (in_general["crusher"].as_bool()) { get_collider().set_attribute(shape::ColliderAttributes::crusher); }
	if (in_general["fixed"].as_bool()) { get_collider().set_attribute(shape::ColliderAttributes::fixed); }
	if (in_general["semipermanent"].as_bool()) { flags.general.set(GeneralFlags::semipermanent); }
	if (in_general["tick_slowdown"].as_bool()) { flags.general.set(GeneralFlags::tick_slowdown); }
	if (in_general["no_tick"].as_bool()) { flags.general.set(GeneralFlags::no_tick); }
	if (in_general["kick_immune"].as_bool()) { flags.general.set(GeneralFlags::kick_immune); }
	if (in_general["no_death_flare"].as_bool()) { flags.general.set(GeneralFlags::no_death_flare); }
	if (in_general["no_carnage"].as_bool()) { flags.general.set(GeneralFlags::no_carnage); }
	if (!flags.general.test(GeneralFlags::gravity)) { get_collider().stats.GRAV = 0.f; }
	if (!flags.general.test(GeneralFlags::uncrushable)) { get_collider().collision_depths = util::CollisionDepth(); }

	if (!flags.general.test(GeneralFlags::player_collision)) { get_collider().set_exclusion_target(shape::ColliderTrait::player); }
	if (!flags.general.test(GeneralFlags::map_collision)) {
		get_collider().set_attribute(shape::ColliderAttributes::no_map_collision);
		get_collider().set_exclusion_target(shape::ColliderTrait::block);
		get_collider().set_exclusion_target(shape::ColliderTrait::platform);
		get_collider().set_exclusion_target(shape::ColliderTrait::pushable);
	}
	get_collider().set_exclusion_target(shape::ColliderTrait::circle);
	get_collider().set_exclusion_target(shape::ColliderTrait::npc);
	get_collider().set_exclusion_target(shape::ColliderTrait::secondary);
	get_collider().set_resolution_exclusion_target(shape::ColliderTrait::player);
	if (!in_general["no_soft_collision"].as_bool()) { get_collider().set_soft_target(shape::ColliderTrait::enemy); }
	if (get_collider().has_attribute(shape::ColliderAttributes::sturdy)) { get_collider().set_exclusion_target(shape::ColliderTrait::enemy); }

	if (in_general["secondary_collider"].as_bool()) {
		secondary_owned_collider.emplace(map, sf::Vector2f{dimensions});
		secondary_collider = *secondary_owned_collider;
		get_secondary_collider().physics.set_global_friction(in_physical["friction"].as<float>());
		get_secondary_collider().stats.GRAV = in_physical["gravity"].as<float>();
		get_secondary_collider().set_trait(shape::ColliderTrait::secondary);
		get_secondary_collider().set_trait(shape::ColliderTrait::enemy);
		if (!flags.general.test(GeneralFlags::player_collision)) { get_secondary_collider().set_exclusion_target(shape::ColliderTrait::player); }
		if (!flags.general.test(GeneralFlags::map_collision)) {
			get_secondary_collider().set_attribute(shape::ColliderAttributes::no_map_collision);
			get_secondary_collider().set_exclusion_target(shape::ColliderTrait::block);
			get_secondary_collider().set_exclusion_target(shape::ColliderTrait::platform);
			get_secondary_collider().set_exclusion_target(shape::ColliderTrait::pushable);
		}
		get_secondary_collider().set_exclusion_target(shape::ColliderTrait::circle);
		get_secondary_collider().set_exclusion_target(shape::ColliderTrait::npc);
		get_secondary_collider().set_resolution_exclusion_target(shape::ColliderTrait::player);
		get_secondary_collider().set_soft_target(shape::ColliderTrait::enemy);
		if (get_collider().has_attribute(shape::ColliderAttributes::sturdy)) {
			get_secondary_collider().set_exclusion_target(shape::ColliderTrait::enemy);
			get_secondary_collider().set_attribute(shape::ColliderAttributes::sturdy);
		}
		if (get_collider().has_attribute(shape::ColliderAttributes::crusher)) { get_secondary_collider().set_attribute(shape::ColliderAttributes::crusher); }
		get_secondary_collider().flags.general.set(shape::General::complex);
		get_secondary_collider().clear_chunks();
	}

	if (in_treasure.is_object()) {
		m_treasure = std::vector<Treasure>{};
		attributes.treasure_chance = in_treasure["chance"].as<float>();
		for (auto const& entry : in_treasure["items"].as_array()) { m_treasure->push_back(Treasure{entity::ChestType::item, entry["chance"].as<float>(), entry["tag"].as_string(), entry["mythic"].as_bool()}); }
		for (auto const& entry : in_treasure["guns"].as_array()) { m_treasure->push_back(Treasure{entity::ChestType::gun, entry["chance"].as<float>(), entry["tag"].as_string(), entry["mythic"].as_bool()}); }
	}

	auto& ieo = in_visual["effects_overlay"];
	if (ieo) {
		m_effects_overlay.emplace(Animatable{svc, "enemy_" + std::string{label} + "_effects", {ieo["dimensions"][0].as<int>(), ieo["dimensions"][1].as<int>()}});
		m_effects_overlay->center({ieo["offset"][0].as<float>(), ieo["offset"][1].as<float>()});
		if (ieo["animation"]) { m_effects_overlay->push_and_set_animation("basic", {0, ieo["animation"]["frames"].as<int>(), ieo["animation"]["framerate"].as<int>(), -1}); }
	}

	p_animatable.center();
}

Enemy::Enemy(automa::ServiceProvider& svc, world::Map& map, std::string_view label, EnemyParameters const& params) : Enemy(svc, map, label, params.spawned, params.variant, params.dir) {}

void Enemy::set_stable_id(std::pair<int, sf::Vector2<int>> code) {
	metadata.stable_id = StableID::from(code.first, code.second.x, code.second.y);
	NANI_LOG_DEBUG(m_logger, "Enemy StableID set to: {}", metadata.stable_id.get());
}

void Enemy::update(automa::ServiceProvider& svc, world::Map& map, player::Player& player) {

	directions.desired.lnr = (player.get_collider().get_center().x < get_collider().get_center().x) ? LNR::left : LNR::right;
	directions.movement.lnr = get_collider().physics.velocity.x > 0.f ? LNR::right : LNR::left;

	if (!flags.general.test(GeneralFlags::gravity)) {
		get_collider().stats.GRAV = 0.f;
	} else {
		get_collider().stats.GRAV = attributes.gravity;
	}
	if (has_secondary_collider()) { get_secondary_collider().stats.GRAV = get_collider().stats.GRAV; }

	if (intangibility.running()) { flags.state.set(StateFlags::intangible); }
	if (intangibility.is_almost_complete()) { flags.state.reset(StateFlags::intangible); }

	impulse.update();
	sound.hurt_sound_cooldown.update();
	intangibility.update();
	m_weakness.update();
	m_freeze.update();
	if (p_damage_over_time.get() > 0.f) { p_damage_over_time.update(-0.01f); }
	if (p_damage_over_time.get() > attributes.damage_tolerance) { respond_to_damage(); }

	if (get_collider().collision_depths) { get_collider().collision_depths.value().reset(); }
	if (has_secondary_collider()) {
		if (get_secondary_collider().collision_depths) { get_secondary_collider().collision_depths.value().reset(); }
	}

	// enemy is killed from some source besides a player projectile
	if (flags.state.consume(StateFlags::killed)) { kill(svc, map); }

	if (just_died()) {
		svc.data.kill_enemy(map.room_id, metadata.stable_id, attributes.respawn_distance, permadeath(), flags.general.test(GeneralFlags::semipermanent));
		if (!(flags.general.test(GeneralFlags::boss) && svc.data.is_enemy_registered(label))) { svc.data.register_enemy(label); }
		if (!flags.state.test(StateFlags::special_death_mode)) {
			auto const at = get_collider().get_center();
			svc.stats.enemy.enemies_killed.update();
			auto individual_delay = flags.general.test(GeneralFlags::boss) ? 16 : 0;
			map.active_loot.push_back(item::Loot(
				svc, map, player, at, {attributes.drop_range, attributes.loot_multiplier * player.get_luck(), 0, flags.general.test(GeneralFlags::rare_drops), attributes.rare_drop_id, individual_delay, attributes.gem_multiplier}));
			if (random::percent_chance(attributes.treasure_chance * 100.f)) { spawn_treasure(svc, map); }
			switch (attributes.size) {
			case EnemySize::tiny: svc.soundboard.play_sound("high_death", at); break;
			case EnemySize::small: svc.soundboard.play_sound("small_death", at); break;
			case EnemySize::medium: svc.soundboard.play_sound("standard_death", at); break;
			case EnemySize::large: svc.soundboard.play_sound("low_death", at); break;
			case EnemySize::giant: svc.soundboard.play_sound("boss_death", at); break;
			default: svc.soundboard.play_sound("standard_death", at); break;
			}
			map.spawn_counter.update(-1);
			get_collider().set_flag(shape::ColliderFlags::intangible);
			if (!p_sounds.death.empty()) { svc.soundboard.play_sound(random::element(p_sounds.death), at); }
		}
	}
	flags.triggers = {};
	if (map.off_the_bottom(get_collider().physics.position)) {
		if (svc.ticker.every_x_ticks(10)) { health.inflict(4.f); }
	}
	if (died() && !flags.general.test(GeneralFlags::post_death_render)) {
		health_indicator.update(svc, m_death_position);
		post_death.update();
		return;
	}

	// hurt
	if (flags.state.test(StateFlags::hurt)) {
		if (!hurt_effect.running()) { hurt_effect.start(); }
		hurt_flash_effect.start();
		auto const at = get_collider().get_center();
		if (sound.hurt_sound_cooldown.is_complete()) {
			svc.soundboard.play_sound("hit", at);
			p_sounds.hurt.empty() ? svc.soundboard.play_sound("standard_hit", at) : svc.soundboard.play_sound(random::element(p_sounds.hurt), at);
			sound.hurt_sound_cooldown.start();
		}
		flags.state.reset(StateFlags::hurt);
	}

	health.update();
	m_health_bar.update(health.get_normalized(), get_collider().get_top() + sf::Vector2f{-24.f, -32.f});
	player.has_item_equipped("magnifying_glass") && !flags.general.test(GeneralFlags::boss) ? flags.state.set(StateFlags::health_exposed) : flags.state.reset(StateFlags::health_exposed);
	auto const flash_rate = 32;
	if (!flags.general.test(GeneralFlags::custom_channels)) { set_channel(EnemyChannel::standard); }
	if (hurt_effect.running()) { set_channel((hurt_effect.get() / flash_rate) % 2 == 0 ? EnemyChannel::hurt_1 : EnemyChannel::hurt_2); }
	if (flags.general.test(GeneralFlags::has_invincible_channel)) {
		if (!flags.state.test(StateFlags::vulnerable) && !flags.state.test(StateFlags::pre_battle_invincibility)) { set_channel(EnemyChannel::invincible); }
	}
	if (flags.general.test(GeneralFlags::custom_channels)) { set_channel(m_custom_channel); }

	if (hurt_effect.running() && !flags.state.test(StateFlags::no_shake)) { shake(); }
	hurt_effect.update();
	hurt_flash_effect.update();

	// shake
	energy = std::clamp(energy - dampen, 0.f, std::numeric_limits<float>::max());
	if (energy < 0.2f) { energy = 0.f; }
	if (svc.ticker.every_x_ticks(14)) { m_random_offset = random::vector_float(-energy, energy); }
	if (hitstun.running() && flags.general.test(GeneralFlags::tick_slowdown)) {
		hitstun.update();
		if (svc.ticker.every_x_ticks(2)) { get_collider().physics.zero(); }
	}

	// stuff that slows down from hitstun
	health_indicator.update(svc, get_collider().physics.position);

	if (flags.general.test(GeneralFlags::map_collision)) {
		if (flags.general.test(GeneralFlags::spike_collision)) {
			for (auto& spike : map.spikes) { spike.handle_collision(get_collider()); }
		}
	}

	if (get_collider().collision_depths) { get_collider().collision_depths.value().update(); }
	if (has_secondary_collider()) {
		if (get_secondary_collider().collision_depths) { get_secondary_collider().collision_depths.value().update(); }
		get_secondary_collider().physics.acceleration = {};
	}
	get_collider().physics.acceleration = {};

	on_crush(map);

	auto dash_kick_overlap = player.get_collider().wallslider.overlaps(get_collider().bounding_box);
	if (has_secondary_collider()) {
		if (player.get_collider().wallslider.overlaps(get_secondary_collider().bounding_box)) { dash_kick_overlap = true; }
	}
	if (dash_kick_overlap && player.controller.is_dashing() && !player.controller.is(player::AbilityType::dash_kick) && !is_invincible() && !is_intangible() && !flags.general.test(GeneralFlags::kick_immune)) {
		if (!player.has_flag_set(player::PlayerFlags::dash_kick) && !player.controller.is_dash_kick_cooling_down()) {
			if (player.can_dash_kick()) {
				hurt(player.get_kick_damage());
				if (!get_collider().has_attribute(shape::ColliderAttributes::sturdy)) {
					get_collider().has_flag_set(shape::ColliderFlags::simple) ? get_collider().physics.acceleration.y = -2.f : get_collider().physics.acceleration.y = -280.f;
					get_collider().has_flag_set(shape::ColliderFlags::simple) ? get_collider().physics.acceleration.x = -0.2f * player.get_actual_direction().as_float()
																			  : get_collider().physics.acceleration.x = -4.f * player.get_actual_direction().as_float();
				}
				m_weakness.start();
				player.set_flag(player::PlayerFlags::dash_kick);
				flags.state.set(StateFlags::dash_kicked);
			}
		}
	}

	// update ranges
	physical.alert_range.set_position(get_collider().bounding_box.get_position() - (physical.alert_range.get_dimensions() * 0.5f) + (get_collider().dimensions * 0.5f));
	physical.hostile_range.set_position(get_collider().bounding_box.get_position() - (physical.hostile_range.get_dimensions() * 0.5f) + (get_collider().dimensions * 0.5f));
	physical.home_detector.set_position(get_collider().bounding_box.get_position() - (physical.home_detector.get_dimensions() * 0.5f) + (get_collider().dimensions * 0.5f));
	if (player.get_collider().bounding_box.overlaps(physical.alert_range)) {
		if (!is_alert()) { flags.triggers.set(Triggers::alert); }
		flags.state.set(StateFlags::alert);
	} else {
		flags.state.reset(StateFlags::alert);
	}
	if (player.get_collider().bounding_box.overlaps(physical.hostile_range)) {
		if (!is_hostile()) { flags.triggers.set(Triggers::hostile); }
		flags.state.set(StateFlags::hostile);
	} else {
		flags.state.reset(StateFlags::hostile);
	}
}

void Enemy::post_update(automa::ServiceProvider& svc, world::Map& map, player::Player& player, bool tick) {
	Mobile::post_update(svc, map, player, !flags.general.test(GeneralFlags::no_tick));
	if (m_effects_overlay) {
		if (!flags.general.test(GeneralFlags::no_tick) || m_effects_overlay->has_animation("basic")) { m_effects_overlay->tick(); }
	}
	handle_player_collision(player);
}

void Enemy::render(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam) {
	if (died() && !flags.general.test(GeneralFlags::post_death_render)) { return; }
	auto horizontal_offset = sf::Vector2f{directions.actual.as_float(), 1.f};
	auto sprite_position = get_collider().get_center() - cam + m_random_offset + m_native_offset.componentWiseMul(horizontal_offset);
	p_animatable.set_position(sprite_position);
	if (m_effects_overlay) {
		if (!m_effects_overlay->has_animation("basic")) { m_effects_overlay->set_frame(p_animatable.get_frame()); }
		m_effects_overlay->set_position(sprite_position);
		m_effects_overlay->set_scale(p_animatable.get_scale());
	}
	if (flags.state.test(StateFlags::invisible)) { return; }

	if (debug::is_debug()) { debug(); }

	if (!debug::is_greyblock()) {
		p_animatable.draw(win);
		if (m_effects_overlay) { win.draw(*m_effects_overlay); }
	}

	if (!debug::is_production()) {
		get_collider().render(win, cam);
		if (secondary_collider) { get_secondary_collider().render(win, cam); }
		if (debug::is_debug()) {
			physical.alert_range.render(win, cam);
			physical.hostile_range.render(win, cam);
			physical.home_detector.render(win, cam, colors::blue);
		}
	}
}

void Enemy::submit(FlatShader& shader, sf::RenderWindow& win) {
	if (died() && !flags.general.test(GeneralFlags::post_death_render)) { return; }
	if (flags.state.test(StateFlags::invisible)) { return; }
	if (hurt_flash_effect.get_normalized() > 0.6f) {
		shader.finalize(colors::goldenrod);
		shader.submit(win, p_animatable.get_sprite(), LightBlendMode::screen);
	} else if (hurt_flash_effect.get_normalized() > 0.2f) {
		shader.finalize(colors::black);
		shader.submit(win, p_animatable.get_sprite());
	}
}

void Enemy::render_indicators(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam) {
	if (flags.state.test(StateFlags::invisible)) { return; }
	if (flags.state.test(StateFlags::health_exposed) && !health.is_dead()) { m_health_bar.render(win, cam); }
	health_indicator.render(svc, win, cam);
}

void Enemy::handle_player_collision(player::Player& player) const {
	if (died()) { return; }
	if (player_collision()) {
		player.get_collider().handle_collider_collision(get_collider());
		// if (has_secondary_collider()) { player.get_collider().handle_collider_collision(get_secondary_collider()); }
	}
	if (flags.general.test(GeneralFlags::hurt_on_contact)) {
		if (player.hurtbox.overlaps(get_collider().bounding_box)) { player.hurt(attributes.base_damage); }
	}
}

void Enemy::handle_collision(shape::Collider& other) { get_collider().handle_collider_collision(other, true); }

void Enemy::on_hit(automa::ServiceProvider& svc, world::Map& map, arms::Projectile& proj, player::Player& player) {
	if (proj.get_team() == arms::Team::skycorps) { return; }
	if (proj.get_team() == arms::Team::guardian) { return; }
	if (proj.get_team() == arms::Team::beast) { return; }
	if (flags.state.test(StateFlags::intangible)) { return; }
	if (flags.state.test(StateFlags::invisible)) { return; }
	if (health.is_dead()) { return; }
	auto hit_main = proj.get_collider().collides_with(get_collider().bounding_box);
	auto hit_second = secondary_collider ? proj.get_collider().collides_with(get_secondary_collider().bounding_box) : false;
	if (!(hit_main || hit_second)) { return; }
	flags.state.set(enemy::StateFlags::shot);
	auto secondary_collision = hit_second && !hit_main;
	if (((secondary_collision && flags.general.test(GeneralFlags::invincible_secondary)) || is_invincible()) && !died()) {
		proj.handle_hard_hit(svc, map);
		flags.state.set(StateFlags::blocked_projectile);
	} else if (!is_invincible() && !died()) {
		if (proj.persistent()) {
			proj.damage_over_time();
			proj.increment_hits();
		}
		if (proj.can_damage()) {
			if (proj.has_attribute(arms::ProjectileAttributes::explode_on_impact)) { proj.on_explode(svc, map); }
			if (m_weakness.running()) {
				proj.multiply(2.f);
				m_weakness.cancel();
			}
			player.set_flag(player::PlayerFlags::hit_target);
			hurt(svc, proj.get_damage());

			if (!flags.general.test(GeneralFlags::custom_sounds)) {
				switch (attributes.size) {
				case EnemySize::tiny: svc.soundboard.play_sound("hit_squeak", get_collider().get_center()); break;
				case EnemySize::small: svc.soundboard.play_sound("enemy_hit", get_collider().get_center()); break;
				case EnemySize::medium: svc.soundboard.play_sound("hit", get_collider().get_center()); break;
				case EnemySize::large: svc.soundboard.play_sound("enemy_impact", get_collider().get_center()); break;
				case EnemySize::giant: svc.soundboard.play_sound("hit_deep", get_collider().get_center()); break;
				default: svc.soundboard.play_sound("hit", get_collider().get_center()); break;
				}
			}
			if (health.is_dead() && !flags.general.test(GeneralFlags::post_death_render)) { kill(svc, map, proj.get_direction().as_vector()); }
			if (!m_freeze.running()) {
				auto rate = proj.has_attribute(arms::ProjectileAttributes::automatic) ? 0.022f : 0.048f;
				svc.ticker.freeze_frame(rate);
				m_freeze.start();
			}
			if (proj.has_critical_damage()) {
				svc.soundboard.flags.projectile.set(audio::Projectile::critical_hit);
				svc.ticker.freeze_frame(0.09f);
				map.spawn_emitter(svc, "critical_hit", proj.get_position(), Direction{});
				map.spawn_effect(svc, "flare", proj.get_position());
			} else {
				if (svc.data.enemy[label]["visual"]["hit_effect"]) {
					map.spawn_emitter(svc, svc.data.enemy[label]["visual"]["hit_effect"].as_string(), get_collider().get_center(), Direction{});
				} else {
					map.spawn_emitter(svc, "spark", get_collider().get_center(), Direction{});
					map.spawn_emitter(svc, "blood", get_collider().get_center(), Direction{});
				}
				map.spawn_effect(svc, "hit_flash", proj.get_position());
			}
			if (proj.has_attribute(arms::ProjectileAttributes::hitstun)) { hitstun.start(32); }
		}
	}
	if (!proj.persistent() && (!died() || just_died())) { proj.destroy(false); }
}

void Enemy::kill(automa::ServiceProvider& svc, world::Map& map, sf::Vector2f direction) {
	if (!health.is_dead()) { health.kill(); }
	if (!just_died()) { return; }
	auto const freeze = 0.05f + static_cast<float>(attributes.size) * 0.05f;
	svc.ticker.freeze_frame(freeze);
	for (auto i = 0; i < 3; ++i) {
		auto random_vector = random::vector_float(-0.5f, 0.5f);
		map.effects.push_back(entity::Effect(svc, "large_explosion", get_collider().get_center(), direction * 0.7f + random_vector, visual.effect_type));
	}
	if (!flags.general.test(GeneralFlags::no_carnage)) {
		auto tag = attributes.size == EnemySize::tiny ? "small_carnage" : attributes.size == EnemySize::giant ? "large_carnage" : "carnage";
		map.spawn_emitter(svc, tag, get_collider().get_center(), Direction{});
	}
	if (!flags.general.test(GeneralFlags::no_death_flare)) {
		auto const avel = get_collider().physics.actual_velocity();
		auto const clamped_vel = sf::Vector2f{std::clamp(avel.x * 0.5f, -1.f, 1.f), std::clamp(avel.y * 0.5f, -1.f, 1.f)};
		auto const vel = flags.state.test(StateFlags::dash_kicked) ? sf::Vector2f{} : clamped_vel;
		map.spawn_effect(svc, "dark_flare", get_collider().get_center(), vel);
	}
}

void Enemy::spawn_treasure(automa::ServiceProvider& svc, world::Map& map) {
	if (!m_treasure) { return; }
	if (m_treasure->empty()) { return; }
	Treasure const& chosen = random::weighted_choice(*m_treasure, [](Treasure const& t) { return t.drop_chance; });
	map.spawn_chest(svc, chosen, get_collider().get_center(), random::vector_float({-1.f, 1.f}, {-12.f, -20.f}));
}

void Enemy::hurt(float amount) {
	if (health.is_dead()) { return; }
	if (is_invincible()) { return; }
	flags.state.set(StateFlags::hurt);
	p_damage_over_time.update(amount);
	health.inflict(amount);
	health_indicator.add(-amount);
	if (health.is_dead()) {
		m_death_position = get_collider().get_center();
		flags.state.set(StateFlags::killed);
	}
}

void Enemy::hurt(automa::ServiceProvider& svc, float amount) {
	if (health.is_dead()) { return; }
	if (is_invincible()) { return; }
	svc.soundboard.play_sound("enemy_impact", get_collider().get_center());
	hurt(amount);
}

void Enemy::kill() {
	health.kill();
	flags.state.set(StateFlags::killed);
}

void Enemy::on_crush(world::Map& map) {
	if (!get_collider().collision_depths) { return; }
	if (flags.general.test(GeneralFlags::uncrushable)) { return; }
	auto second_crush = secondary_collider ? get_secondary_collider().crushed() : false;
	m_crush.update();
	if ((get_collider().crushed() || second_crush) && !m_crush.running()) { m_crush.start(); }
	if (m_crush.is_almost_complete()) {
		hurt(1024.f);
		get_collider().collision_depths = {};
	}
}

bool Enemy::seek_home(world::Map& map) {
	auto distance = std::numeric_limits<float>::max();
	auto my_point = sf::Vector2f{};
	for (auto home : map.home_points) { distance = std::min(distance, (home - physical.home_detector.get_center()).length()); }
	for (auto home : map.home_points) {
		if ((home - physical.home_detector.get_center()).length() <= distance && distance < 2048.f) { my_point = home; }
	}

	// my_point is our target
	flags.state.reset(StateFlags::advance);
	if (my_point.length() > 0.1f) {
		flags.state.set(StateFlags::advance);
		directions.desired.set((my_point.x < get_collider().get_center().x) ? LNR::left : LNR::right);
	} else {
		directions.desired = directions.actual;
	}
	if (physical.home_detector.overlaps(my_point)) {
		flags.state.reset(StateFlags::advance);
		return true;
	}
	return false;
}

void Enemy::center_at_position() { set_position(get_collider().get_position() - get_collider().get_local_center()); }

void Enemy::respond_to_damage() {
	p_damage_over_time.reset();
	flags.state.set(StateFlags::damaged);
}

void Enemy::set_disappeared(bool const to) {
	if (to) {
		flags.state.set(StateFlags::invisible);
		flags.state.set(StateFlags::intangible);
	} else {
		flags.state.reset(StateFlags::invisible);
		flags.state.reset(StateFlags::intangible);
	}
}

void Enemy::set_position_from_scaled(sf::Vector2f pos) {
	auto new_pos = pos;
	auto round = static_cast<int>(get_collider().dimensions.y) % 32;
	new_pos.y += static_cast<float>(32.f - round);
	set_position(new_pos);
}

void Enemy::debug() {
	static bool* b_debug{};
	ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
	static ImVec2 pos = ImVec2{p_animatable.get_window_position()};
	ImGui::SetNextWindowPos(ImVec2{0, 0}, ImGuiCond_Always);
	ImGui::SetNextWindowBgAlpha(0.65f);
	if (ImGui::Begin("Enemy Info", b_debug, window_flags)) {
		ImGui::Separator();
		ImGui::Text("Label: %s", label.c_str());
		ImGui::Text("Desired Direction: %s", directions.desired.print_lnr().c_str());
		ImGui::SameLine();
		ImGui::Text("%s", directions.desired.is_locked() ? "(locked)" : "");
		ImGui::Text("Actual Direction: %s", directions.actual.print_lnr().c_str());
	}
	ImGui::End();
}

} // namespace fornani::enemy
