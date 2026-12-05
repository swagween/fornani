
#include <fornani/core/Debug.hpp>
#include <fornani/entities/item/Drop.hpp>
#include <fornani/entities/player/Player.hpp>
#include <fornani/events/InventoryEvent.hpp>
#include <fornani/gui/InventoryWindow.hpp>
#include <fornani/gui/console/Console.hpp>
#include <fornani/service/ServiceProvider.hpp>
#include <fornani/utils/Constants.hpp>
#include <fornani/utils/Random.hpp>
#include <fornani/world/Map.hpp>
#include <functional>
#include <ranges>

namespace fornani::player {

constexpr auto wallslide_threshold_v = -0.16f;
constexpr auto light_offset_v = 12.f;
constexpr auto max_damage_v = 1024.f;
constexpr auto default_sprite_offset_v = sf::Vector2f{10.f, -3.f};

Player::Player(automa::ServiceProvider& svc)
	: Mobile(svc, "nani", {26, 26}), m_services(&svc), controller(svc, *this), m_animation_machine(*this), wardrobe_widget(svc), dash_effect{16}, health_indicator{svc}, orb_indicator{svc, graphics::IndicatorType::orb}, m_sprite_shake{200},
	  m_hurt_cooldown{64}, health{3.f}, m_air_supply{100.f}, m_air_supply_bar{svc, colors::periwinkle}, m_death_cooldown{450}, sprite_offset{default_sprite_offset_v}, m_sprite_overlay{svc, "nani", {26, 26}}, m_flat_shader{svc.finder},
	  m_corner_sensor{.left{6.f}, .right{6.f}}, m_hurt_effect{.timer{40}, .color{colors::fucshia}} {

	p_animatable.center();
	m_sprite_overlay.center();
	svc.data.load_player_params(*this);

	health.set_invincibility(default_invincibility_time_v);
	hurtbox.set_dimensions(sf::Vector2f{12.f, 26.f});
	waterbox.set_dimensions(sf::Vector2f{2.f, 2.f});

	texture_updater.load_pixel_map(svc.assets.get_texture_modifiable("nani_palette_default"));
	texture_updater.load_base_texture(svc.assets.get_texture_modifiable("nani"));
	catalog.wardrobe.set_palette(svc.assets.get_texture_modifiable("nani_palette_default"));

	distant_vicinity.set_dimensions({256.f, 256.f});

	m_ear.physics.set_global_friction(0.8f);

	svc.events.reveal_item_by_id_event.attach_to(slot, &Player::reveal_item, this);
	svc.events.purchase_event.attach_to(slot, &Player::purchase, this);
	svc.events.give_bonus_health_event.attach_to(slot, &Player::give_bonus_health, this);

	m_attributes.stun_time = 512;
	counters.chill.set_maximum(1.f);
}

void Player::serialize(dj::Json& out) const {
	out["max_hp"] = health.get_native_capacity();
	out["hp"] = health.get_quantity();
	out["bonus_hp"] = health.get_i_bonus();
	out["orbs"] = wallet.get_balance();
	out["position"]["x"] = get_position().x;
	out["position"]["y"] = get_position().y;
	out["arsenal"] = dj::Json::empty_array();
	out["hotbar"] = dj::Json::empty_array();

	// push player arsenal
	if (arsenal) {
		arsenal->serialize(out["arsenal"]);
		if (hotbar) {
			for (auto const& id : hotbar.value().get_tags()) { out["hotbar"].push_back(id); }
			out["equipped_gun"] = hotbar.value().get_tag();
		}
	}

	// wardrobe
	out["wardrobe"]["hairstyle"] = static_cast<int>(catalog.wardrobe.get_variant(player::ApparelType::hairstyle));
	out["wardrobe"]["shirt"] = static_cast<int>(catalog.wardrobe.get_variant(player::ApparelType::shirt));
	out["wardrobe"]["pants"] = static_cast<int>(catalog.wardrobe.get_variant(player::ApparelType::pants));

	// items and abilities
	out["items"] = dj::Json::empty_array();
	for (auto& item : catalog.inventory.items_view()) {
		dj::Json this_item{};
		this_item["label"] = item.item->get_label();
		this_item["quantity"] = item.quantity;
		this_item["revealed"] = item.item->is_revealed();
		this_item["in_use"] = item.in_use;
		out["items"].push_back(this_item);
	}
	out["item_log"] = dj::Json::empty_array();
	for (auto& item : catalog.inventory.item_log_view()) { out["items"].push_back(item); }

	catalog.album.serialize(out["photo_album"]);

	// equipped items
	out["equipped_items"] = dj::Json::empty_array();
	for (auto const& item : catalog.inventory.equipped_items_view()) { out["equipped_items"].push_back(item); }
}

void Player::unserialize(dj::Json const& in) {
	health.set_capacity(in["max_hp"].as<float>());
	health.set_quantity(in["hp"].as<float>());
	health.set_bonus(in["bonus_hp"].as<float>());
	wallet.set_balance(in["orbs"].as<int>());

	// load player's arsenal
	arsenal.reset();
	hotbar.reset();
	arsenal.emplace(*m_services, in["arsenal"]);
	if (!in["hotbar"].as_array().empty()) {
		if (!hotbar) { hotbar = arms::Hotbar(1); }
		if (hotbar) {
			for (auto& gun_tag : in["hotbar"].as_array()) { hotbar.value().add(gun_tag.as_string()); }
			auto equipped_gun = in["equipped_gun"].as_string();
			hotbar.value().set_selection(equipped_gun);
			equipped_weapon().set_firing_direction({UDLR::left});
		}
	}

	// load items and abilities
	catalog.inventory = {};
	for (auto& item : in["items"].as_array()) {
		give_item(item["label"].as_string(), item["quantity"].as<int>(), true);
		if (item["revealed"].as_bool()) { catalog.inventory.reveal_item(m_services->data.item_id_from_label(item["label"].as_string())); }
	}
	catalog.album.unserialize(*m_services, in["photo_album"]);

	auto start = std::chrono::steady_clock::now();
	// wardrobe
	auto hairstyle = in["wardrobe"]["hairstyle"].as<int>();
	auto headgear = in["wardrobe"]["headgear"].as<int>();
	auto shirt = in["wardrobe"]["shirt"].as<int>();
	auto pants = in["wardrobe"]["pants"].as<int>();
	set_outfit({hairstyle, headgear, shirt, pants});
	NANI_LOG_INFO(m_logger, "Hairstyle: {}\nHeadgear: {}\nShirt: {}\nPants: {}\n", hairstyle, headgear, shirt, pants);
	update_wardrobe();
	NANI_LOG_INFO(m_logger, "Player::unserialize took {} μs", std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count());

	// equipped items
	for (auto const& item : in["equipped_items"].as_array()) { equip_item(item.as<int>()); }
}

void Player::register_with_map(world::Map& map) {
	Mobile::register_collider(map, player_dimensions_v);
	m_map.emplace(&map);

	auto result = dj::Json::from_file((m_services->finder.resource_path() + "/data/player/physics_params.json").c_str());
	if (!result) { NANI_LOG_ERROR(m_logger, "Failed to load player physics params!"); }
	m_physics_data = std::move(*result);
	get_collider().load_properties(m_physics_data["properties"]);

	anchor_point = get_collider().physics.position + player_dimensions_v * 0.5f;
	get_collider().collision_depths.emplace();
	get_collider().physics = components::PhysicsComponent({physics_stats.ground_fric, physics_stats.ground_fric}, physics_stats.mass);
	get_collider().physics.set_constant_friction({physics_stats.ground_fric, physics_stats.air_fric});
	get_collider().physics.maximum_velocity = physics_stats.maximum_velocity;
	get_collider().flags.general.set(shape::General::complex);
	get_collider().set_trait(shape::ColliderTrait::player);
	get_collider().set_exclusion_target(shape::ColliderTrait::circle);
	get_collider().set_exclusion_target(shape::ColliderTrait::enemy);
	get_collider().set_exclusion_target(shape::ColliderTrait::npc);
	get_collider().set_resolution_exclusion_target(shape::ColliderTrait::platform);
	get_collider().set_resolution_exclusion_target(shape::ColliderTrait::enemy);

	get_collider().add_walljumper({24.f, 20.f});

	m_lighting.physics.velocity = random::vector_float(-1.f, 1.f);
	m_lighting.physics.set_global_friction(0.95f);
	m_lighting.physics.position = get_collider().get_center();
	get_collider().clear_chunks();

	collider.value().get().set_tag("Nani");
	antennae.clear();
	antennae.emplace_back(std::make_unique<vfx::Antenna>(map, get_position(), colors::bright_orange, 0.62f, sf::Vector2f{2.f, 4.f}));
	antennae.emplace_back(std::make_unique<vfx::Antenna>(map, get_position(), colors::bright_orange, 0.62f, sf::Vector2f{4.f, 4.f}));
	for (auto& a : antennae) { a->get_collider().set_attribute(shape::ColliderAttributes::no_map_collision); }
}

void Player::unregister_with_map() {
	if (!owned_collider || !collider) {
		NANI_LOG_ERROR(m_logger, "Tried to unregister a nonexistent collider!");
		return;
	}
	if (m_map) {
		m_map.value()->unregister_collider(owned_collider.value().get());
		NANI_LOG_INFO(m_logger, "Player was unregistered with map.");
	}
	owned_collider.reset();
	collider.reset();
	antennae.clear();
	NANI_LOG_INFO(m_logger, "Player's collider was deleted.");
}

void Player::update(world::Map& map) {
	if (is_dead() && !m_death_cooldown.running()) { m_death_cooldown.start(); }
	if (is_dead()) { controller.restrict_movement(); }
	set_flag(PlayerFlags::in_front_of_door, false);
	m_death_cooldown.update();
	cooldowns.suffocate.update();
	cooldowns.stun_immunity.update();
	cooldowns.post_push.update();
	cooldowns.water_exit.update();

	if (!collider.has_value()) { return; }

	if (has_flag_set(PlayerFlags::dogfight)) { set_direction(Direction{LR::left}); }

	// item use logic
	handle_item_logic();

	// ability logic
	if (controller.is_wallsliding()) {
		m_ability_usage.dash.start();
		m_ability_usage.doublejump.start();
	}

	// toxicity
	add_toxicity(-0.001f);
	if (counters.toxicity.get() >= 1.f) {
		set_flag(PlayerFlags::poisoned);
		hurt();
		counters.toxicity.reset();
	}
	if (counters.toxicity.get() < 0.f) { counters.toxicity.reset(); }
	if (map.is_toxic() && !m_animation_machine.is_state(AnimState::sleep)) {
		if (!has_item_equipped("gas_mask")) {
			add_toxicity(0.005f);
		} else {
			set_flag(PlayerFlags::poisoned, false);
		}
	}
	auto tcolor = colors::mythic_green;
	if (counters.toxicity.running()) {
		auto cvec = std::vector{colors::transparent, colors::mythic_green};
		tcolor = gradient_color(cvec, counters.toxicity.get());
		flat_shade(tcolor);
	}

	// chill
	if (!is_dead()) { map.is_frozen() ? add_chill(0.0002f) : add_chill(-0.0005f); }
	if (catalog.wardrobe.has_hairstyle(ApparelHairstyle::scarf)) { add_chill(-0.001f); }
	if (counters.chill.get() < 0.f) { counters.chill.reset(); }
	if (counters.chill.get() >= 1.f) {
		set_flag(PlayerFlags::frozen);
		set_flag(PlayerFlags::no_hurt_effects);
		hurt(max_damage_v, true);
		m_death_type.emplace(PlayerDeathType::frozen);
	}
	auto ccolor = colors::ice_blue;
	if (counters.chill.running()) {
		auto cvec = std::vector{colors::transparent, colors::ice_blue};
		ccolor = gradient_color(cvec, counters.chill.get());
		flat_shade(ccolor);
	}
	if (counters.chill.get() > 0.3f) { m_services->soundboard.repeat_sound("ice_cracks"); }
	p_animatable.animation.framerate_multiplier = 1.f + counters.chill.get();
	if (m_death_type) {
		if (*m_death_type == PlayerDeathType::frozen && is_swimming()) { set_flag(PlayerFlags::encased); }
	}
	if (has_flag_set(PlayerFlags::encased)) {
		get_collider().set_attribute(shape::ColliderAttributes::no_map_collision);
		freeze_position();
		add_chill(0.1f);
	}

	// laser logic
	if (consume_flag(PlayerFlags::laser_collision)) {
		clear_impulses();
		controller.flush_ability();
		get_collider().physics.zero_x();
	}

	// stun logic
	if (cooldowns.stun.just_started()) { map.spawn_effect(*m_services, "stun", get_collider().get_center()); }
	if (is_stunned()) {
		controller.restrict_movement();
		get_collider().set_flag(shape::ColliderFlags::no_physics);
	}
	if (cooldowns.stun.is_almost_complete()) {
		get_collider().set_flag(shape::ColliderFlags::no_physics, false);
		set_flag(PlayerFlags::stunned, false);
		cooldowns.stun_immunity.start();
		controller.unrestrict();
	}
	cooldowns.stun.update();

	// intangibility
	set_flag(PlayerFlags::intangible, false);
	if (controller.is_dashing() && has_item_equipped("carises_soul")) { set_flag(PlayerFlags::intangible); }
	if (is_intangible()) {
		if (m_services->ticker.every_x_ticks(20)) { map.spawn_emitter(*m_services, "intangibility", get_collider().get_position(), Direction{UND::up}, get_collider().dimensions); }
	}

	// drinking
	if (is_in_animation(AnimState::drink)) {
		controller.restrict_movement();
		m_services->soundboard.repeat_sound("nani_drink", 5U);
	}

	caution.avoid_ledges(map, get_collider(), controller.direction, 8);
	if (get_collider().collision_depths) { get_collider().collision_depths.value().reset(); }
	get_collider().set_direction(directions.actual);
	cooldowns.tutorial.update();
	m_hurt_cooldown.update();
	distant_vicinity.set_position(get_collider().get_center() - distant_vicinity.get_dimensions() * 0.5f);
	m_piggyback_socket = get_collider().get_top() + sf::Vector2f{-8.f * directions.actual.as_float(), -16.f};
	m_head_socket = get_collider().get_top() + sf::Vector2f{-2.f * directions.actual.as_float(), -6.f};
	m_scarf_socket = m_head_socket;

	// reward sequences
	if (!has_flag_set(PlayerFlags::console_open) && !has_flag_set(PlayerFlags::cutscene)) {
		if (consume_flag(PlayerFlags::health_increase)) {
			if (get_item_count("cridium_shard") % 4 == 0) {
				health.increase_capacity(1.f);
				health.refill();
			}
			m_services->events.health_increase_event.dispatch(*m_services, *this);
		}
		if (consume_flag(PlayerFlags::ability_acquisition)) {
			if (auto label = catalog.inventory.get_latest_item()) { m_services->events.ability_acquisition_event.dispatch(*m_services, *this, *label); }
		}
	}

	m_services->camera_controller.is_owned_by(graphics::CameraOwner::system) ? m_ear.seek(m_services->camera_controller.get_position(), 0.006f) : m_ear.seek(get_camera_focus_point(), 0.006f);

	if (get_collider().has_flag_set(shape::ColliderFlags::submerged)) {
		if (m_services->ticker.every_x_ticks(32)) { m_air_supply.inflict(1.f); }
	} else {
		if (m_services->ticker.every_x_ticks(8)) { m_air_supply.heal(1.f); }
	}

	// water
	if (get_collider().physics.velocity.y < -6.f && !get_collider().has_flag_set(shape::ColliderFlags::in_water)) { cooldowns.water_exit.cancel(); }
	if (m_air_supply.is_dead()) {
		m_death_type = PlayerDeathType::drowned;
		hurt(max_damage_v, true);
	}
	m_air_supply_bar.update(m_air_supply.get_normalized(), get_collider().get_top() + sf::Vector2f{0.f, -32.f}, true);
	get_collider().set_flag(shape::ColliderFlags::sink, has_flag_set(PlayerFlags::heavy));

	// check for fall
	if (map.off_the_bottom(get_collider().physics.position)) {
		m_death_type = map.is_interior() ? PlayerDeathType::abyss : PlayerDeathType::fallen;
		set_flag(PlayerFlags::no_hurt_effects);
		hurt(64.f);
		freeze_position();
	}

	if (m_death_type) {
		if (m_death_type == player::PlayerDeathType::swallowed) { freeze_position(); }
	}

	// map effects
	if (controller.is_wallsliding() && !controller.is_wallclinging()) {
		auto freq = controller.wallslide_slowdown.get_quadratic_normalized() * 80.f;
		if (m_services->ticker.every_x_ticks(std::clamp(static_cast<int>(freq), 24, 80))) {
			auto const wpos = get_collider().get_center() + sf::Vector2f{12.f * controller.direction.as_float(), -8.f};
			if (map.is_frozen()) {
				map.spawn_emitter(*m_services, "frost", wpos, Direction(UND::up), get_collider().jumpbox.get_dimensions(), colors::white, random::range(0, 7));
			} else {
				map.effects.push_back(entity::Effect(*m_services, "wallslide", wpos, get_collider().physics.apparent_velocity() * 0.3f));
			}
		}
	}
	if ((controller.is_rolling() || m_animation_machine.is_state(AnimState::turn_slide)) && !has_flag_set(PlayerFlags::cutscene)) {
		if (m_services->ticker.every_x_ticks(24)) {
			if (map.is_frozen()) {
				map.spawn_emitter(*m_services, "frost", get_collider().jumpbox.get_position(), Direction(UND::up), get_collider().jumpbox.get_dimensions(), colors::white, random::range(0, 7));
			} else {
				map.effects.push_back(entity::Effect(*m_services, "roll", get_collider().get_center(), sf::Vector2f{get_collider().physics.apparent_velocity().x * 0.1f, 0.f}));
			}
		}
	}
	if (m_animation_machine.is_state(AnimState::turn_slide) && (p_animatable.animation.get_frame_count() > 2 && p_animatable.animation.get_frame_count() < 6)) { m_services->soundboard.repeat_sound("nani_turn_slide"); }
	if (map.is_frozen() && !is_dead()) {
		if (m_services->ticker.every_x_ticks(180)) { map.spawn_effect(*m_services, "breath", get_collider().get_center() + sf::Vector2f{directions.actual.as_float() * 8.f, -6.f}, {directions.actual.as_float() * 0.2f, -0.1f}); }
		if (m_services->ticker.every_x_ticks(200)) { map.spawn_effect(*m_services, "breath", get_collider().get_center() + sf::Vector2f{directions.actual.as_float() * 8.f, -2.f}, {directions.actual.as_float() * 0.1f, -0.1f}); }
	}

	// camera stuff
	update_camera();

	invincible() ? get_collider().draw_hurtbox.setFillColor(colors::red) : get_collider().draw_hurtbox.setFillColor(colors::blue);
	if (has_death_type(PlayerDeathType::crushed) || has_death_type(PlayerDeathType::annihilated)) { get_collider().physics.gravity = 0.f; }

	// hurtbox and other collision utilities
	auto low_profile = is_in_animation(AnimState::crawl) || is_in_animation(AnimState::crouch) || is_in_animation(AnimState::roll) || is_in_animation(AnimState::slide) || is_in_animation(AnimState::turn_slide);
	low_profile ? hurtbox.set_dimensions(sf::Vector2f{12.f, 12.f}) : hurtbox.set_dimensions(sf::Vector2f{12.f, 26.f});
	low_profile ? hurtbox.set_position(get_collider().hurtbox.get_position() + sf::Vector2f{0.f, 4.f}) : hurtbox.set_position(get_collider().hurtbox.get_position() - sf::Vector2f{0.f, 10.f});
	waterbox.set_position(get_collider().get_center() - sf::Vector2f{1.f, 1.f});
	m_corner_sensor.left.set_position(get_collider().bounding_box.vertices[0] + sf::Vector2f{0.f, -8.f});
	m_corner_sensor.right.set_position(get_collider().bounding_box.vertices[1] + sf::Vector2f{0.f, -8.f});
	map.overlaps_corner(m_corner_sensor.left, LR::left) && directions.input.left() ? m_corner_sensor.left.activate() : m_corner_sensor.left.deactivate();
	map.overlaps_corner(m_corner_sensor.right, LR::right) && directions.input.right() ? m_corner_sensor.right.activate() : m_corner_sensor.right.deactivate();

	get_collider().set_flag(shape::ColliderFlags::sinking, has_death_type(PlayerDeathType::drowned));

	if (get_collider().has_flag_set(shape::ColliderFlags::submerged)) {
		map.set_target_balance(0.f, audio::BalanceTarget::music);
		map.set_target_balance(0.f, audio::BalanceTarget::ambience);
	}
	if (hurt_cooldown.running()) {
		map.set_target_balance(0.f, audio::BalanceTarget::music);
		map.set_target_balance(0.f, audio::BalanceTarget::ambience);
	}
	update_direction();
	controller.update(*m_services, map, *this);
	if (has_flag_set(PlayerFlags::dogfight)) {
		set_direction(Direction{LR::left});
		controller.set_direction(Direction{LR::left});
		controller.set_last_requested_direction(Direction{LR::left});
	}
	if (get_collider().hit_ceiling_ramp()) { controller.flush_ability(); }
	if (m_animation_machine.is_state(AnimState::between_push) || m_animation_machine.is_state(AnimState::push)) { controller.set_crouching(false); }
	controller.is_crouching() ? get_collider().flags.movement.set(shape::Movement::crouching) : get_collider().flags.movement.reset(shape::Movement::crouching);
	if (!controller.is(AbilityType::jump)) { get_collider().flags.movement.reset(shape::Movement::jumping); }

	// do this elsehwere later
	if (get_collider().flags.state.test(shape::State::just_landed)) {
		auto below_point = get_collider().get_below_point();
		auto val = map.get_tile_value_at_position(below_point);
		if (val == 0) {
			below_point = get_collider().get_below_point(-1);
			val = map.get_tile_value_at_position(below_point);
		}
		if (val == 0) {
			below_point = get_collider().get_below_point(1);
			val = map.get_tile_value_at_position(below_point);
		}
		if (!had_special_death()) { m_services->soundboard.play_step(val, map.get_style_id(), true); }
	}
	get_collider().flags.state.reset(shape::State::just_landed);

	// materials
	get_collider().set_flag(shape::ColliderFlags::in_goo, has_flag_set(PlayerFlags::in_goo));
	reset_flag(PlayerFlags::in_goo);
	// if (get_collider().has_flag_set(shape::ColliderFlags::on_ice) && controller.is(AbilityType::jump)) { apply_impulse(sf::Vector2f{get_collider().physics.actual_speed() * 0.5f, 0.f} * directions.movement.as_float()); }

	// encumbered
	get_collider().set_flag(shape::ColliderFlags::encumbered, has_flag_set(PlayerFlags::encumbered));
	set_flag(PlayerFlags::encumbered, false);

	// lighting
	auto light_target = get_collider().get_center() + sf::Vector2f{controller.direction.as_float() * light_offset_v, 0.f};
	m_lighting.steering.seek(m_lighting.physics, light_target, 0.0052f);
	m_lighting.steering.smooth_random_walk(m_lighting.physics, 0.0041f, 64.f);
	m_lighting.physics.simple_update();

	// check direction switch
	directions.desired = controller.last_requested_direction();
	if ((m_animation_machine.is_state(AnimState::push) || m_animation_machine.is_state(AnimState::between_push)) && directions.input.left_or_right()) {
		directions.desired = directions.input.flipped();
		controller.set_last_requested_direction(directions.desired);
	}
	controller.direction.lnr = directions.desired.lnr;
	update_weapon(map);

	if (hotbar) { hotbar.value().switch_weapon(*m_services, static_cast<int>(controller.arms_switch())); }
	update_animation();
	update_sprite();
	walk();
	if (!controller.moving() && (!force_cooldown.running() || get_collider().world_grounded())) { get_collider().physics.acceleration.x = 0.0f; }

	// weapon
	if (controller.is(AbilityType::walljump) && controller.is_ability_active()) { accumulated_forces.push_back({controller.get_ability_force() * controller.get_ability_direction().as_float(), 0.f}); }
	if (controller.is(AbilityType::corner_flip) && controller.is_ability_active()) { apply_impulse({controller.get_ability_force() * controller.get_ability_direction().as_float(), 0.f}); }
	if (controller.shot() || controller.arms_switch()) { m_animation_machine.idle_timer.start(); }
	if (has_flag_set(PlayerFlags::impart_recoil) && arsenal) {
		if (controller.direction.und == UND::down) {
			accumulated_forces.push_back({0.f, -equipped_weapon().get_recoil()});
			if (get_collider().physics.actual_velocity().y > 0.f) {
				get_collider().physics.acceleration.y *= 0.8f;
				get_collider().physics.velocity.y *= 0.8f;
			}
		}
		if (controller.direction.und == UND::up) { accumulated_forces.push_back({0.f, equipped_weapon().get_recoil()}); }
		set_flag(PlayerFlags::impart_recoil, false);
	}
	auto crouch_offset = sf::Vector2f{controller.direction.as_float() * 12.f, 10.f};
	m_weapon_socket = m_animation_machine.is_state(AnimState::crawl) || m_animation_machine.is_state(AnimState::crouch) ? get_collider().get_center() + crouch_offset : get_collider().get_center();

	force_cooldown.update();
	if (get_collider().has_horizontal_collision()) {
		NANI_LOG_DEBUG(m_logger, "momentum coll!");
		accumulated_momentum.clear();
	}
	for (auto& force : accumulated_forces) { get_collider().physics.apply_force(force); }
	auto sum = 0.f;
	for (auto& force : accumulated_momentum) {
		get_collider().physics.apply_force(force);
		auto fric = get_collider().grounded() ? 0.985f : 0.985f;
		if (((controller.moving_left() && force.x < 0.f) || (controller.moving_right() && force.x > 0.f)) && !get_collider().grounded()) { fric = 0.992f; }
		force = force.componentWiseMul({fric, 0.95f});
		sum += force.lengthSquared();
	}
	if (controller.is(AbilityType::roll) || controller.is(AbilityType::dash)) { accumulated_momentum.clear(); }
	if (sum < constants::small_value) { accumulated_momentum.clear(); }
	accumulated_forces.clear();
	get_collider().physics.impart_momentum();
	if (controller.moving() || get_collider().has_horizontal_collision() || get_collider().flags.external_state.test(shape::ExternalState::vert_world_collision) || get_collider().world_grounded()) {
		get_collider().physics.forced_momentum = {};
	}
	auto switched = directions.movement.lnr != controller.direction.lnr || !controller.moving();
	if (get_collider().has_horizontal_collision() || get_collider().flags.external_state.test(shape::ExternalState::vert_world_collision) || get_collider().world_grounded() || switched || grounded()) {
		get_collider().physics.forced_acceleration = {};
	}

	health.update();
	health_indicator.update(*m_services, get_collider().physics.position);
	orb_indicator.update(*m_services, get_collider().physics.position);
	if (orb_indicator.active()) { health_indicator.shift(); }
	update_invincibility();
	if (controller.is_dashing() && m_services->ticker.every_x_ticks(8)) { map.spawn_emitter(*m_services, "dash", get_collider().get_center() - sf::Vector2f{0.f, 4.f}, get_actual_direction(), sf::Vector2f{8.f, 8.f}); }
	if (controller.is(AbilityType::dive) && m_services->ticker.every_x_ticks(64) && get_collider().has_flag_set(shape::ColliderFlags::submerged)) {
		map.spawn_emitter(*m_services, "bubble", get_collider().get_center(), Direction{UND::up}, sf::Vector2f{8.f, 8.f});
	}

	update_antennae();

	if (piggybacker) { piggybacker->update(*m_services, *this); }

	if (is_dead()) {
		for (auto& a : antennae) { a->get_collider().set_attribute(shape::ColliderAttributes::no_map_collision, false); }
	}

	// step sounds
	if (m_services->in_game()) {
		if (m_animation_machine.stepped() && abs(get_collider().physics.velocity.x) > 2.5f) {
			m_services->soundboard.play_step(map.get_tile_value_at_position(get_collider().get_below_point()), map.get_style_id());
			if (map.get_style_id() == 8) { map.spawn_effect(*m_services, "worm_steps", get_collider().get_bottom()); }
		}
	}
	Mobile::post_update(*m_services, map, *this);
	if (m_headgear) { m_headgear->update(p_animatable.get_frame()); }
	if (m_scarf) { m_scarf->update(*m_services, map, *this); }
}

void Player::frame_update() {
	m_camera.camera.frame_update();
	if (m_services->ticker.every_x_frames(4)) { m_hurt_effect.timer.update(); }
}

void Player::simple_update() {
	handle_turning();
	p_animatable.tick();
	m_animation_machine.update();
	update_sprite();
	update_antennae();
	m_piggyback_socket = m_sprite_position + sf::Vector2f{-8.f * directions.actual.as_float(), -16.f};
	if (piggybacker) { piggybacker->update(*m_services, *this); }
	update_weapon_simple();
	set_flag(PlayerFlags::special_render, false);
	refresh_headgear();
	if (m_headgear) { m_headgear->update(p_animatable.get_frame()); }
	update_camera();
}

void Player::render(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam) {

	if (p_animatable.animation.get_frame() == 182) { sprite_offset += sf::Vector2f{0.f, 4.f}; }
	m_sprite_position = collider.has_value() ? get_collider().get_position() + sprite_offset : m_sprite_position;
	m_sprite_position.x += directions.actual.left() ? -1.f : 1.f;
	if (m_sprite_shake.get() % 10 == 0) { m_shake_offset = random::vector_float(-4.f, 4.f); }
	if (!m_sprite_shake.running()) { m_shake_offset = {}; }
	m_sprite_position += m_shake_offset;
	if (p_animatable.get_frame() == 181) { m_sprite_position.y += 10.f; }
	if (p_animatable.get_frame() == 182) { m_sprite_position.y += 4.f; }
	if (p_animatable.get_frame() == 79) { m_sprite_position.y += 6.f; }
	p_animatable.set_position(m_sprite_position - cam);
	m_sprite_overlay.set_position(m_sprite_position - cam);
	sprite_offset = default_sprite_offset_v;

	// handle special render
	set_flag(PlayerFlags::special_render, false);
	m_sprite_overlay.set_channel(0);
	m_sprite_overlay.set_frame(p_animatable.get_frame());
	m_sprite_overlay.set_scale(p_animatable.get_scale());
	if (is_intangible() && svc.in_game()) {
		set_flag(PlayerFlags::special_render, true);
		int value = 2 + (std::min(19, static_cast<int>(health.invincibility.get_quadratic_normalized() * 20)) % 2);
		m_sprite_overlay.set_channel(value);
	}

	if (has_death_type(PlayerDeathType::crushed) || has_death_type(PlayerDeathType::swallowed) || has_death_type(PlayerDeathType::fallen) || has_death_type(PlayerDeathType::annihilated)) { return; }
	if (has_death_type(PlayerDeathType::drowned)) { p_animatable.set_color(colors::blue); }
	if (piggybacker && !has_flag_set(PlayerFlags::in_reward_sequence)) { piggybacker->render(svc, win, cam); }

	if (consume_flag(PlayerFlags::dir_switch)) { p_animatable.scale({-1.f, 1.f}); }

	if (arsenal && hotbar && collider.has_value()) { get_collider().flags.general.set(shape::General::complex); }

	if (debug::is_debug()) {
		win.draw(p_animatable);
		sf::RectangleShape box{};
		box.setFillColor(sf::Color::Transparent);
		box.setOutlineColor(colors::red);
		box.setOutlineThickness(-2.f);
		box.setPosition(hurtbox.get_position() - cam);
		box.setSize(hurtbox.get_dimensions());
		win.draw(box);
		box.setFillColor(sf::Color::Transparent);
		box.setOutlineColor(colors::bright_purple);
		box.setOutlineThickness(-1);
		box.setPosition(distant_vicinity.get_position() - cam);
		box.setSize(distant_vicinity.get_dimensions());
		win.draw(box);
		if (has_collider()) {
			if (get_collider().walljumper) {
				get_collider().has_flag_set(shape::ColliderFlags::left_walljump) ? box.setFillColor(sf::Color{255, 100, 0, 20}) : box.setFillColor(sf::Color::Transparent);
				get_collider().has_flag_set(shape::ColliderFlags::left_walljump) ? box.setOutlineColor(colors::bright_orange) : box.setOutlineColor(colors::pioneer_dark_red);
				box.setOutlineThickness(-0.5f);
				box.setPosition(get_collider().walljumper->left.get_position() - cam);
				box.setSize({get_collider().walljumper->get_dimensions().x * 0.5f, get_collider().walljumper->get_dimensions().y});
				win.draw(box);
				get_collider().has_flag_set(shape::ColliderFlags::right_walljump) ? box.setFillColor(sf::Color{255, 100, 0, 20}) : box.setFillColor(sf::Color::Transparent);
				get_collider().has_flag_set(shape::ColliderFlags::right_walljump) ? box.setOutlineColor(colors::bright_orange) : box.setOutlineColor(colors::pioneer_dark_red);
				box.setOutlineThickness(-0.5f);
				box.setPosition(get_collider().walljumper->right.get_position() - cam);
				box.setSize({get_collider().walljumper->get_dimensions().x * 0.5f, get_collider().walljumper->get_dimensions().y});
				win.draw(box);
			}
			// camera control debug
			sf::RectangleShape camera_target{};
			camera_target.setFillColor(colors::pioneer_red);
			camera_target.setSize({4.f, 4.f});
			camera_target.setOrigin({20.f, 20.f});
			camera_target.setPosition(m_camera.target_point + get_collider().get_center() - cam);
			win.draw(camera_target);
			camera_target.setOutlineColor(colors::mythic_green);
			camera_target.setOutlineThickness(-6.f);
			camera_target.setFillColor(colors::transparent);
			camera_target.setPosition(svc.window->f_center_screen());
			win.draw(camera_target);
			camera_target.setFillColor(colors::blue);
			camera_target.setSize({40.f, 40.f});
			camera_target.setPosition(m_ear.physics.position - cam);
			win.draw(camera_target);
			get_collider().render(win, cam);
		}
		m_corner_sensor.left.render(win, cam);
		m_corner_sensor.right.render(win, cam);
	} else if (debug::is_production()) {
		if (antennae.size() > 1) { antennae[1]->render(svc, win, cam, 1); }
		auto& drawable = has_flag_set(PlayerFlags::special_render) ? m_sprite_overlay : p_animatable;
		if (has_flag_set(PlayerFlags::flat_shaded)) {
			auto const mode = counters.toxicity.get() > 0.1f ? LightBlendMode::normal : LightBlendMode::screen;
			m_flat_shader.submit(win, drawable.get_sprite(), mode);
		} else {
			win.draw(drawable);
		}
		++debug::draw_calls;
		if (antennae.size() > 1) { antennae[0]->render(svc, win, cam, 1); }
	} else if (debug::is_greyblock()) {
		sf::RectangleShape box{};
		box.setFillColor(colors::pioneer_mid_red);
		box.setOutlineColor(colors::red);
		box.setOutlineThickness(-2.f);
		box.setPosition(hurtbox.get_position() - cam);
		box.setSize(hurtbox.get_dimensions());
		win.draw(box);
		if (has_collider()) { get_collider().render(win, cam); }
	}

	if (arsenal && hotbar) {
		if (has_flag_set(PlayerFlags::show_weapon) && !has_flag_set(PlayerFlags::in_reward_sequence)) { equipped_weapon().render(svc, win, cam); }
	}

	if (has_flag_set(PlayerFlags::holding_item)) {
		if (m_currently_held_item) {
			auto offset = sf::Vector2f{8.f, 0.f};
			if (is_in_animation(AnimState::drink)) {
				offset = sf::Vector2f{8.f, -4.f};
				m_currently_held_item->set_rotation(directions.actual.left() ? sf::degrees(90) : sf::degrees(-90));
			}
			auto where = get_collider().get_center() - cam + offset * directions.actual.as_float();
			m_currently_held_item->render(win, where);
		}
	}
	if (m_headgear) {
		m_headgear->set_scale(p_animatable.get_sprite().getScale());
		m_headgear->render(win, p_animatable.get_window_position());
	}
	if (m_scarf) { m_scarf->render(svc, win, cam); }

	// light debug
	auto lightpos = sf::RectangleShape{{2.f, 2.f}};
	lightpos.setOrigin({1.f, 1.f});
	lightpos.setFillColor(colors::pioneer_red);
	lightpos.setPosition(get_lantern_position() - cam);
	// win.draw(lightpos);
}

void Player::render(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam, sf::Vector2f forced_position) {
	p_animatable.set_position(forced_position - cam);
	auto& drawable = has_flag_set(PlayerFlags::special_render) ? m_sprite_overlay : p_animatable;
	if (has_flag_set(PlayerFlags::flat_shaded)) {
		m_flat_shader.submit(win, drawable.get_sprite());
	} else {
		win.draw(drawable);
	}
	// set_flag(PlayerFlags::flat_shaded, false);
}

void Player::render_indicators(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam) {
	if (had_special_death()) { return; }
	health_indicator.render(svc, win, cam);
	orb_indicator.render(svc, win, cam);
	if (get_collider().has_flag_set(shape::ColliderFlags::submerged) || !m_air_supply.full()) { m_air_supply_bar.render(win, cam); }
}

void Player::assign_texture(sf::Texture& tex) { p_animatable.set_texture(tex); }

void Player::start_tick() {
	if (collider.has_value()) { get_collider().flags.external_state.reset(shape::ExternalState::grounded); }
	controller.stop_walking_autonomously();
}

void Player::end_tick() {
	controller.clean();
	set_flag(PlayerFlags::disable_abilities, false);
	flags.triggers = {};
}

void Player::purchase(int amount) {
	give_drop(item::DropType::orb, -amount);
	m_services->soundboard.play_sound("vendor_sale");
}

void Player::give_bonus_health(int amount) {
	health.refill();
	health.add_bonus(static_cast<float>(amount));
	set_flag(PlayerFlags::bonus_health_added);
}

void Player::set_invincible(int time) { health.set_invincible(time); }

void Player::turn() {
	if (has_flag_set(PlayerFlags::dogfight)) { return; }
	auto to_dir = get_actual_direction().right() ? SimpleDirection{LR::left} : SimpleDirection{LR::right};
	controller.set_direction(Direction{to_dir});
}

void Player::update_animation() {
	if (!collider.has_value()) { return; }
	if (has_flag_set(PlayerFlags::cutscene)) {
		handle_turning();
		m_animation_machine.update();
		return;
	}
	m_sprite_shake.update();
	set_flag(PlayerFlags::show_weapon);
	set_flag(PlayerFlags::no_turn, false);

	if (grounded()) {

		if (controller.inspecting()) { m_animation_machine.request(AnimState::inspect); }
		if (!(m_animation_machine.is_state(AnimState::land) || m_animation_machine.is_state(AnimState::rise))) {
			if (controller.nothing_pressed() && !controller.is_dashing() && !(m_animation_machine.is_state(AnimState::inspect)) && !(m_animation_machine.is_state(AnimState::sit))) { m_animation_machine.request(AnimState::idle); }
			if (controller.moving() && !controller.is_dashing() && !controller.sprinting()) { m_animation_machine.request(AnimState::run); }
			if (controller.moving() && controller.sprinting() && !controller.is_dashing()) { m_animation_machine.request(AnimState::sprint); }
			if (abs(get_collider().physics.velocity.x) > thresholds.stop && !controller.moving()) { m_animation_machine.request(AnimState::stop); }
			if (hotbar && arsenal) {
				if (controller.has_flag_set(PlayerControllerFlags::shot_weapon) && equipped_weapon().can_shoot()) { m_animation_machine.request(AnimState::shoot); }
			}
			if (controller.moving()) {
				if (get_collider().has_left_wallslide_collision() && controller.horizontal_movement() < 0.f) { cooldowns.push.update(); }
				if (get_collider().has_right_wallslide_collision() && controller.horizontal_movement() > 0.f) { cooldowns.push.update(); }
			}
			bool skip_turn = false;
			if ((get_collider().has_right_wallslide_collision() || get_collider().has_left_wallslide_collision()) && cooldowns.push.is_complete()) {
				auto other_way = (get_collider().has_right_wallslide_collision() && directions.actual.right()) || (get_collider().has_left_wallslide_collision() && directions.actual.left());
				auto push_right = get_collider().has_right_wallslide_collision() && controller.moving_right();
				auto push_left = get_collider().has_left_wallslide_collision() && controller.moving_left();
				if (push_left || push_right) {
					auto flip_me = (push_left && directions.actual.left()) || (push_right && directions.actual.right());
					flip_me ? m_animation_machine.request(AnimState::between_push) : m_animation_machine.request(AnimState::push);
					skip_turn = true;
				}
			}
			if (!skip_turn) { handle_turning(); }
		}
	} else {
		if (get_collider().physics.apparent_velocity().y > -thresholds.suspend && get_collider().physics.apparent_velocity().y < thresholds.suspend && !controller.is_wallsliding() && !controller.is_walljumping()) {
			get_collider().has_flag_set(shape::ColliderFlags::in_water) && !has_flag_set(PlayerFlags::heavy) ? m_animation_machine.request(AnimState::swim) : m_animation_machine.request(AnimState::suspend);
		}
	}

	if (get_collider().physics.apparent_velocity().y > thresholds.suspend && !grounded()) { m_animation_machine.request(AnimState::fall); }

	if (controller.get_ability_animation() && controller.is_ability_active() && controller.is_animation_request()) { m_animation_machine.request(*controller.get_ability_animation()); }

	// if (!hotbar) {
	// melee attacks out of scope for now
	// if (controller.has_flag_set(PlayerControllerFlags::shot_weapon)) { m_animation_machine.request(AnimState::melee_front_kick); }
	// }

	if (m_animation_machine.is_state(AnimState::sit)) { set_flag(PlayerFlags::show_weapon, false); }
	if (controller.inspecting()) { m_animation_machine.request(AnimState::inspect); }
	if (controller.is_crouching() && grounded()) { controller.moving() ? m_animation_machine.request(AnimState::crawl) : m_animation_machine.request(AnimState::crouch); }

	if (hurt_cooldown.running()) { m_animation_machine.request(AnimState::hurt); }
	if (is_stunned()) { m_animation_machine.request(AnimState::stun); }
	if (is_knocked_over()) { m_animation_machine.request(AnimState::knock_over); }

	if (consume_flag(PlayerFlags::sleep)) { m_animation_machine.request(AnimState::sleep); }
	if (consume_flag(PlayerFlags::wake_up)) { m_animation_machine.request(AnimState::wake_up); }

	if (is_dead() && !has_death_type(PlayerDeathType::frozen)) {
		has_death_type(PlayerDeathType::drowned) ? m_animation_machine.request(AnimState::drown) : m_animation_machine.request(AnimState::die);
		set_flag(PlayerFlags::show_weapon, false);
	}
	if (has_death_type(PlayerDeathType::frozen)) { p_animatable.pause(); }

	if (has_flag_set(PlayerFlags::holding_item)) { set_flag(PlayerFlags::show_weapon, false); }

	if (has_flag_set(PlayerFlags::in_reward_sequence)) { m_animation_machine.request(AnimState::hover); }

	m_animation_machine.update();
}

void Player::update_sprite() {
	if (has_collider()) {
		if (!grounded() || controller.is_dashing()) {
			if (directions.desired != directions.actual) { request_flip(); }
		}
	} else {
		if (directions.desired != directions.actual) { request_flip(); }
	}

	p_animatable.set_texture(texture_updater.get_dynamic_texture());
}

void Player::handle_turning() {
	if (has_flag_set(PlayerFlags::no_turn)) { return; }
	if (m_animation_machine.is_state(AnimState::sharp_turn) || m_animation_machine.is_state(AnimState::turn)) { return; }
	if (directions.desired != directions.actual) {
		if (has_collider()) {
			std::abs(get_collider().physics.velocity.x) > thresholds.quick_turn ? m_animation_machine.request(AnimState::sharp_turn) : m_animation_machine.request(AnimState::turn);
		} else {
			m_animation_machine.request(AnimState::turn);
		}
	}
}

void Player::flash_sprite() {
	auto flash_rate = 30;
	(health.invincibility.get() / flash_rate) % 2 == 0 ? p_animatable.set_color(colors::red) : p_animatable.set_color(colors::blue);
}

void Player::set_idle() {
	m_animation_machine.force(AnimState::idle, "idle");
	m_animation_machine.state_function = std::bind(&PlayerAnimation::update_idle, &m_animation_machine);
}

void Player::set_sitting() {
	if (is_in_animation(AnimState::sit)) { return; }
	m_animation_machine.force(AnimState::sit, "sit");
	m_animation_machine.state_function = std::bind(&PlayerAnimation::update_sit, &m_animation_machine);
}

void Player::set_jumping() {
	m_animation_machine.force(AnimState::rise, "rise");
	m_animation_machine.state_function = std::bind(&PlayerAnimation::update_rise, &m_animation_machine);
	get_collider().physics.acceleration.y = -8.f;
}

void Player::set_slow_walk() {
	m_animation_machine.force(AnimState::slow_walk, "slow_walk");
	m_animation_machine.state_function = std::bind(&PlayerAnimation::update_slow_walk, &m_animation_machine);
}

void Player::set_knocked_over() {
	m_animation_machine.force(AnimState::knock_over, "knock_over");
	m_animation_machine.state_function = std::bind(&PlayerAnimation::update_knock_over, &m_animation_machine);
}

void Player::set_sleeping(bool on_floor) {
	if (!on_floor) {
		m_animation_machine.force(AnimState::sleep, "sleep");
		m_animation_machine.state_function = std::bind(&PlayerAnimation::update_sleep, &m_animation_machine);
		p_animatable.animation.set_frame(3);
	} else {
		m_animation_machine.force(AnimState::unconscious, "unconscious");
		m_animation_machine.state_function = std::bind(&PlayerAnimation::update_unconscious, &m_animation_machine);
	}
}

void Player::set_dogfight() {
	m_animation_machine.force(AnimState::dogfight, "dogfight");
	m_animation_machine.state_function = std::bind(&PlayerAnimation::update_dogfight, &m_animation_machine);
}

void Player::stall_idle_timer() { m_animation_machine.idle_timer.start(); }

void Player::flat_shade(sf::Color color) {
	set_flag(PlayerFlags::flat_shaded);
	m_flat_shader.finalize(color);
}

void Player::set_hurt() {
	m_animation_machine.force(AnimState::hurt, "hurt");
	m_animation_machine.state_function = std::bind(&PlayerAnimation::update_hurt, &m_animation_machine);
}

void Player::set_direction(Direction to) {
	Mobile::set_direction(to);
	controller.set_direction(to);
}

void Player::piggyback(int id) {
	if (!piggybacker) {
		piggybacker.emplace(*m_services, *m_services->data.get_npc_label_from_id(id), get_center());
	} else {
		piggybacker.reset();
	}
}

void Player::add_toxicity(float amount) { counters.toxicity.update(amount); }

void Player::add_chill(float amount) { counters.chill.update(amount); }

void Player::refresh_headgear() {
	auto const alive = !is_dead();
	auto const has_gas_mask = has_item_equipped("gas_mask") && alive;
	auto const has_scarf = catalog.wardrobe.has_hairstyle(ApparelHairstyle::scarf) && alive;

	if (has_gas_mask) { m_services->soundboard.repeat_sound("gas_mask_breathing", 888U, {}, health.is_critical() ? 0.7f : 1.f); }

	auto const desired_id = has_scarf ? 7 : has_gas_mask ? 0 : -1;
	auto const desired_variant = has_scarf ? 0 : 1;

	if (desired_id < 0) {
		m_headgear.reset();
	} else if (!m_headgear || m_headgear->id != desired_id) {
		m_headgear.emplace(*m_services, desired_id, desired_variant);
	}

	if (!has_scarf) { m_scarf.reset(); }
}

auto Player::has_weapon(std::string_view tag) const -> bool {
	if (!arsenal) { return false; }
	return arsenal->has(tag);
}

auto Player::get_camera_focus_point() const -> sf::Vector2f { return collider.value().get().has_collider() ? collider.value().get().get_reference().get_center() + m_camera.target_point : sf::Vector2f{}; }

auto Player::get_item_count(std::string_view tag) -> int {
	if (auto item = catalog.inventory.find_item_stack(tag)) { return item->quantity; }
	return 0;
}

bool Player::is_intangible() const { return has_flag_set(PlayerFlags::intangible); }

bool Player::is_swimming() const { return !has_flag_set(PlayerFlags::heavy) && get_collider().has_flag_set(shape::ColliderFlags::submerged); }

auto Player::can_be_stunned() const -> bool { return !is_stunned() && !cooldowns.stun_immunity.running(); }

auto Player::on_water_surface() const -> bool { return (get_collider().has_flag_set(shape::ColliderFlags::in_water) || cooldowns.water_exit.running()) && !get_collider().has_flag_set(shape::ColliderFlags::submerged); }

auto Player::get_roll_multiplier() const -> float { return has_item_equipped("athletic_band") ? 15.f : 13.f; }

auto Player::get_kick_damage() const -> float { return has_item_equipped("shoe_spikes") ? 12.f : 4.f; }

auto Player::get_arm_strength() const -> float { return has_item_equipped("can_of_beans") ? 2.f : 1.f; }

auto Player::has_magnet() const -> bool { return has_item_equipped("magnet") || has_flag_set(player::PlayerFlags::dogfight); }

void Player::set_position(sf::Vector2f new_pos, bool centered) {
	sf::Vector2f offset{};
	offset.x = centered ? get_collider().dimensions.x * 0.5f : 0.f;
	m_sprite_position = new_pos;
	get_collider().physics.position = new_pos - offset;
	get_collider().sync_components();
	controller.flush_ability();
	get_collider().physics.zero();
	accumulated_forces.clear();
	accumulated_momentum.clear();
	update_direction();
	sync_antennae();
	health_indicator.set_position(new_pos);
	orb_indicator.set_position(new_pos);
	m_ear.physics.position = new_pos;
	m_lighting.physics.position = get_collider().get_center() + sf::Vector2f{controller.direction.as_float() * light_offset_v, 0.f};
	if (arsenal && hotbar) { equipped_weapon().force_position(m_weapon_socket); }
}

void Player::lerp_to_position(sf::Vector2f new_pos, float dt, float speed) {
	if (!has_collider()) { return; }
	auto const current_pos = get_collider().get_center();
	auto const t = 1.f - std::exp(-speed * dt);
	auto const lerped_pos = current_pos + (new_pos - current_pos) * t;
	set_position(lerped_pos, true);
}

void Player::set_position_on_grid(sf::Vector2i grid_pos) { set_position(sf::Vector2f{grid_pos} * constants::f_cell_size + sf::Vector2f{0.f, constants::f_cell_vec.y - get_collider().dimensions.y}); }

void Player::set_draw_position(sf::Vector2f const to) {
	m_sprite_position = to;
	m_weapon_socket = to + sf::Vector2f{0.f, 13.f};
	sync_antennae();
	health_indicator.set_position(to);
	orb_indicator.set_position(to);
	if (arsenal && hotbar) { equipped_weapon().force_position(m_weapon_socket); }
}

void Player::freeze_position() {
	set_position(get_collider().physics.previous_position);
	get_collider().physics.zero();
}

void Player::shake_sprite() { m_sprite_shake.start(); }

void Player::update_direction() {
	if (has_flag_set(PlayerFlags::dogfight)) {
		set_direction(Direction{LR::left});
		return;
	}
	directions.movement.lnr = get_collider().physics.apparent_velocity().x > 0.f ? LNR::right : LNR::left;
	if (controller.facing_left()) {
		anchor_point = {get_collider().physics.position.x + get_collider().bounding_box.get_dimensions().x / 2 - ANCHOR_BUFFER, get_collider().physics.position.y + get_collider().bounding_box.get_dimensions().y / 2};
	} else if (controller.facing_right()) {
		anchor_point = {get_collider().physics.position.x + get_collider().bounding_box.get_dimensions().x / 2 + ANCHOR_BUFFER, get_collider().physics.position.y + get_collider().bounding_box.get_dimensions().y / 2};
	} else {
		anchor_point = {get_collider().physics.position.x + get_collider().bounding_box.get_dimensions().x / 2, get_collider().physics.position.y + get_collider().bounding_box.get_dimensions().y / 2};
	}
}

void Player::update_camera() {
	auto skew = 120.f;
	auto camx = directions.input.as_float() * 32.f + skew * m_services->input_system.analog(input::AnalogAction::pan).x;
	auto vert = m_services->input_system.is_gamepad() ? m_services->input_system.analog(input::AnalogAction::pan).y : controller.vertical_movement();
	m_camera.target_point = sf::Vector2f{camx, skew * vert};
	auto force_multiplier = 1.f;
	if (controller.is_dashing() || controller.sprint_held()) {
		force_multiplier = 1.f;
		m_camera.target_point = sf::Vector2f{camx, 0.f};
	}
	auto focus = sf::Vector2f{};
	if (has_collider() && m_map.has_value()) {
		focus = get_camera_focus_point();
		m_camera.target_point += (get_collider().physics.actual_velocity()).componentWiseMul({40.f, 20.0f});
	} else {
		focus = m_services->camera_controller.get_position();
	}

	if (m_services->camera_controller.is_owned_by(graphics::CameraOwner::player)) {
		if (auto const anchor = m_services->camera_controller.get_anchor_position()) {
			constexpr float anchor_strength = 0.75f;
			auto const influence = std::min(m_services->camera_controller.get_anchor_weight(), 1.f) * anchor_strength;
			focus += (*anchor - focus) * influence;
		}

		m_camera.camera.center(focus, force_multiplier);
	}
	if (m_services->camera_controller.is_owned_by(graphics::CameraOwner::system)) { m_camera.camera.center(m_services->camera_controller.get_position()); }
	m_camera.camera.update(*m_services);
}

void Player::update_weapon(world::Map& map) {
	auto busy = false;
	if (is_dead()) { busy = true; }
	if (is_busy()) { busy = true; }
	if (controller.restricted()) { busy = true; }
	if (m_animation_machine.is_state(AnimState::sleep) || m_animation_machine.is_state(AnimState::unconscious)) { busy = true; }
	if (has_flag_set(PlayerFlags::console_open)) { busy = true; }
	if (has_flag_set(PlayerFlags::cutscene)) { busy = true; }
	if (has_flag_set(PlayerFlags::holding_item)) {
		if (fire_weapon() && m_currently_held_item) { use_item(); }
		busy = true;
	}
	if (!arsenal) { return; }
	if (!hotbar) { return; }
	if (equipped_weapon().get_id() == 15) { set_flag(PlayerFlags::encumbered); }
	if (busy) {
		equipped_weapon().set_flag(arms::WeaponFlags::firing, false);
		equipped_weapon().set_flag(arms::WeaponFlags::charging, false);
		equipped_weapon().set_flag(arms::WeaponFlags::released, controller.has_flag_set(PlayerControllerFlags::released_weapon));
	} else if (fire_weapon()) {
		m_services->stats.player.bullets_fired.update();
		if (equipped_weapon().multishot()) {
			for (int i = 0; i < equipped_weapon().get_multishot(); ++i) { map.spawn_projectile_at(*m_services, equipped_weapon(), equipped_weapon().get_barrel_point()); }
		} else {
			equipped_weapon().shoot(*m_services, map);
		}
		if (!equipped_weapon().automatic() && !equipped_weapon().is_chargeable()) { controller.set_shot(false); }
	}
	controller.set_arsenal(hotbar.has_value());
	// update all weapons in loadout to avoid unusual behavior upon weapon switching
	for (auto& weapon : arsenal.value().get_loadout()) {
		hotbar->has(weapon->get_tag()) ? weapon->set_hotbar() : weapon->set_reserved();
		auto dir = controller.is_wallsliding() ? controller.direction.flipped() : controller.direction;
		if (has_flag_set(PlayerFlags::dogfight)) { dir = Direction{LR::left}; }
		weapon->update(*m_services, map, dir);
		weapon->set_position(m_weapon_socket);
		weapon->set_firing_direction(dir);
	}
	if (!busy) {
		equipped_weapon().set_flag(arms::WeaponFlags::firing, controller.has_flag_set(PlayerControllerFlags::firing_weapon));
		equipped_weapon().set_flag(arms::WeaponFlags::charging, controller.has_flag_set(PlayerControllerFlags::firing_weapon));
		equipped_weapon().set_flag(arms::WeaponFlags::released, controller.has_flag_set(PlayerControllerFlags::released_weapon));
	}
}

void Player::update_weapon_simple() {
	if (!arsenal) { return; }
	if (!hotbar) { return; }
	for (auto& weapon : arsenal.value().get_loadout()) {
		auto dir = controller.is_wallsliding() ? controller.direction.flipped() : controller.direction;
		if (has_flag_set(PlayerFlags::dogfight)) { dir = Direction{LR::left}; }
		weapon->tick();
		weapon->set_position(m_weapon_socket);
		weapon->set_orientation(dir);
		weapon->set_firing_direction(dir);
	}
	equipped_weapon().set_flag(arms::WeaponFlags::firing, controller.has_flag_set(PlayerControllerFlags::firing_weapon));
	equipped_weapon().set_flag(arms::WeaponFlags::charging, controller.has_flag_set(PlayerControllerFlags::firing_weapon));
	equipped_weapon().set_flag(arms::WeaponFlags::released, controller.has_flag_set(PlayerControllerFlags::released_weapon));
}

void Player::walk() {
	if (m_animation_machine.is_state(AnimState::slide)) { return; }
	if (m_animation_machine.is_state(AnimState::dash)) { return; }
	if (m_animation_machine.is_state(AnimState::roll)) { return; }
	if (m_animation_machine.is_state(AnimState::sharp_turn)) { get_collider().physics.acceleration.x *= 0.1f; }
	auto const stuck_left = get_collider().has_left_collision() || (get_collider().has_head_collision() && directions.actual.left() && !get_collider().downhill());
	auto const stuck_right = get_collider().has_right_collision() || (get_collider().has_head_collision() && directions.actual.right() && !get_collider().downhill());
	auto speed = grounded() ? physics_stats.x_acc * controller.horizontal_movement() : (physics_stats.x_acc / physics_stats.air_multiplier) * controller.horizontal_movement();
	if (get_collider().has_flag_set(shape::ColliderFlags::on_ice)) { speed *= get_collider().p_physics_properties.ice_inertia; }
	if (counters.chill.get() > 0.1f) { speed *= 1.f - (counters.chill.get() * 0.3f); }
	if (controller.moving_right()) {
		if (!stuck_right) {
			get_collider().physics.acceleration.x = speed;
		} else {
			get_collider().physics.acceleration.x = -speed;
		}
	}
	if (controller.moving_left()) {
		if (!stuck_left) {
			get_collider().physics.acceleration.x = speed;
		} else {
			get_collider().physics.acceleration.x = -speed;
		}
	}
}

void Player::hurt(float amount, bool force) {
	if (health.is_dead()) { return; }
	if (is_intangible()) { return; }
	if (has_flag_set(PlayerFlags::dogfight)) { return; }
	if (!health.invincible() || force) {
		auto const effects = !has_flag_set(PlayerFlags::no_hurt_effects);
		m_hurt_cooldown.start();
		health.inflict(amount, force, !has_flag_set(PlayerFlags::frozen));
		health_indicator.add(-amount);
		get_collider().physics.velocity.y = 0.0f;
		get_collider().physics.acceleration.y += -physics_stats.hurt_acc;
		force_cooldown.start(60);

		auto const systemic = has_flag_set(PlayerFlags::poisoned) || has_flag_set(PlayerFlags::frozen);

		if (effects) {
			m_hurt_effect.timer.start();
			m_hurt_effect.color = has_flag_set(PlayerFlags::poisoned) ? colors::mythic_green : colors::pioneer_black;
			m_hurt_effect.damage = std::min(-health_indicator.get_amount(), 4.f);
			auto tag = has_death_type(PlayerDeathType::swallowed) || has_death_type(PlayerDeathType::drowned) ? "nani_gulp" : cooldowns.stun.started() ? "nani_stun" : systemic ? "nani_gulp" : amount > 1.f ? "nani_double_hurt" : "nani_hurt";
			m_services->soundboard.play_sound(tag);
			m_services->soundboard.play_sound("impact");
			if (health.is_dead() && !is_dead()) {
				m_death_type = PlayerDeathType::normal;
				m_sprite_shake.cancel();
			}
			if (is_stunned() && cooldowns.stun.get_normalized() < 0.9f) { cooldowns.stun.start(4); }
			if (amount > 1.f) {
				if (!health.is_dead()) { m_sprite_shake.start(); }
				m_services->ticker.freeze_frame(3.5f, 4.f);
			} else {
				m_services->ticker.freeze_frame(2.5f, 4.f);
			}
			if (m_map) {
				if (systemic) {
				} else {
					m_map.value()->spawn_emitter(*m_services, "player_blood", get_collider().get_center(), Direction{});
					m_map.value()->spawn_frame_effect(*m_services, "hurt_spark", hurtbox.get_center());
				}
			}
			auto const energy = amount > 1.f ? 0.15f : 0.05f;
			m_services->camera_controller.shake(2, energy, 200, 50);
		}
		if (m_map && !has_flag_set(PlayerFlags::frozen)) { m_map.value()->sound_impact(); }
		hurt_cooldown.start(2);
		set_flag(PlayerFlags::no_hurt_effects, false);

		set_flag(PlayerFlags::poisoned, false);
		set_flag(PlayerFlags::frozen, false);
	}
}

void Player::on_crush(world::Map& map) {
	if (!get_collider().collision_depths) { return; }
	if (get_collider().has_flag_set(shape::ColliderFlags::crushed) && alive()) {
		hurt(max_damage_v, true);
		left_squish.und = get_collider().horizontal_squish() ? UND::up : UND::neutral;
		left_squish.lnr = get_collider().vertical_squish() ? LNR::left : LNR::neutral;
		right_squish.und = get_collider().horizontal_squish() ? UND::down : UND::neutral;
		right_squish.lnr = get_collider().vertical_squish() ? LNR::right : LNR::neutral;
		map.spawn_emitter(*m_services, "player_crush", hurtbox.get_center(), left_squish, get_collider().dimensions);
		map.spawn_emitter(*m_services, "player_crush", hurtbox.get_center(), right_squish, get_collider().dimensions);
		get_collider().collision_depths.reset();
		m_death_type = PlayerDeathType::crushed;
	}
}

void Player::handle_map_collision(world::Map& map) { get_collider().detect_map_collision(map); }

void Player::update_antennae() {
	auto position = m_sprite_position;
	for (auto [i, a] : std::views::enumerate(antennae)) {
		a->attraction_force = physics_stats.antenna_force;
		a->get_collider().physics.set_friction_componentwise({physics_stats.antenna_friction, physics_stats.antenna_friction});
		auto& socket = i == 0 ? m_antenna_sockets.first : m_antenna_sockets.second;
		if (m_animation_machine.get_frame() == 44 || m_animation_machine.get_frame() == 46) {
			socket.y = -19.f;
		} else if (controller.sprinting()) {
			socket.y = -13.f;
		} else if (m_animation_machine.get_frame() == 52) {
			socket.y = -14.f;
		} else if (m_animation_machine.get_frame() == 53) {
			socket.y = -11.f;
		} else if (m_animation_machine.get_frame() == 79) {
			socket.y = 2.f;
		} else if (controller.is_crouching()) {
			socket.y = 2.f;
		} else {
			socket.y = -17.f;
		}
		if (m_animation_machine.get_frame() == 57) { socket.y = -8.f; }
		auto sign = directions.desired.as_float();
		socket.x = i == 0 ? 10.0f * sign : -3.f * sign;

		if (m_animation_machine.get_frame() == 82) { socket.x += controller.facing_right() ? 6.f : -6.f; }
		if (!is_dead()) {
			a->set_target_position(position + socket);
		} else {
			a->demagnetize(*m_services);
		}
		a->update(*m_services);
	}
}

void Player::sync_antennae() {
	auto position = m_sprite_position;
	for (auto [i, a] : std::views::enumerate(antennae)) {
		auto& socket = i == 0 ? m_antenna_sockets.first : m_antenna_sockets.second;
		a->set_position(position + socket);
		a->update(*m_services);
		if (controller.facing_right()) {
			socket.x = i == 0 ? 18.0f : 7.f;
		} else {
			socket.x = i == 0 ? 2.f : 13.f;
		}
	}
}

void Player::apply_impulse(sf::Vector2f impulse) { accumulated_momentum.push_back(impulse); }

void Player::clear_impulses() { accumulated_momentum.clear(); }

void Player::bhop(float const multiplier) {
	auto const sum = std::ranges::fold_left(accumulated_momentum, sf::Vector2f{}, std::plus{});
	accumulated_momentum.clear();
	auto impulse = sum * multiplier;
	impulse.x = std::min(impulse.x, 10.f);
	impulse.y = std::min(impulse.y, 10.f);
	accumulated_momentum.push_back(impulse);
}

void Player::stun(float multiplier) {
	if (is_stunned() || cooldowns.stun_immunity.running() || is_dead()) { return; }
	cooldowns.stun.set_and_start(std::round(static_cast<float>(m_attributes.stun_time) * multiplier));
	m_services->soundboard.play_sound("stun");
	shake_sprite();
	set_flag(PlayerFlags::stunned);
}

void Player::hurt_and_stun(float multiplier) {
	if (is_stunned() || is_dead()) { return; }
	stun(multiplier);
	hurt(1.f, true);
}

void Player::knock_over() {
	set_flag(PlayerFlags::knocked_over);
	m_services->soundboard.play_sound("nani_hurt");
}

void Player::freeze_solid() {
	if (!is_dead()) {
		set_flag(PlayerFlags::frozen);
		set_flag(PlayerFlags::no_hurt_effects);
		hurt(max_damage_v, true);
		m_death_type.emplace(PlayerDeathType::frozen);
		set_flag(PlayerFlags::encased);
	}
}

bool Player::grounded() const { return get_collider().flags.external_state.test(shape::ExternalState::grounded); }

bool Player::fire_weapon() {
	if (!arsenal || !hotbar) { return false; }
	if (controller.shot()) {
		if (equipped_weapon().can_shoot()) {
			if (!equipped_weapon().is_chargeable()) { set_flag(PlayerFlags::impart_recoil); }
			return true;
		} else if (!equipped_weapon().cooling_down()) {
			if (!equipped_weapon().is_chargeable() && equipped_weapon().is_gun()) {
				m_services->soundboard.play_sound("arms_empty");
				if (m_map) { m_map.value()->spawn_effect(*m_services, "spark", equipped_weapon().get_barrel_point()); }
				equipped_weapon().start_cooldown();
				controller.key_map[ControllerInput::shoot] = 0.f;
			}
		}
	}
	return false;
}

void Player::update_invincibility() {
	hurt_cooldown.update();
	if (health.has_flag_set(HealthFlags::hurt)) {
		flash_sprite();
	} else {
		p_animatable.set_color(sf::Color::White);
	}
}

void Player::update_wardrobe() {
	catalog.wardrobe.update(texture_updater);
	wardrobe_widget.update(*this);
}

void Player::start_over() {
	m_death_type.reset();
	m_air_supply.refill();
	health.reset();
	p_animatable.animation.framerate_multiplier = 1.f;
	p_animatable.unpause();
	counters.toxicity.reset();
	counters.chill.reset();
	controller.unrestrict();
	m_services->camera_controller.constrain();
	m_services->camera_controller.set_owner(graphics::CameraOwner::player);
	set_invincible();
	hurt_cooldown.cancel();
	set_flag(PlayerFlags::killed, false);
	set_flag(PlayerFlags::cutscene, false);
	set_flag(PlayerFlags::special_render, false);
	set_flag(PlayerFlags::encased, false);
	m_animation_machine.triggers.reset(AnimTriggers::end_death);
	set_animation_flag(player::AnimTriggers::end_death, false);
	m_animation_machine.post_death.cancel();
	if (has_collider()) { get_collider().collision_depths.emplace(); }
	for (auto& a : antennae) {
		a->get_collider().physics.set_global_friction(physics_stats.antenna_friction);
		a->get_collider().physics.gravity = 0.f;
	}
	sync_antennae();
	catalog.wardrobe.set_palette(m_services->assets.get_texture_modifiable("nani_palette_default"));
	update_wardrobe();
	set_idle();
}

void Player::heal(float amount) { give_drop(item::DropType::heart, amount); }

void Player::give_drop(item::DropType type, float value) {
	if (is_dead()) { return; }
	if (type == item::DropType::heart) {
		health.heal(value);
		health_indicator.add(value);
	}
	if (type == item::DropType::orb) {
		wallet.add(static_cast<int>(value));
		orb_indicator.add(value);
		m_services->stats.treasure.total_orbs_collected.update(static_cast<int>(value));
		if (value == 100) { m_services->stats.treasure.blue_orbs.update(); }
		if (orb_indicator.get_amount() > m_services->stats.treasure.highest_indicator_amount.get_count()) { m_services->stats.treasure.highest_indicator_amount.set(static_cast<int>(orb_indicator.get_amount())); }
	}
	if (type == item::DropType::gem) {
		switch (static_cast<int>(value)) {
		case 0: give_item("rhenite", 1); break;
		case 1: give_item("sapphire", 1); break;
		case 2: give_item("chalcedony", 1); break;
		}
	}
}

void Player::give_item_by_id(int id, int amount) { give_item(m_services->data.item_label_from_id(id), amount); }

void Player::add_to_hotbar(std::string_view tag) {
	if (hotbar) {
		hotbar.value().add(tag);
	} else {
		hotbar = arms::Hotbar(1);
		hotbar.value().add(tag);
	}
}

void Player::remove_from_hotbar(std::string_view tag) {
	if (hotbar) {
		hotbar.value().remove(tag);
		if (hotbar.value().size() < 1) { hotbar = {}; }
	}
}

void Player::set_outfit(std::array<int, static_cast<int>(ApparelType::END)> to_outfit) {
	for (auto i{0}; i < to_outfit.size(); ++i) { catalog.wardrobe.equip(static_cast<ApparelType>(i), to_outfit[i]); }
}

void Player::give_item(std::string_view label, int amount, bool from_save) {
	for (auto i{0}; i < amount; ++i) { catalog.inventory.add_item(m_services->data, label); }
	if (label == "cridium_shard" && !from_save) { set_flag(PlayerFlags::health_increase); }
	if (label == "dog_leash" && !from_save) { m_services->events.set_quest_progression_event.dispatch(5, 0); }
	if (label == "vermite" && !from_save) { m_services->events.set_quest_progression_event.dispatch(3, catalog.inventory.get_quantity("vermite")); }
	if (m_services->data.get_item_json_from_tag(label)["category"].as<int>() == 0 && !from_save) { set_flag(PlayerFlags::ability_acquisition); }
}

void Player::hold_item(int id) {
	set_flag(PlayerFlags::holding_item);
	auto lookup = m_services->data.get_item_json_from_tag(m_services->data.item_label_from_id(id))["origin"][0].as<int>();
	m_currently_held_item.emplace(*m_services, id, lookup);
}

void Player::use_item() {
	// useable items
	if (!m_currently_held_item) { return; }
	switch (m_currently_held_item->id) {
	case 25:
		m_animation_machine.force(AnimState::drink, "drink");
		m_animation_machine.state_function = std::bind(&PlayerAnimation::update_drink, &m_animation_machine);
		break;
	case 27:
		m_animation_machine.force(AnimState::drink, "drink");
		m_animation_machine.state_function = std::bind(&PlayerAnimation::update_drink, &m_animation_machine);
		break;
	}
}

EquipmentStatus Player::equip_item(int const id, int const swapped) {
	auto ret = catalog.inventory.equip_item(id, swapped);

	if (id == 56) {
		if (ret == EquipmentStatus::equipped || ret == EquipmentStatus::swapped) {
			catalog.wardrobe.equip(ApparelType::hairstyle, 1);
		} else {
			catalog.wardrobe.unequip(ApparelType::hairstyle);
		}
		wardrobe_widget.update(*this);
	}

	if (id == 102) {
		set_flag(PlayerFlags::refresh_weapons);
		if (arsenal) {
			for (auto& w : arsenal->get_loadout()) { w->ammo.magazine.add_bonus(1); }
		}
	}

	// Remove the gas mask hairstyle when the item is no longer equipped.
	if (id == 56 && !std::ranges::contains(catalog.inventory.equipped_items_view(), 56)) {
		catalog.wardrobe.unequip(ApparelType::hairstyle);
		wardrobe_widget.update(*this);
	}

	return ret;
}

void Player::reset_flags() {
	flags = {};
	reset_all();
}

void Player::reset_water_flags() {
	if (!has_collider()) { return; }
	get_collider().set_flag(shape::ColliderFlags::in_water, false);
	get_collider().set_flag(shape::ColliderFlags::submerged, false);
}

void Player::total_reset() {
	start_over();
	get_collider().physics.zero();
	reset_flags();
	arsenal = {};
	update_antennae();
	set_flag(PlayerFlags::killed, false);
	set_flag(PlayerFlags::cutscene, false);
	set_idle();
}

void Player::map_reset() {
	if (!m_services->app_flags.test(automa::AppFlags::custom_map_start)) { set_idle(); }
	set_flag(PlayerFlags::killed, false);
	set_flag(PlayerFlags::cutscene, false);
	if (arsenal) { arsenal.value().reset(); }
	health.invincibility.cancel();
	controller.flush_ability();
	if (has_collider()) {
		get_collider().physics.zero();
		force_camera_center();
	}
	accumulated_forces.clear();
	cooldowns.suffocate.start();
}

void Player::exit_water() { cooldowns.water_exit.start(); }

arms::Weapon& Player::equipped_weapon() { return arsenal.value().get_weapon_at(hotbar.value().get_tag()); }

void Player::push_to_loadout(std::string_view tag) {
	if (!arsenal) { arsenal.emplace(*m_services); }
	if (!hotbar) { hotbar.emplace(arms::Hotbar(1)); }
	if (tag == "bryns_gun") {
		m_services->stats.time_trials.bryns_gun = m_services->ticker.in_game_seconds_passed.count();
		auto bg = util::QuestKey{1, 111, 1};
		m_services->quest.process(*m_services, bg);
	}
	if (tag == "gnat") { m_services->data.switch_destructible_state(103); }
	arsenal.value().push_to_loadout(tag);
	hotbar.value().add(tag);
	m_services->stats.player.guns_collected.update();
}

void Player::pop_from_loadout(std::string_view tag) {
	if (!arsenal) { throw std::runtime_error("Cannot pop weapon from empty Arsenal."); }
	if (!hotbar) { throw std::runtime_error("Cannot pop weapon from empty Hotbar."); }
	arsenal.value().pop_from_loadout(tag);
	hotbar.value().remove(tag);
	if (arsenal.value().empty()) {
		arsenal = {};
		hotbar = {};
	}
}

SimpleDirection Player::entered_from() const { return (get_collider().physics.position.x < constants::f_cell_size * 8.f) ? SimpleDirection(LR::right) : SimpleDirection(LR::left); }

void Player::handle_item_logic() {

	// equippable items
	if (has_item("gas_mask")) { m_services->quest_table.set_quest_progression("find_gas_mask", 2, QuestRequirementType::strict); }
	if (has_item_equipped("boxing_glove") && arsenal && hotbar) {
		if (consume_flag(PlayerFlags::hit_target)) { equipped_weapon().reduce_reload_time(0.1f); }
	}
	m_air_supply.set_capacity(has_item_equipped("oxygen_tank") ? 400.f : 100.f, true);
	set_flag(PlayerFlags::heavy, has_item_equipped("diver_boots"));
	has_item_equipped("hoarders_trinket") ? health.set_invincibility(default_invincibility_time_v * 1.3f) : health.set_invincibility(default_invincibility_time_v);
	if (has_item("soda")) { m_services->quest_table.set_quest_progression("carl_soda", 1, QuestRequirementType::loose); }
	if (has_item("screwdriver") && m_services->quest_table.get_quest_progression("pioneer_tech") == 1) { m_services->quest_table.set_quest_progression("pioneer_tech", 2, QuestRequirementType::loose); }
	if (has_item("velvet_rose")) { m_services->quest_table.set_quest_progression("cajole_doug", 2, QuestRequirementType::strict); }
	if (has_weapon("gnat") && has_weapon("wasp")) { m_services->quest_table.set_quest_progression("build_scorpion", 1, QuestRequirementType::loose); }
	if (has_item("golden_tiara") && m_services->quest_table.get_quest_progression("ashtown_bandit") < 5) { m_services->events.set_quest_progression_event.dispatch(23, 5); }
	auto has_bonus_health = health.has_bonus() ? 1 : 0;
	m_services->quest_table.set_quest_progression("bonus_health", has_bonus_health, QuestRequirementType::strict);

	refresh_headgear();

	if (has_item_equipped("flippers")) {
		get_collider().p_physics_properties.water_friction = {0.96, 0.92};
	} else {
		get_collider().p_physics_properties.water_friction = {m_physics_data["properties"]["water_friction"][0].as<float>(), m_physics_data["properties"]["water_friction"][1].as<float>()};
	}
	m_services->quest_table.set_quest_progression("collect_radar_beacons", get_item_count("radar_beacon"), QuestRequirementType::strict);

	// weapon stuff
	if (arsenal && hotbar) {
		auto ammo_additions = 0;
		if (equipped_weapon().get_layout().has_item("extension_ammo")) { ++ammo_additions; }
		if (has_item_equipped("magazine")) { ++ammo_additions; }
		equipped_weapon().ammo.add(ammo_additions);

		auto reload_mult = 1.f;
		if (has_item_equipped("feather")) { reload_mult *= 0.85f; }
		if (equipped_weapon().get_layout().has_item("extension_reload")) { reload_mult *= 0.85f; }
		equipped_weapon().set_reload_multiplier(reload_mult);
	}

	if (m_currently_held_item) {
		m_currently_held_item->update();
		if (consume_flag(PlayerFlags::failed_to_drink)) {
			m_currently_held_item.reset();
			controller.unrestrict();
			set_flag(PlayerFlags::holding_item, false);
		}
		if (consume_flag(PlayerFlags::drank)) {
			if (m_currently_held_item->id == 25) { // soda
				set_invincible(default_invincibility_time_v * 3);
				m_services->soundboard.play_sound("item_get");
				m_services->soundboard.play_sound("reward_sparkle");
				m_currently_held_item.reset();
				catalog.inventory.remove_item(m_services->data.item_label_from_id(m_currently_held_item->id), 1);
				set_flag(PlayerFlags::intangible);
			}
			if (m_currently_held_item->id == 27) { // ashtown preserves
				health.refill();
				m_services->soundboard.play_sound("heal");
				m_currently_held_item.reset();
				catalog.inventory.remove_item(m_services->data.item_label_from_id(m_currently_held_item->id), 1);
				set_flag(PlayerFlags::holding_item, false);
			}
			controller.unrestrict();
			set_flag(PlayerFlags::holding_item, false);
		}
	}
}

auto Player::abilities_disabled() const -> bool {
	if (health.is_dead()) { return true; }
	if (has_flag_set(PlayerFlags::disable_abilities)) { return true; }
	return false;
}

auto Player::can_dash_kick() const -> bool {
	if (abilities_disabled()) { return false; }
	if (has_flag_set(PlayerFlags::dogfight)) { return false; }
	if (!catalog.inventory.has_item("forest_token")) { return false; }
	if (has_flag_set(PlayerFlags::dash_kick)) { return false; }
	return true;
}

bool Player::can_dash() const {
	if (abilities_disabled()) { return false; }
	if (has_flag_set(PlayerFlags::dogfight)) { return false; }
	if (!catalog.inventory.has_item("old_ivory_amulet")) { return false; }
	if (grounded() && (!has_item_equipped("pixie_dust") || controller.is_dashing())) { return false; }
	if (m_ability_usage.dash.get_count() > 0) {
		if (catalog.inventory.has_item("imbier_totem") && m_ability_usage.dash.get_count() < 2) { return true; }
		return false;
	}
	return true;
}

bool Player::can_omnidirectional_dash() const {
	if (abilities_disabled()) { return false; }
	if (has_flag_set(PlayerFlags::dogfight)) { return false; }
	return catalog.inventory.has_item("ancient_periapt");
}

bool Player::can_doublejump() const {
	if (abilities_disabled()) { return false; }
	if (is_swimming()) { return false; }
	if (has_flag_set(PlayerFlags::dogfight)) { return false; }
	if (controller.is_wallsliding()) { return false; }
	if (grounded()) { return false; }
	if (m_ability_usage.doublejump.get_count() > 0) { return false; }
	if (!catalog.inventory.has_item("sky_pendant")) { return false; }
	return true;
}

bool Player::can_roll() const {
	if (abilities_disabled()) { return false; }
	if (controller.is_wallsliding()) { return false; }
	if (grounded() && !controller.is(AbilityType::dash)) { return false; }
	if (get_collider().is_swimming()) { return false; }
	if (!catalog.inventory.has_item("woodshine_totem")) { return false; }
	return true;
}

bool Player::can_slide() const {
	if (abilities_disabled()) { return false; }
	if (m_animation_machine.is_state(AnimState::between_push) || m_animation_machine.is_state(AnimState::push)) { return false; }
	if (controller.is_wallsliding() || controller.slid_in_air()) { return false; }
	if (!grounded()) { return false; }
	if (get_collider().is_swimming()) { return false; }
	if (!catalog.inventory.has_item("pioneer_medal")) { return false; }
	return true;
}

bool Player::can_jump() const {
	if (abilities_disabled()) { return false; }
	if (has_flag_set(PlayerFlags::dogfight)) { return false; }
	if (controller.is_wallsliding()) { return false; }
	if (m_animation_machine.is_state(AnimState::sleep)) { return false; }
	if (m_animation_machine.is_state(AnimState::unconscious)) { return false; }
	return true;
}

bool Player::can_wallslide() const {
	if (abilities_disabled()) { return false; }
	if (get_collider().grounded()) { return false; }
	if (!get_collider().can_wallslide()) { return false; }
	if (get_collider().physics.apparent_velocity().y < wallslide_threshold_v) { return false; }
	if (!catalog.inventory.has_item("kariba_talisman")) { return false; }
	return true;
}

bool Player::can_wallcling() const {
	if (abilities_disabled()) { return false; }
	if (get_collider().grounded()) { return false; }
	if (!get_collider().can_wallslide()) { return false; }
	if (get_collider().physics.apparent_velocity().y < wallslide_threshold_v) { return false; }
	if (!catalog.inventory.has_item("pirag_charm")) { return false; }
	return true;
}

bool Player::can_walljump() const {
	if (abilities_disabled()) { return false; }
	if (!get_collider().can_wallslide()) { return false; }
	if (is_swimming()) { return false; }
	if (!catalog.inventory.has_item("kariba_talisman")) { return false; }
	return true;
}

bool Player::can_dive() const {
	if (abilities_disabled()) { return false; }
	if (!is_swimming()) { return false; }
	return true;
}

auto Player::can_corner_flip() const -> bool { return can_walljump() && (m_corner_sensor.left.active() || m_corner_sensor.right.active()); }

} // namespace fornani::player
