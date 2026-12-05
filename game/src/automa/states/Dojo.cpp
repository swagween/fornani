
#include <fornani/automa/states/Dojo.hpp>
#include <fornani/core/Debug.hpp>
#include <fornani/entities/player/Player.hpp>
#include <fornani/graphics/rewards/AbilityRewardSequence.hpp>
#include <fornani/graphics/rewards/HealthRewardSequence.hpp>
#include <fornani/gui/dialogs/AirTravelDialog.hpp>
#include <fornani/gui/dialogs/BuilderDialog.hpp>
#include <fornani/gui/dialogs/VendorDialog.hpp>
#include <fornani/service/ServiceProvider.hpp>

namespace fornani::automa {

Dojo::Dojo(ServiceProvider& svc, player::Player& player, int room_number) : GameplayState(svc, player, room_number), m_enter_room{100}, m_loading{4} {

	m_map.emplace(svc, player);

	m_type = StateType::dojo;
	player.set_flag(player::PlayerFlags::trial, false);
	player.cooldowns.suffocate.start();

	// inventory events
	svc.events.acquire_item_from_console_event.attach_to(p_slot, &Dojo::acquire_item_from_console, this);
	svc.events.read_item_by_id_event.attach_to(p_slot, &Dojo::read_item, this);
	svc.events.use_item_by_id_event.attach_to(p_slot, &Dojo::use_item, this);
	svc.events.equip_item_by_id_event.attach_to(p_slot, &Dojo::equip_item, this);
	svc.events.acquire_item_event.attach_to(p_slot, &Dojo::acquire_item, this);
	svc.events.acquire_weapon_event.attach_to(p_slot, &Dojo::acquire_gun, this);
	svc.events.acquire_weapon_from_console_event.attach_to(p_slot, &Dojo::acquire_gun_from_console, this);
	svc.events.remove_weapon_by_id_event.attach_to(p_slot, &Dojo::remove_gun_by_id, this);
	svc.events.remove_item_event.attach_to(p_slot, &Dojo::remove_item, this);
	svc.events.remove_item_by_id_event.attach_to(p_slot, &Dojo::remove_item_by_id, this);
	svc.events.acquire_postcard_event.attach_to(p_slot, &Dojo::acquire_postcard, this);

	// gameplay events
	svc.events.open_vendor_event.attach_to(p_slot, &Dojo::open_vendor, this);
	svc.events.open_builder_event.attach_to(p_slot, &Dojo::open_builder, this);
	svc.events.open_air_travel_event.attach_to(p_slot, &Dojo::open_air_travel, this);
	svc.events.launch_cutscene_event.attach_to(p_slot, &Dojo::launch_cutscene, this);
	svc.events.press_permanent_switch_event.attach_to(p_slot, &Dojo::press_permanent_switch, this);
	svc.events.add_map_marker_event.attach_to(p_slot, &Dojo::add_map_marker, this);
	svc.events.health_increase_event.attach_to(p_slot, &Dojo::handle_health_increase, this);
	svc.events.ability_acquisition_event.attach_to(p_slot, &Dojo::handle_ability_acquisition, this);
	svc.events.transition_event.attach_to(p_slot, &Dojo::handle_transition, this);
	svc.events.set_quest_progression_event.attach_to(p_slot, &Dojo::set_quest_progression, this);
	svc.events.load_room_event.attach_to(p_slot, &Dojo::reload, this);
	svc.events.set_time_of_day_event.attach_to(p_slot, &Dojo::set_time_of_day, this);
	svc.events.fade_to_black_event.attach_to(p_slot, &Dojo::fade_to_black, this);
	svc.events.fade_from_black_event.attach_to(p_slot, &Dojo::fade_from_black, this);
	svc.events.new_day_event.attach_to(p_slot, &Dojo::handle_new_day, this);
	svc.events.new_week_event.attach_to(p_slot, &Dojo::handle_new_week, this);

	m_map_markers.insert({1, "main"});
	m_map_markers.insert({2, "woodshine"});
	m_map_markers.insert({3, "pioneer_trail"});
	m_map_markers.insert({4, "nightside_station"});
	m_map_markers.insert({5, "hoarders_cave"});
	m_map_markers.insert({6, "junkyard"});
	m_map_markers.insert({7, "mimic_farm"});

	reload(svc, room_number);

	NANI_LOG_INFO(m_logger, "New Dojo instance created.");

	svc.assets.get_texture_modifiable("white_noise").setRepeated(true);
	svc.assets.get_texture_modifiable("sparkle_noise").setRepeated(true);
	svc.assets.get_texture_modifiable("diagonal_mask").setRepeated(true);
	svc.assets.get_texture_modifiable("diagonal_mask").setSmooth(false);
}

void Dojo::tick_update(ServiceProvider& svc, capo::IEngine& engine) {

	if (svc.ticker.every_second()) {
		svc.quest_table.set_quest_progression("nighttime", svc.world_clock.is_nighttime() ? 2 : 1);
		if (svc.world_clock.happens(WorldClockInterval::day, 0.4f)) { svc.quest_table.set_quest_progression("gem_roll", 1); }
		if (svc.world_clock.happens(WorldClockInterval::day, 0.25f)) { svc.quest_table.set_quest_progression("gem_roll", 2); }
		if (svc.world_clock.happens(WorldClockInterval::day, 0.1f)) { svc.quest_table.set_quest_progression("gem_roll", 3); }
		if (svc.world_clock.happens(WorldClockInterval::day, 0.05f)) { svc.quest_table.set_quest_progression("gem_roll", 4); }
	}

	if (!p_context.console && !m_cutscenes.is_empty()) {
		for (auto const& cutscene : m_cutscenes) {
			p_context.cutscene_catalog.push_cutscene(svc, *m_map, *player, cutscene.id, cutscene.special);
			NANI_LOG_INFO(m_logger, "Launching cutscene {}.", cutscene.id);
		}
		m_cutscenes.clear();
	}

	m_loading.is_complete() && !p_dialog ? svc.app_flags.set(AppFlags::in_game) : svc.app_flags.reset(AppFlags::in_game);
	m_loading.update();
	if (m_inspect_hint) {
		m_inspect_hint->update();
		if (m_inspect_hint->is_almost_complete()) {
			svc.notifications.push_notification(svc, svc.data.gui_text["notifications"]["inspect_hint"].as_string());
			svc.notifications.get_latest().insert_input_hint(svc, 10, 7);
			m_inspect_hint->start();
		}
	}
	if (svc.input_system.digital(input::DigitalAction::inspect).triggered) { m_inspect_hint.reset(); }

	if (m_shoot_hint) {
		m_shoot_hint->update();
		if (m_shoot_hint->is_almost_complete()) {
			m_shoot_hint.reset();
			svc.notifications.push_notification(svc, svc.data.gui_text["notifications"]["shoot_hint"].as_string());
			svc.notifications.get_latest().insert_input_hint(svc, 5, 7);
		}
	}

	if (p_flags.consume(GameplayFlags::give_item)) {
		player->give_item(m_item_tag, 1);
		if (!p_context.console) {
			p_context.console = std::make_unique<gui::Console>(svc, svc.text.basic, "chest", gui::OutputType::no_skip);
			p_context.console.value()->append(player->catalog.inventory.find_item(m_item_tag)->get_title());
			p_context.console.value()->append("!");
		}
		p_context.console.value()->display_item(m_item_tag);
		svc.music_player.quick_play(svc.finder, "discovery");
	}

	if (player->has_flag_set(player::PlayerFlags::bonus_health_added) && !p_context.console) {
		svc.soundboard.play_sound("heart_get");
		hud.refresh_hearts(svc, *player);
		player->set_flag(player::PlayerFlags::bonus_health_added, false);
		hud.spawn_effect(svc, "bonus_heart", hud.get_hearts_endpoint());
	}

	if (p_flags.consume(GameplayFlags::remove_item)) {
		auto item = player->catalog.inventory.find_item(m_item_tag);
		if (item == nullptr) {
			NANI_LOG_ERROR(m_logger, "Tried to remove an item that wasn't there!");
		} else {
			auto label = item->get_title();
			NANI_LOG_DEBUG(m_logger, "removed item {}", label);
			if (p_context.console) { p_context.console.value()->display_item(m_item_tag, false); }
			svc.notifications.push_notification(svc, svc.data.gui_text["notifications"]["removed"].as_string() + std::string{label} + ".");
			if (player->has_item_equipped(m_item_tag)) { player->equip_item(svc.data.item_id_from_label(m_item_tag)); }
			player->catalog.inventory.remove_item(m_item_tag, 1);
		}
	}

	svc.soundboard.set_listener_position(player->get_ear_position());

	if (m_enter_room.running()) {
		if (player->grounded()) { player->controller.autonomous_walk(); }
	}

	set_flag(GameplayStateFlags::early_tick_return, false);
	GameplayState::tick_update(svc, engine);
	if (has_flag_set(GameplayStateFlags::early_tick_return)) { return; }

	if (!p_context.console && player->has_flag_set(player::PlayerFlags::console_open)) { player->controller.stall_input(8); }
	player->set_flag(player::PlayerFlags::console_open, p_context.console.has_value());
	if (p_context.console) {
		if (svc.input_system.get_active_action_set() == input::ActionSet::Platformer) { svc.input_system.set_action_set(input::ActionSet::Menu); }
		p_flags.set(GameplayFlags::console_running);
		if (p_context.console.value()->was_response_created() && !p_context.console.value()->has_nani_portrait()) {
			player->wardrobe_widget.update(*player);
			p_context.console.value()->set_nani_sprite(player->wardrobe_widget.get_sprite());
		}
	} else if (p_flags.consume(GameplayFlags::console_running)) {
		auto to_set = p_inventory_window || p_dialog ? input::ActionSet::Menu : input::ActionSet::Platformer;
		svc.input_system.set_action_set(to_set);
	}

	if (p_reward_sequence) {
		p_reward_sequence.value()->update(svc, *player, *m_map);
		if (p_reward_sequence.value()->flags.consume(graphics::RewardSequenceFlags::health_get)) { hud.spawn_effect(svc, "bonus_heart", hud.get_hearts_endpoint(), {}, 1); }
		if (p_reward_sequence.value()->is_done()) {
			p_context.transition.end();
			p_flags.set(GameplayFlags::health_increase_exit);
		}
		if (p_context.transition.is(graphics::TransitionState::inactive) && p_flags.consume(GameplayFlags::health_increase_exit)) {
			if (p_reward_sequence.value()->flags.test(graphics::RewardSequenceFlags::console_after_exit)) {
				if (auto rs_label = p_reward_sequence.value()->get_label()) { p_context.console.emplace(std::make_unique<gui::Console>(svc, svc.text.item["abilities"], *rs_label, gui::OutputType::no_skip)); }
			}
			p_reward_sequence.reset();
		}
		return;
	}

	svc.world_clock.update(svc);

	if (p_inventory_window) {
		m_map->set_target_balance(0.f, audio::BalanceTarget::music);
		m_map->set_target_balance(0.f, audio::BalanceTarget::ambience);
		m_map->update_balance(svc);
		if (!p_context.console) {
			p_inventory_window.value()->update(svc, *player, *m_map);
			if (p_inventory_window.value()->exit_requested()) {
				p_inventory_window.reset();
				svc.input_system.set_action_set(input::ActionSet::Platformer);
			}
			return;
		}
	}

	if (check_for_vendor(svc)) { return; }

	// in-game menus
	if (svc.input_system.digital(input::DigitalAction::inventory).triggered && !svc.no_menu() && p_context.transition.is(graphics::TransitionState::inactive) && !player->is_dead()) {
		p_inventory_window = std::make_unique<gui::InventoryWindow>(svc, *m_map, *player);
	}

	m_enter_room.update();

	// prevent falling out of the world bugs
	if (!p_context.transition.is(graphics::TransitionState::inactive)) { player->set_flag(player::PlayerFlags::disable_abilities); }

	if (p_context.console) { player->set_invincible(); }

	// physical tick
	player->update(*m_map);
	player->start_tick();
	m_map->update(svc, p_context);
	handle_player_death(svc, *player);

	m_map->debug_mode = debug_mode;

	player->end_tick();
	if (!p_context.console) { player->set_busy(false); }

	m_map->background->update(svc);
	hud.update(svc, *player);
}

void Dojo::frame_update(ServiceProvider& svc) { player->frame_update(); }

void Dojo::render(ServiceProvider& svc, sf::RenderWindow& win) {

	if (!m_map) { return; }

	auto cam = player->get_camera_position();

	p_renderer.begin(win, cam);

	// TODO: do this somewhere else
	if (p_world_shader) {
		m_map->render_background(p_renderer, svc, win, p_world_shader, cam);
		for (auto& cutscene : p_context.cutscene_catalog.cutscenes) { cutscene->render(win, cam); }
		if (!debug::is_greyblock()) {
			p_entity_shader->set_texture_size(m_map->real_dimensions / constants::f_scale_factor);
			p_entity_shader->finalize(svc.data.biomes["properties"][m_map->get_biome_string()]["max_light"].as<float>());
			auto ent_sprite = sf::Sprite{m_map->m_entity_texture.getTexture()};
			ent_sprite.setPosition(-cam);
			if (m_palette) {
				p_entity_shader->submit(win, *m_palette, ent_sprite);
			} else {
				win.draw(ent_sprite);
			}
			auto sent_sprite = sf::Sprite{m_map->m_static_entity_texture.getTexture()};
			sent_sprite.setPosition(-cam);
			if (m_palette) { p_entity_shader->submit(win, *m_palette, sent_sprite); }
		}

		m_map->render(p_renderer, svc, win, p_world_shader, cam);

		p_world_shader->clear_point_lights();
		p_entity_shader->clear_point_lights();

		float aspect = m_map->real_dimensions.x / m_map->real_dimensions.y;
		for (auto& pl : m_map->point_lights) {
			auto uv = pl.get_position().componentWiseDiv(m_map->real_dimensions);
			auto normalized = sf::Vector2f{(uv.x - 0.5f) * aspect + 0.5f, uv.y};
			pl.position = normalized;
			p_world_shader->add_point_light(pl);
			p_entity_shader->add_point_light(pl);
		}

		auto puv = player->get_lantern_position().componentWiseDiv(m_map->real_dimensions);
		auto normalized = sf::Vector2f{(puv.x - 0.5f) * aspect + 0.5f, puv.y};
		auto ppl = PointLight(svc.data.light["lantern"], puv);
		ppl.position = normalized;
		if (player->has_item_equipped("lantern")) {
			p_world_shader->add_point_light(ppl);
			p_entity_shader->add_point_light(ppl);
		}
		auto sppl = PointLight(svc.data.light["super_lantern"], puv);
		sppl.position = normalized;
		if (player->has_item_equipped("super_lantern")) {
			p_world_shader->add_point_light(sppl);
			p_entity_shader->add_point_light(sppl);
		}

		// m_shader->debug();
	}
	if (p_haze_shader && debug::is_production()) {
		auto blanket = sf::RectangleShape{svc.window->f_screen_dimensions()};
		auto highlight = Color{svc.data.biomes["properties"][m_map->get_biome_string()]["haze_highlight"]};
		auto shadow = Color{svc.data.biomes["properties"][m_map->get_biome_string()]["haze_shadow"]};
		p_haze_shader->finalize(svc.ticker.total_seconds_passed.count(), svc.window->get().getSize(), highlight, shadow, {cam.x, -cam.y});
		p_haze_shader->submit(win, blanket, cam);
	}
	if (p_filter_shader && debug::is_production()) {
		auto highlight = colors::fucshia;
		auto const& he = player->get_hurt_effect();
		auto const pos = player->get_window_position();
		auto const pixel_position = win.mapCoordsToPixel(pos);
		p_filter_shader->finalize(svc.ticker.total_seconds_passed.count(), win.getSize(), sf::Vector2f{pixel_position}, he.color, he.timer.get_cubic_normalized() * he.damage / 6.f);
		p_filter_shader->submit(win);
	}

	static bool shader_debug_v = true;
	if (p_vignette_shader && debug::is_production() && shader_debug_v) {
		auto const pos = svc.window->f_center_screen();
		auto const pixel_position = win.mapCoordsToPixel(pos);
		p_vignette_shader->finalize(svc.ticker.total_seconds_passed.count(), win.getSize(), sf::Vector2f{pixel_position}, sf::Color::White, 0.3f * player->get_chill(), &svc.assets.get_texture("ice_overlay"), 1.2f - player->get_chill());
		p_vignette_shader->submit(win);
	}

	GameplayState::render(svc, win);

	if (p_reward_sequence) {
		if (p_reward_sequence.value()->flags.test(graphics::RewardSequenceFlags::show_player)) { player->render(svc, win, cam); }
	}
}

void Dojo::reload(ServiceProvider& svc, int target_state) {
	GameplayState::reload(svc, target_state);

	set_flag(GameplayStateFlags::transitioned_in, false);
	p_flags.reset(GameplayFlags::transitioning);
	p_context.transition.set(graphics::TransitionState::black);
	p_context.transition.hang();

	svc.menu_controller.reset_vendor_dialog();
	if (!svc.data.is_room_discovered(target_state)) {
		auto discover_me = true;
		auto room_data_result = svc.data.get_map_json_from_id(target_state);
		if (room_data_result) {
			auto room_data = std::move(*room_data_result);
			if (room_data.get()["meta"]["properties"]["hidden"].as_bool()) { discover_me = false; }
		}
		if (discover_me) {
			svc.data.discovered_rooms.add(target_state);
			svc.stats.world.rooms_discovered.update();
		}
	}

	bool found_one = false;
	// only search for door entry if room was not loaded from main menu and player didn't die
	if (!svc.state_controller.actions.test(Actions::save_loaded) && !svc.state_controller.actions.test(Actions::player_death)) { found_one = m_map->handle_entry(*player, m_enter_room); }

	if (!found_one && !svc.state_controller.actions.test(Actions::custom_player_position)) {
		float ppx = svc.data.get_save()["player_data"]["position"]["x"].as<float>();
		float ppy = svc.data.get_save()["player_data"]["position"]["y"].as<float>();
		sf::Vector2f player_pos = {ppx, ppy};
		svc.demo_mode() ? player->place_at_demo_position() : player->set_position(player_pos);
	}
	if (svc.state_controller.actions.test(Actions::custom_player_position)) {
		player->set_position(svc.state_controller.player_position);
		svc.state_controller.actions.reset(automa::Actions::custom_player_position);
	}
	svc.camera_controller.set_position(player->get_camera_focus_point());
	svc.soundboard.set_listener_position(player->get_ear_position());

	// save was loaded from a json, or player died, so we successfully skipped door search
	svc.state_controller.actions.reset(Actions::save_loaded);
	if (!player->is_dead()) { svc.state_controller.actions.reset(Actions::player_death); }
	player->visit_history.push_room(target_state);

	m_loading.start();

	if (svc.data.get_file().has_inspect_hint()) {
		m_inspect_hint = util::Cooldown{2000};
		m_inspect_hint->start();
	}

	p_flags.reset(GameplayFlags::death_console_launched);
	svc.state_controller.actions.reset(Actions::save_loaded);

	if (m_map->is_cold()) { p_vignette_shader.emplace(svc.finder, svc.window->u_screen_dimensions()); }
}

void Dojo::acquire_item_from_console(ServiceProvider& svc, int id) { acquire_item(svc, svc.data.item_label_from_id(id)); }

void Dojo::acquire_item(ServiceProvider& svc, std::string_view tag) {
	m_item_tag = tag.data();
	p_flags.set(GameplayFlags::give_item);
}

void Dojo::remove_item(ServiceProvider& svc, std::string_view tag) {
	m_item_tag = std::string(tag);
	p_flags.set(GameplayFlags::remove_item);
}

void Dojo::acquire_gun_from_console(ServiceProvider& svc, int id) {
	if (auto tag = svc.data.get_gun_tag_from_id(id)) { acquire_gun(svc, *tag); }
}

void Dojo::acquire_gun(ServiceProvider& svc, std::string_view tag) {
	if (tag == "bryns_gun") {
		m_shoot_hint = util::Cooldown{1500};
		m_shoot_hint->start();
	}
	NANI_LOG_DEBUG(m_logger, "Gun Tag: {}", tag.data());
	player->push_to_loadout(tag);
	if (!p_context.console) {
		p_context.console = std::make_unique<gui::Console>(svc, svc.text.basic, "chest", gui::OutputType::no_skip);
		p_context.console.value()->append(player->arsenal.value().get_weapon_at(tag).get_label());
		p_context.console.value()->append("!");
	}
	p_context.console.value()->display_gun(tag);
	svc.music_player.quick_play(svc.finder, "revelation");
}

void Dojo::remove_gun_by_id(ServiceProvider& svc, int id) {
	if (auto tag = svc.data.get_gun_tag_from_id(id)) { remove_gun(svc, *tag); }
}

void Dojo::remove_item_by_id(ServiceProvider& svc, int id) { remove_item(svc, svc.data.item_label_from_id(id)); }

void Dojo::acquire_postcard(ServiceProvider& svc, int id) { player->catalog.album.add_postcard(svc, id); }

void Dojo::equip_item(ServiceProvider& svc, int const id, int const swapped) {
	auto equipped = player->equip_item(id, swapped);
	equipped == player::EquipmentStatus::equipped	  ? svc.soundboard.flags.item.set(audio::Item::equip)
	: equipped == player::EquipmentStatus::unequipped ? svc.soundboard.flags.menu.set(audio::Menu::backward_switch)
													  : svc.soundboard.flags.menu.set(audio::Menu::error);
	auto tag = equipped == player::EquipmentStatus::equipped ? "equipped" : "unequipped";
	auto qualifier = svc.data.gui_text["notifications"][tag].as_string();
	auto message = equipped != player::EquipmentStatus::swapped	  ? qualifier + std::string{svc.data.item_label_from_id(id)} + "."
				   : equipped == player::EquipmentStatus::swapped ? svc.data.gui_text["notifications"]["swapped"].as_string()
																  : svc.data.gui_text["notifications"]["slots_full"].as_string();
	svc.notifications.push_notification(svc, message);
}

void Dojo::use_item(ServiceProvider& svc, int id) {
	player->hold_item(id);
	if (p_inventory_window) { p_inventory_window.value()->close(); }
}

void Dojo::open_vendor(ServiceProvider& svc, int id) {
	p_flags.set(GameplayFlags::open_vendor);
	m_dialog_id = id;
}

void Dojo::open_builder(ServiceProvider& svc, int id) {
	p_flags.set(GameplayFlags::open_builder);
	m_dialog_id = id;
}

void Dojo::open_air_travel(ServiceProvider& svc, int id) {
	p_flags.set(GameplayFlags::open_air_travel);
	m_dialog_id = id;
}

void Dojo::launch_cutscene(ServiceProvider& svc, int id) { m_cutscenes.add(CutsceneSpec{id, 0}); }

void Dojo::press_permanent_switch(ServiceProvider& svc, int id) { m_cutscenes.add(CutsceneSpec{2, id}); }

void Dojo::add_map_marker(ServiceProvider& svc, int room_id, int type, int questline) {
	if (!m_map) { return; }
	if (m_map_markers.contains(questline)) {
		svc.quest_table.set_quest_progression("map_markers", Subquest{m_map_markers.at(questline), room_id}, 1, {});
		svc.notifications.push_notification(svc, svc.data.gui_text["notifications"]["map_marker"].as_string());
	}
}

bool Dojo::check_for_vendor(ServiceProvider& svc) {
	if (p_context.console) { return false; }
	if (p_flags.test(GameplayFlags::open_vendor) || p_flags.test(GameplayFlags::open_builder) || p_flags.test(GameplayFlags::open_air_travel)) {
		if (p_context.transition.is(graphics::TransitionState::inactive)) {
			p_context.transition.start();
			NANI_LOG_DEBUG(m_logger, "Dialog Started");
		}
		if (p_context.transition.is(graphics::TransitionState::black)) {
			p_context.transition.end();
			NANI_LOG_DEBUG(m_logger, "Dialog Opened");
			if (p_flags.test(GameplayFlags::open_vendor)) {
				p_dialog = std::make_unique<gui::VendorDialog>(svc, *m_map, *player, m_dialog_id);
				p_flags.reset(GameplayFlags::open_vendor);
			}
			if (p_flags.test(GameplayFlags::open_builder)) {
				p_dialog = std::make_unique<gui::BuilderDialog>(svc, *m_map, *player, m_dialog_id);
				p_flags.reset(GameplayFlags::open_builder);
			}
			if (p_flags.test(GameplayFlags::open_air_travel)) {
				p_dialog = std::make_unique<gui::AirTravelDialog>(svc, *m_map, *player, m_dialog_id);
				p_flags.reset(GameplayFlags::open_air_travel);
			}
			svc.input_system.set_action_set(input::ActionSet::Menu);
			svc.soundboard.flags.console.set(audio::Console::menu_open);
		}
	}
	if (p_dialog) {
		p_context.transition.update(*player);
		p_dialog.value()->update(svc, *m_map, *player, p_context);
		if (!p_dialog.value()->is_open()) {
			if (p_dialog.value()->made_profit()) { svc.soundboard.flags.item.set(audio::Item::orb_max); }
			p_dialog.reset();
			svc.input_system.set_action_set(input::ActionSet::Platformer);
			if (p_gui_shader) { p_gui_shader->set_darken(0.f); }
		}
		m_map->set_target_balance(0.f, audio::BalanceTarget::music);
		m_map->set_target_balance(0.f, audio::BalanceTarget::ambience);
		m_map->update_balance(svc);
		return true;
	}
	return false;
}

void Dojo::remove_gun(ServiceProvider& svc, std::string_view tag) {
	auto label = player->arsenal.value().get_weapon_at(tag).get_label();
	svc.notifications.push_notification(svc, svc.data.gui_text["notifications"]["removed"].as_string() + std::string{label} + ".");
	if (!p_context.console) {
		p_context.console = std::make_unique<gui::Console>(svc, svc.text.basic, "removed", gui::OutputType::no_skip);
		p_context.console.value()->append(player->arsenal.value().get_weapon_at(tag).get_label());
		p_context.console.value()->append(".");
	}
	player->pop_from_loadout(tag);
	svc.soundboard.flags.item.set(audio::Item::unequip);
	p_context.console.value()->display_gun(tag, false);
}

void Dojo::read_item(int id) { p_context.console = std::make_unique<gui::Console>(*p_services, p_services->text.item, p_services->data.item_label_from_id(id), gui::OutputType::gradual); }

void Dojo::handle_player_death(ServiceProvider& svc, player::Player& player) {
	if (!m_map) { return; }
	if (!player.is_dead()) { return; }

	// check if player died
	if (!p_flags.test(GameplayFlags::game_over) && player.is_death_complete()) {
		p_flags.set(GameplayFlags::death_console_launched);
		svc.app_flags.reset(automa::AppFlags::in_game);
		p_context.console = std::make_unique<gui::Console>(svc, svc.text.basic, "death", gui::OutputType::no_exit, static_cast<int>(player.get_i_death_type()));
		p_flags.set(GameplayFlags::game_over);
		svc.music_player.load(svc.finder, "mortem");
		svc.music_player.play_looped();
		svc.soundboard.turn_off();
		player.visit_history.clear();
		svc.stats.player.death_count.update();
	}

	if (!p_context.console && p_flags.test(GameplayFlags::game_over)) {
		if (!p_flags.test(GameplayFlags::transitioning)) { p_context.transition.start(); }
		p_flags.set(GameplayFlags::transitioning);
		if (p_context.transition.is(graphics::TransitionState::black) && !svc.state_controller.actions.test(automa::Actions::player_death)) {
			svc.state_controller.actions.set(automa::Actions::player_death);
			p_flags.reset(GameplayFlags::game_over);
		}
	}
}

void Dojo::handle_health_increase(ServiceProvider& svc, player::Player& player) {
	if (!p_reward_sequence) { p_reward_sequence.emplace(std::make_unique<graphics::HealthRewardSequence>(svc, player, p_context, hud.get_hearts_endpoint())); }
}

void Dojo::handle_ability_acquisition(ServiceProvider& svc, player::Player& player, std::string_view label) {
	if (!p_reward_sequence) {
		p_reward_sequence.emplace(std::make_unique<graphics::AbilityRewardSequence>(svc, player, p_context));
		p_reward_sequence.value()->flags.set(graphics::RewardSequenceFlags::show_player);
		p_reward_sequence.value()->set_label(label);
	}
}

void Dojo::handle_transition() { set_flag(GameplayStateFlags::transitioned_in, false); }

void Dojo::set_quest_progression(int quest, int value) {
	auto tag = p_services->quest_registry.get_json(quest)["tag"].as_string();
	auto const& quest_data = p_services->quest_registry.get_json(tag);
	if (p_services->quest_table.is_quest_complete(tag)) { return; }
	p_services->quest_table.set_quest_progression(tag, value, QuestRequirementType::strict);
	if (p_services->quest_table.is_quest_complete(tag)) {
		p_services->music_player.quick_play(p_services->finder, "triumph");
		p_services->notifications.push_notification(*p_services, p_services->data.gui_text["notifications"]["quest_completed"].as_string() + quest_data["title"].as_string());
	} else {
		for (auto const& objective : quest_data["objectives"].as_array()) {
			if (objective["index"].as<int>() == value) { p_services->notifications.push_notification(*p_services, p_services->data.gui_text["notifications"]["new_objective"].as_string()); }
		}
	}
	NANI_LOG_DEBUG(m_logger, "Set quest {}'s progression to {}", tag, value);
}

void Dojo::set_time_of_day(int const to) {
	auto const tod = static_cast<TimeOfDay>(to);
	switch (tod) {
	case TimeOfDay::dawn: p_services->world_clock.set_time(6, 1); break;
	case TimeOfDay::day: p_services->world_clock.set_time(7, 1); break;
	case TimeOfDay::dusk: p_services->world_clock.set_time(18, 1); break;
	case TimeOfDay::night: p_services->world_clock.set_time(19, 1); break;
	}
	p_services->world_clock.recalculate_rng(WorldClockInterval::day);
	m_map->determine_weather();
}

void Dojo::fade_to_black() {
	p_context.transition.start();
	p_services->music_player.fade_out(util::Sec{1.f});
}

void Dojo::fade_from_black() {
	p_context.transition.end();
	p_services->music_player.fade_in(util::Sec{1.f});
}

void Dojo::handle_new_day() { p_services->quest_table.set_quest_progression("daily_gem", 0); }

void Dojo::handle_new_week() {}

} // namespace fornani::automa
