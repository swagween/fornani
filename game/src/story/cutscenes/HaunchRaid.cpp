
#include <fornani/automa/SceneContext.hpp>
#include <fornani/entities/player/Player.hpp>
#include <fornani/entity/NPC.hpp>
#include <fornani/gui/console/Console.hpp>
#include <fornani/service/ServiceProvider.hpp>
#include <fornani/story/cutscene/HaunchRaid.hpp>
#include <fornani/world/Map.hpp>

namespace fornani {

HaunchRaid::HaunchRaid(automa::ServiceProvider& svc, world::Map& map)
	: Cutscene(svc, 400, "haunch_raid"), m_intro{200}, m_army_truck_body{svc, "army_truck_body", {203, 132}}, m_army_truck_undercarriage{svc, "army_truck_undercarriage", {203, 132}},
	  m_truck_path{svc.finder, std::filesystem::path{"/data/vfx/scenery_paths.json"}, "army_truck_2", 1000, util::InterpolationType::quadratic}, m_hulmet_spawn_delay{100}, m_truck_shake{util::f_pi}, m_outro{2000} {
	m_intro.start();
	svc.events.load_room_event.dispatch(svc, 400);
	svc.input_system.flush_inputs();
	svc.state_flags.set(automa::StateFlags::cutscene);
	m_truck_path.set_section("arrive");
	m_army_truck_undercarriage.push_and_set_animation("moving", {0, 2, 32, -1});
	m_army_truck_undercarriage.push_animation("stopped", {0, 1, 32, -1});
	svc.world_clock.set_time(10, 30);
	svc.music_player.stop();

	auto npcs = map.get_entities<NPC>();

	auto hit = std::ranges::find_if(npcs, [](auto& n) { return n->get_specifier() == 39; });
	haunch = *hit;
	auto jit = std::ranges::find_if(npcs, [](auto& n) { return n->get_specifier() == 8; });
	jimmy = *jit;
	auto nit = std::ranges::find_if(npcs, [](auto& n) { return n->get_specifier() == 51; });
	noble = *nit;
	auto mit = std::ranges::find_if(npcs, [](auto& n) { return n->get_specifier() == 50 && n->is_hidden(); });
	mak = *mit;
	auto wit = std::ranges::find_if(npcs, [](auto& n) { return n->get_specifier() == 27; });
	wames = *wit;
	auto sit = std::ranges::find_if(npcs, [](auto& n) { return n->get_specifier() == 47; });
	sylvio = *sit;
	auto git = std::ranges::find_if(npcs, [](auto& n) { return n->get_specifier() == 3; });
	auto& gobe = *git;
	auto jjit = std::ranges::find_if(npcs, [](auto& n) { return n->get_specifier() == 24; });
	auto& justin = *jjit;
	auto bit = std::ranges::find_if(npcs, [](auto& n) { return n->get_specifier() == 9; });
	auto& bongo = *bit;

	gobe->hide();
	justin->hide();
	bongo->hide();

	haunch->unhide();
	jimmy->unhide();
	noble->unhide();
	mak->unhide();
	wames->unhide();
	sylvio->unhide();
	haunch->set_flag(NPCFlags::cutscene);
	jimmy->set_flag(NPCFlags::cutscene);
	noble->set_flag(NPCFlags::cutscene);
	mak->set_flag(NPCFlags::cutscene);
	wames->set_flag(NPCFlags::cutscene);
	sylvio->set_flag(NPCFlags::cutscene);
	m_camera_target = map.get_random_home_point() + sf::Vector2f{40.f, 20.f};
	svc.camera_controller.set_position(m_camera_target);

	for (auto& f : map.fire) { f.set_flag(world::FireFlags::no_smoke); }
}

void HaunchRaid::update(automa::ServiceProvider& svc, SceneContext& context, world::Map& map, player::Player& player) {
	Cutscene::update(svc, context, map, player);

	player.set_position({3000.f, -64.f});
	player.controller.restrict_movement();
	player.get_collider().physics.zero_y();

	m_hulmet_spawn_delay.update();

	if (m_flags.consume(HaunchRaidFlags::done)) {
		m_flags.set(HaunchRaidFlags::over);
		// m_truck_path.set_section("depart");
		m_truck_path.set_interpolation_type(util::InterpolationType::linear);
		m_outro.start();
		return;
	}
	if (m_flags.test(HaunchRaidFlags::over) && context.transition.is(graphics::TransitionState::inactive)) {
		context.transition.start();
	} else if (m_flags.test(HaunchRaidFlags::over) && context.transition.is(graphics::TransitionState::black)) {
		svc.state_controller.switch_rooms(509, metadata.target_state_on_end, context.transition);
		svc.state_controller.player_position = sf::Vector2f{5.f, 3.5f} * constants::f_cell_size;
		svc.state_controller.actions.set(automa::Actions::custom_player_position);
		// player.set_sleeping(true);
		// player.set_sleep_timer(512);
		svc.app_flags.set(automa::AppFlags::custom_map_start);
		svc.world_clock.set_time(17, 30);
		svc.events.transition_event.dispatch();
		svc.quest_table.set_quest_progression("haunch_raid", 1);
		Cutscene::end(svc, player);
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
		return;
	}

	player.controller.restrict_movement();
	player.stall_idle_timer();
	player.set_flag(player::PlayerFlags::show_weapon, false);

	if (m_intro.just_started()) {
		player.force_camera_center();
		player.controller.prevent_movement();
		player.get_collider().physics.zero_x();
		player.set_flag(player::PlayerFlags::cutscene);
		player.set_idle();
	}
	if (m_intro.is_almost_complete()) { cooldowns.beginning.start(); }
	m_intro.update();

	if (context.console) { context.console.value()->set_no_exit(true); }

	if (cooldowns.end.is_almost_complete()) {
		flags.set(CutsceneFlags::complete);
		return;
	}

	if (cooldowns.end.running()) { haunch->disengage(); }
	if (cooldowns.beginning.is_almost_complete()) {}
	if (context.console) {
		haunch->disengage();
		jimmy->disengage();
		wames->disengage();
		noble->disengage();
		mak->disengage();
	}

	svc.camera_controller.set_owner(graphics::CameraOwner::system);
	svc.camera_controller.free();
	svc.camera_controller.set_position(m_camera_target);
	if (m_intro.running()) { return; }
	// dialog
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
		m_hulmet_spawn_delay.start();
		++progress;
		break;
	case 2:
		if (m_hulmet_spawn_delay.is_almost_complete()) {
			map.spawn_enemy(13, m_truck_path.get_position() + sf::Vector2f{140.f, 100.f}, 0, false, false);
			map.spawn_enemy(13, m_truck_path.get_position() + sf::Vector2f{240.f, 100.f}, 0, false, false);
			cooldowns.long_pause.start();
			++progress;
		}
		break;
	case 3:
		if (cooldowns.long_pause.is_almost_complete()) { progress = 10; }
		break;
	case 4: break;
	case 10:
		if (!context.console) {
			svc.music_player.load(svc.finder, "haunchs_theme");
			svc.music_player.play_looped();
			haunch->flush_and_push(10);
			haunch->force_engage();
			++progress;
		}
		break;
	case 11:
		if (!context.console) {
			cooldowns.pause.start();
			++progress;
		}
		break;
	case 12:
		if (cooldowns.pause.is_almost_complete()) {
			jimmy->flush_and_push(10);
			jimmy->force_engage();
			++progress;
		}
		break;
	case 13:
		if (!context.console) {
			cooldowns.pause.set_and_start(16);
			++progress;
		}
		break;
	case 14:
		if (cooldowns.pause.is_almost_complete()) {
			haunch->flush_and_push(11);
			haunch->force_engage();
			++progress;
		}
		break;
	case 15:
		if (!context.console) {
			cooldowns.pause.start();
			++progress;
		}
		break;
	case 16:
		if (cooldowns.pause.is_almost_complete()) {
			wames->flush_and_push(10);
			wames->force_engage();
			++progress;
		}
		break;
	case 17:
		if (!context.console) {
			cooldowns.pause.start();
			++progress;
		}
		break;
	case 18:
		if (cooldowns.pause.is_almost_complete()) {
			haunch->flush_and_push(12);
			haunch->force_engage();
			++progress;
		}
		break;
	case 19:
		if (!context.console) {
			cooldowns.pause.start();
			++progress;
		}
		break;
	case 20:
		if (cooldowns.pause.is_almost_complete()) {
			jimmy->flush_and_push(11);
			jimmy->force_engage();
			++progress;
		}
		break;
	case 21:
		if (!context.console) {
			cooldowns.pause.start();
			++progress;
		}
		break;
	case 22:
		if (cooldowns.pause.is_almost_complete()) {
			haunch->flush_and_push(13);
			haunch->force_engage();
			++progress;
		}
		break;
	case 23:
		if (!context.console) {
			cooldowns.pause.start(300);
			++progress;
		}
		break;
	case 24:
		jimmy->walk();
		if (cooldowns.pause.is_almost_complete()) {
			jimmy->request(NPCAnimationState::idle);
			jimmy->flush_and_push(12);
			jimmy->force_engage();
			++progress;
		}
		break;
	case 25:
		if (!context.console) {
			cooldowns.pause.start();
			++progress;
		}
		break;
	case 26:
		if (cooldowns.pause.is_almost_complete()) {
			haunch->flush_and_push(14);
			haunch->force_engage();
			++progress;
		}
		break;
	case 27:
		if (!context.console) {
			cooldowns.pause.start();
			++progress;
		}
		break;
	case 28:
		if (cooldowns.pause.is_almost_complete()) {
			jimmy->flush_and_push(13);
			jimmy->force_engage();
			++progress;
		}
		break;
	case 29:
		if (!context.console) {
			cooldowns.pause.start();
			++progress;
		}
		break;
	case 30:
		if (cooldowns.pause.is_almost_complete()) {
			haunch->flush_and_push(15);
			haunch->force_engage();
			++progress;
		}
		break;
	case 31:
		if (!context.console) {
			cooldowns.pause.start();
			++progress;
		}
		break;
	case 32:
		if (cooldowns.pause.is_almost_complete()) {
			mak->flush_and_push(10);
			mak->force_engage();
			++progress;
		}
		break;
	case 33:
		if (!context.console) {
			cooldowns.pause.start();
			++progress;
		}
		break;
	case 34:
		if (cooldowns.pause.is_almost_complete()) {
			noble->flush_and_push(10);
			noble->force_engage();
			++progress;
		}
		break;
	case 35:
		if (!context.console) {
			cooldowns.pause.start();
			++progress;
		}
		break;
	case 36:
		if (cooldowns.pause.is_almost_complete()) {
			haunch->flush_and_push(16);
			haunch->force_engage();
			++progress;
		}
		break;
	case 37:
		if (!context.console) {
			cooldowns.pause.start();
			++progress;
		}
		break;
	case 38:
		if (cooldowns.pause.is_almost_complete()) {
			jimmy->flush_and_push(14);
			jimmy->force_engage();
			++progress;
		}
		break;
	case 39:
		if (!context.console) {
			cooldowns.pause.start();
			++progress;
		}
		break;
	case 40:
		if (cooldowns.pause.is_almost_complete()) {
			haunch->flush_and_push(17);
			haunch->force_engage();
			++progress;
		}
		break;
	case 41:
		if (!context.console) {
			cooldowns.pause.start();
			++progress;
		}
		break;
	case 42:
		if (cooldowns.pause.is_almost_complete()) {
			noble->flush_and_push(11);
			noble->force_engage();
			++progress;
		}
		break;
	case 43:
		if (!context.console) {
			cooldowns.pause.start();
			++progress;
		}
		break;
	case 44:
		if (cooldowns.pause.is_almost_complete()) {
			mak->flush_and_push(11);
			mak->force_engage();
			++progress;
		}
		break;
	case 45:
		if (!context.console) {
			mak->walk();
			cooldowns.pause.start(500);
			++progress;
		}
		break;
	case 46:
		if (cooldowns.pause.is_almost_complete()) {
			mak->request(NPCAnimationState::idle);
			haunch->flush_and_push(18);
			haunch->force_engage();
			++progress;
		}
		break;
	case 47:
		if (!context.console) {
			cooldowns.pause.start();
			++progress;
		}
		break;
	case 48:
		if (cooldowns.pause.is_almost_complete()) {
			// Mak gets in the truck.
			cooldowns.pause.start(450);
			++progress;
		}
		break;
	case 49:
		if (cooldowns.pause.is_almost_complete()) {
			haunch->flush_and_push(19);
			haunch->force_engage();
			++progress;
		}
		break;
	case 50:
		if (!context.console && !cooldowns.end.running()) {
			cooldowns.end.start();
			m_flags.set(HaunchRaidFlags::done);
			m_army_truck_undercarriage.set_animation("moving");
			++progress;
		}
		break;
	default: break;
	}
}

void HaunchRaid::render_in_middle(sf::RenderWindow& win, sf::Vector2f cam) {
	m_army_truck_body.set_position(m_truck_path.get_position() - cam + sf::Vector2f{0.f, m_truck_y_offset});
	m_army_truck_undercarriage.set_position(m_truck_path.get_position() - cam);
	m_army_truck_body.set_channel(1);
	m_army_truck_undercarriage.set_channel(1);
	win.draw(m_army_truck_undercarriage);
	win.draw(m_army_truck_body);
}

} // namespace fornani
