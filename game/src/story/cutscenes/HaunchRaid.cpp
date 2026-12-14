
#include <fornani/automa/SceneContext.hpp>
#include <fornani/entities/player/Player.hpp>
#include <fornani/entity/NPC.hpp>
#include <fornani/gui/console/Console.hpp>
#include <fornani/service/ServiceProvider.hpp>
#include <fornani/story/cutscene/HaunchRaid.hpp>
#include <fornani/world/Map.hpp>

namespace fornani {

HaunchRaid::HaunchRaid(automa::ServiceProvider& svc, world::Map& map)
	: Cutscene(svc, 400, "haunch_intro"), m_intro{200}, m_army_truck_body{svc, "army_truck_body", {203, 132}}, m_army_truck_undercarriage{svc, "army_truck_undercarriage", {203, 132}},
	  m_truck_path{svc.finder, std::filesystem::path{"/data/vfx/scenery_paths.json"}, "army_truck_2", 1000, util::InterpolationType::quadratic}, m_hulmet_spawn_delay{100}, m_truck_shake{util::f_pi}, m_outro{2000} {
	m_intro.start();
	svc.events.load_room_event.dispatch(svc, 400);
	svc.input_system.flush_inputs();
	svc.state_flags.set(automa::StateFlags::cutscene);
	m_truck_path.set_section("arrive");
	m_army_truck_undercarriage.push_and_set_animation("moving", {0, 2, 32, -1});
	m_army_truck_undercarriage.push_animation("stopped", {0, 1, 32, -1});
	svc.world_clock.set_time(15, 30);
	svc.camera_controller.set_position(map.get_random_home_point());

	auto npcs = map.get_entities<NPC>();

	auto hit = std::ranges::find_if(npcs, [](auto& n) { return n->get_specifier() == 39; });
	haunch = *hit;
	auto jit = std::ranges::find_if(npcs, [](auto& n) { return n->get_specifier() == 8; });
	jimmy = *jit;
	auto nit = std::ranges::find_if(npcs, [](auto& n) { return n->get_specifier() == 51; });
	noble = *nit;
	auto mit = std::ranges::find_if(npcs, [](auto& n) { return n->get_specifier() == 50 && n->is_hidden(); });
	mak = *mit;

	haunch->unhide();
	jimmy->unhide();
	noble->unhide();
	mak->unhide();
}

void HaunchRaid::update(automa::ServiceProvider& svc, SceneContext& context, world::Map& map, player::Player& player) {
	Cutscene::update(svc, context, map, player);
	if (metadata.no_player) {
		player.set_position({3000.f, -64.f});
		player.controller.restrict_movement();
		player.get_collider().physics.zero_y();
	}
	m_hulmet_spawn_delay.update();

	if (m_flags.consume(HaunchRaidFlags::done)) {
		player.controller.unrestrict();
		svc.state_flags.reset(automa::StateFlags::hide_hud);
		svc.state_flags.reset(automa::StateFlags::no_menu);
		svc.state_flags.reset(automa::StateFlags::cutscene);
		svc.camera_controller.set_owner(graphics::CameraOwner::player);
		player.set_flag(player::PlayerFlags::cutscene, false);
		svc.camera_controller.constrain();
		m_flags.set(HaunchRaidFlags::over);
		m_truck_path.set_section("depart");
		m_truck_path.set_interpolation_type(util::InterpolationType::linear);
		m_outro.start();
		return;
	}

	auto max_vel = 1000.f;
	auto t = std::clamp(m_truck_path.get_velocity().length() / max_vel, 0.f, 1.f);
	auto pitch = std::lerp(0.7f, 1.7f, t);
	svc.soundboard.repeat_sound("truck_engine", 1, m_truck_path.get_position(), pitch);
	m_truck_y_offset = std::sin(m_truck_shake.get());
	auto smoke_pos = m_truck_path.get_position() + sf::Vector2f{300.f, 40.f};
	if (svc.ticker.every_x_ticks(40)) { map.spawn_emitter(svc, "smoke", smoke_pos, {UND::up}, {16.f, 16.f}); }
	m_truck_shake.update(0.04f);
	m_army_truck_undercarriage.tick();
	m_truck_path.update();

	if (m_flags.test(HaunchRaidFlags::over)) {
		m_truck_path.update();
		m_outro.update();
		if (m_outro.is_almost_complete()) { flags.set(CutsceneFlags::delete_me); }
		return;
	}

	player.controller.restrict_movement();
	player.stall_idle_timer();
	player.set_flag(player::PlayerFlags::show_weapon, false);

	auto npcs = map.get_entities<NPC>();
	auto hit = std::ranges::find_if(npcs, [](auto& n) { return n->get_specifier() == 39; });
	auto& haunch = *hit;

	if (m_intro.just_started()) {
		player.controller.prevent_movement();
		player.get_collider().physics.zero_x();
		player.set_flag(player::PlayerFlags::cutscene);
		player.set_idle();
		haunch->set_flag(NPCFlags::cutscene);
		haunch->flush_and_push(10);
	}
	if (m_intro.is_almost_complete()) { cooldowns.beginning.start(); }
	m_intro.update();

	if (context.console) { context.console.value()->set_no_exit(true); }

	auto total_suites{0};
	for (auto& npc : npcs) { total_suites += npc->get_number_of_suites(); }
	total_conversations = std::max(total_conversations, total_suites);
	if (cooldowns.end.is_almost_complete()) {
		flags.set(CutsceneFlags::complete);
		return;
	}
	if (npcs.empty()) { return; }

	if (cooldowns.end.running()) { haunch->disengage(); }
	if (cooldowns.beginning.is_almost_complete()) {}
	if (context.console) { haunch->disengage(); }

	svc.camera_controller.set_owner(graphics::CameraOwner::system);
	svc.camera_controller.free();
	svc.camera_controller.set_position(map.get_random_home_point());
	if (m_intro.running()) { return; }

	switch (progress) {
	case 0:
		if (m_truck_path.completed_step(1)) {
			++progress;
			map.spawn_enemy(28, m_truck_path.get_position() + sf::Vector2f{180.f, 100.f}, 0, false, false);
			m_army_truck_undercarriage.set_animation("stopped");
			svc.soundboard.play_sound("train_steam");
		}
		break;
	case 1:
		svc.music_player.load(svc.finder, "haunchs_theme");
		svc.music_player.play_looped();
		haunch->unhide();
		haunch->force_engage();
		m_hulmet_spawn_delay.start();
		++progress;
		break;
	case 2:
		if (m_hulmet_spawn_delay.is_almost_complete()) {
			map.spawn_enemy(13, m_truck_path.get_position() + sf::Vector2f{140.f, 100.f}, 0, false, false);
			map.spawn_enemy(13, m_truck_path.get_position() + sf::Vector2f{240.f, 100.f}, 0, false, false);
			++progress;
		}
		break;
	case 3: break;
	case 4: break;
	case 10:
		if (!context.console.has_value()) {
			m_flags.set(HaunchRaidFlags::done);
			haunch->hide();
			svc.music_player.load(svc.finder, "scuffle");
			svc.music_player.play_looped();
			svc.quest_table.progress_quest("haunch_dialogue", 1, 1);
			svc.data.save_dialogue_quests();
			m_army_truck_undercarriage.set_animation("moving");
			++progress;
		}
		break;
	case 11: break;
	default: break;
	}
}

void HaunchRaid::render(sf::RenderWindow& win, sf::Vector2f cam) {
	m_army_truck_body.set_position(m_truck_path.get_position() - cam + sf::Vector2f{0.f, m_truck_y_offset});
	m_army_truck_undercarriage.set_position(m_truck_path.get_position() - cam);
	m_army_truck_body.set_channel(1);
	m_army_truck_undercarriage.set_channel(1);
	win.draw(m_army_truck_undercarriage);
	win.draw(m_army_truck_body);
}

} // namespace fornani
