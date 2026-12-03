
#include "fornani/core/Game.hpp"
#include <fornani/core/Debug.hpp>
#include <cstring>
#include <ctime>
#include "fornani/automa/states/Dogfight.hpp"
#include "fornani/automa/states/Dojo.hpp"
#include "fornani/automa/states/MainMenu.hpp"
#include "fornani/automa/states/Trial.hpp"
#include "fornani/graphics/Colors.hpp"
#include "fornani/gui/ActionContextBar.hpp"
#include "fornani/setup/WindowManager.hpp"
#include "fornani/utils/Math.hpp"
#include "fornani/utils/Random.hpp"

namespace fornani {

static double average_frame_time{};

Game::Game(char** argv, WindowManager& window, AppContext& context, capo::IEngine& audio_engine) : m_context{&context}, services(argv, context, window, audio_engine), m_screencap_timer{8} {
	m_loading_screen.emplace(services);
	services.events.set_language_event.attach_to(m_slot, &Game::set_language, this);
}

void Game::run(capo::IEngine& audio_engine, bool demo, int room_id, std::filesystem::path levelpath, sf::Vector2f player_position) {

	services.stopwatch.start();

	/* Set up ImGui Context */
	auto imgui_context = ImGui::CreateContext();
	ImGui::SetCurrentContext(imgui_context);
	ImGuiIO& io = ImGui::GetIO();
	io.Fonts->AddFontDefault();
	// NANI_LOG_INFO(m_logger, "ImGui IO.Fonts size: {}", io.Fonts->Fonts.size);
	if (!ImGui::SFML::Init(services.window->get())) {
		NANI_LOG_ERROR(m_logger, "ImGui-SFML failed to initialize the window.");
		shutdown();
		return;
	}

	m_background = std::make_unique<graphics::Background>(services, "black");
	m_wallpaper.setSize(services.window->f_screen_dimensions());

	m_context->loader.add([&] { services.data.load_localized_data(*m_context); }, "load localized data");
	/*for (auto [i, save] : std::views::enumerate(services.data.files)) {
		m_context->loader.add([&] { services.data.load_progress(player, static_cast<int>(i)); });
	}*/

	services.set_editor(false);

	measurements.win_size.x = services.window->get().getSize().x;
	measurements.win_size.y = services.window->get().getSize().y;

	gui::ActionContextBar ctx_bar(services);

	NANI_LOG_INFO(m_logger, "Success");
	services.stopwatch.stop();
	services.stopwatch.print_time("game started");

	services.window->get().setVisible(true);
	while (services.window->get().isOpen()) {

		auto smp = random::percent_chance(10) ? 1 : 0;
		rng_test.sample += smp;
		++rng_test.total;

		if (services.state_controller.actions.test(automa::Actions::shutdown)) {
			NANI_LOG_INFO(m_logger, "Shutdown");
			break;
		}

		// load assets
		if (!m_context->loader.finished()) { NANI_LOG_INFO(m_logger, "Entered loading loop"); }

		while (!m_context->loader.finished()) {
			while (std::optional const event = services.window->get().pollEvent()) {
				if (event->is<sf::Event::Closed>()) {
					shutdown();
					return;
				}
			}
			m_context->loader.update();

			services.window->get().clear(colors::ui_black);
			if (m_loading_screen) { m_loading_screen->render(services.window->get(), m_context->loader.progress()); }
			services.window->get().display();
		}

		if (m_loading_screen) {
			services.stopwatch.benchmark("Loader finished.");
			m_loading_screen.reset();
			services.ticker.reset();
			player.emplace(services);
			game_state.emplace(services, *player, *m_context, automa::MenuType::main);
			m_cursor.emplace(services, "mouse_cursor", sf::Vector2i{8, 8});
			if (demo) {
				services.debug_flags.set(automa::DebugFlags::demo_mode);
				flags.set(GameFlags::in_game);
				services.data.load_progress(*player, services.editor_settings.save_file);
				game_state->set_current_state(std::make_unique<automa::Dojo>(services, *player, room_id));
				services.state_controller.demo_level = room_id;
				NANI_LOG_INFO(m_logger, "Launching demo in room {} from folder {} ", room_id, levelpath.filename().string());
				services.state_controller.player_position = player_position;
				player->set_demo_position(player_position);
				player->place_at_demo_position();
				player->set_direction(Direction{LR::left});
			}
		}

		if (!player) { continue; }
		if (!game_state) { continue; }

		auto& window = services.window->get();
		services.ticker.start_frame();
		auto t0 = std::chrono::steady_clock::now();
		while (true) {
			auto start = std::chrono::steady_clock::now();
			auto event = window.pollEvent();

			if (!event) { break; }
			if (event->is<sf::Event::Closed>()) {
				shutdown();
				return;
			}
			if (event->is<sf::Event::FocusLost>()) { services.input_system.flush_inputs(); }

			if (auto const* key_pressed = event->getIf<sf::Event::KeyPressed>()) {
				if (key_pressed->scancode == sf::Keyboard::Scancode::F12) { continue; }
#if !defined(FORNANI_PRODUCTION)
				if (key_pressed->scancode == sf::Keyboard::Scancode::Space) { m_screencap_timer.start(); }
				if (key_pressed->control) {
					if (key_pressed->scancode == sf::Keyboard::Scancode::Left) {
						debug::mode = cycle_presentation_mode(debug::mode, -1);
					} else if (key_pressed->scancode == sf::Keyboard::Scancode::Right) {
						debug::mode = cycle_presentation_mode(debug::mode, 1);
					}
				}
				if (key_pressed->scancode == sf::Keyboard::Scancode::P && key_pressed->control) {

					services.toggle_debug();
					if (flags.test(GameFlags::playtest)) {
						flags.reset(GameFlags::playtest);
						services.soundboard.flags.menu.set(audio::Menu::forward_switch);
					} else {
						flags.set(GameFlags::playtest);
						services.soundboard.flags.menu.set(audio::Menu::backward_switch);
					}
				}
				if (key_pressed->scancode == sf::Keyboard::Scancode::R && key_pressed->control) { restart_trial(levelpath); }
				if (key_pressed->scancode == sf::Keyboard::Scancode::Y) {
					auto view = services.window->get_view();
					view.zoom(0.75f);
					services.window->get().setView(view);
					m_zooming = !m_zooming;
				}
#endif

				if (key_pressed->scancode == sf::Keyboard::Scancode::Escape) { m_game_menu = {}; }
			}

			// removed SFML input detection
			/*if (auto const* joystick_moved = event->getIf<sf::Event::JoystickMoved>()) {
				auto jx = sf::Joystick::getAxisPosition(joystick_moved->joystickId, sf::Joystick::Axis::X);
				auto jy = sf::Joystick::getAxisPosition(joystick_moved->joystickId, sf::Joystick::Axis::Y);
				services.input_system.set_joystick_throttle(sf::Vector2f{jx, jy});
			}*/

			if (window.hasFocus()) { services.input_system.handle_event(*event); }
			ImGui::SFML::ProcessEvent(services.window->get(), *event);
		}

		SteamAPI_RunCallbacks();

		auto t1 = std::chrono::steady_clock::now();
		bool has_focus = services.window->get().hasFocus();
		if (!has_focus) {}
		services.ticker.tick([this, has_focus, &ctx_bar = ctx_bar, &services = services, &audio_engine = audio_engine] {
			services.input_system.sync_mouse(services.window->get());
			if (has_focus) { services.input_system.update(); }
			services.music_player.update(services.ticker.dt.count());
			if (services.input_system.digital(input::DigitalAction::menu_back).triggered && m_game_menu) {
				if (m_game_menu.value()->get_current_state().is_ready()) {
					m_game_menu.value()->get_current_state().on_exit();
					m_game_menu.reset();
					services.soundboard.flags.menu.set(audio::Menu::backward_switch);
				}
			}
			if (m_game_menu) {
				m_game_menu.value()->get_current_state().tick_update(services, audio_engine);
			} else {
				game_state->get_current_state().tick_update(services, audio_engine);
			}
			services.soundboard.play_sounds(audio_engine, services);
			if (services.a11y.is_action_ctx_bar_enabled()) { ctx_bar.update(services); }
			if (game_state->get_current_state().flags.test(automa::GameStateFlags::settings_request)) {
				m_game_menu = std::make_unique<automa::StateManager>(services, *player, *m_context, automa::MenuType::settings);
				game_state->get_current_state().flags.reset(automa::GameStateFlags::settings_request);
			}
			if (game_state->get_current_state().flags.test(automa::GameStateFlags::controls_request)) {
				m_game_menu = std::make_unique<automa::StateManager>(services, *player, *m_context, automa::MenuType::controls);
				game_state->get_current_state().flags.reset(automa::GameStateFlags::controls_request);
			}
			if (game_state->get_current_state().get_type() == automa::StateType::menu) { m_background->update(services); }
			services.input_system.flush_mouse_input();
		});

		if (m_game_menu) {
			m_game_menu.value()->get_current_state().frame_update(services);
			m_game_menu.value()->get_current_state().clear_back_button();
		} else {
			game_state->get_current_state().frame_update(services);
		}

		if (services.state_controller.actions.consume(automa::Actions::screenshot)) { take_screenshot(services.window->screencap); }
		if (services.state_controller.actions.consume(automa::Actions::restart)) { restart_trial(levelpath); }

		ImGui::SetMouseCursor(ImGuiMouseCursor_None);
		ImGuiIO& io = ImGui::GetIO();
		io.IniFilename = NULL;
		io.LogFilename = NULL;
		if (m_screencap_timer.running()) { flags.reset(GameFlags::draw_cursor); }
		io.MouseDrawCursor = flags.test(GameFlags::draw_cursor);
		services.window->get().setMouseCursorVisible(io.MouseDrawCursor);
		ImGui::SFML::Update(services.window->get(), m_frame_tracker.get_elapsed_time());
		m_frame_tracker.update();
		if (services.ticker.every_x_frames(default_framerate_limit_v)) { average_frame_time = m_frame_tracker.get_average_frame_time(); }
		if (flags.test(GameFlags::playtest)) { playtester_portal(services.window->get()); }
		flags.test(GameFlags::playtest) || demo || services.input_system.is_steam_overlay_open() ? flags.set(GameFlags::draw_cursor) : flags.reset(GameFlags::draw_cursor);

		// rendering
		draw_wallpaper();

		if (m_game_menu) {
			m_game_menu.value()->get_current_state().render(services, services.window->get());
		} else {
			game_state->get_current_state().render(services, services.window->get());
		}

		if (services.a11y.is_action_ctx_bar_enabled()) { ctx_bar.render(services.window->get()); }
		if (m_cursor) {
			m_cursor->set_position(services.input_system.get_mouse_position());
			if (services.input_system.is_mouse_active()) { services.window->get().draw(*m_cursor); }
		}
		if (debug::is_debug()) { services.music_player.debug_imgui(); }

#if !defined(FORNANI_PRODUCTION)
		ImGui::SFML::Render(services.window->get());
#endif
		auto t2 = std::chrono::steady_clock::now();
		services.window->get().display();
		auto t3 = std::chrono::steady_clock::now();

		services.ticker.end_frame();

		if (!m_game_menu) { game_state->process_state(services, *player, *this); }

		m_screencap_timer.update();
		if (m_screencap_timer.is_almost_complete()) { take_screenshot(services.window->screencap, false); }
	}
	shutdown();
}

void Game::shutdown() { ImGui::SFML::Shutdown(); }

void Game::draw_wallpaper() {
	auto entire_window = sf::View(sf::FloatRect{{}, sf::Vector2f{sf::VideoMode::getDesktopMode().size}});
	m_wallpaper.setFillColor(game_state->get_current_state().get_context().get_black(services));
	m_wallpaper.setSize(sf::Vector2f{services.window->get().getSize()});
	services.window->get().clear();
	if (services.window->is_fullscreen()) { services.window->get().setView(entire_window); }
	services.window->get().draw(m_wallpaper);
	if (game_state->get_current_state().get_type() == automa::StateType::menu) { m_background->render(services, services.window->get(), {}); }
	if (!m_zooming) { services.window->restore_view(); }
}

void Game::set_language(AppContext& context, std::string_view label) {
	m_context->localization.set_language(label);
	m_context->settings.set_language(label);
	services.notifications.push_notification(services, services.data.gui_text["notifications"]["set_language"].as_string());
	// game_state->get_current_state().get_context().console = std::make_unique<gui::Console>(services, services.text.basic, "set_language", gui::OutputType::gradual);
}

void Game::playtester_portal(sf::RenderWindow& window) {
	if (!flags.test(GameFlags::playtest)) { return; }
	if (!player) { return; }
	if (!game_state) { return; }

	auto const& map = game_state->get_current_state().get_map();

	bool* b_debug{};
	static bool limit_framerate{true};
	static int frame_limit{default_framerate_limit_v};
	float const PAD = 10.0f;
	static int corner = 1;
	ImGuiIO& io = ImGui::GetIO();
	io.FontGlobalScale = 1.0;
	ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
	if (corner != -1) {
		ImGuiViewport const* viewport = ImGui::GetMainViewport();
		ImVec2 work_pos = viewport->WorkPos; // Use work area to avoid menu-bar/task-bar, if any!
		ImVec2 work_size = viewport->WorkSize;

		ImVec2 window_pos, window_pos_pivot;
		window_pos.x = (corner & 1) ? (work_pos.x + work_size.x - PAD) : (work_pos.x + PAD);
		window_pos.y = (corner & 2) ? (work_pos.y + work_size.y - PAD) : (work_pos.y + PAD);
		window_pos_pivot.x = (corner & 1) ? 1.0f : 0.0f;
		window_pos_pivot.y = (corner & 2) ? 1.0f : 0.0f;
		ImGui::SetNextWindowPos(window_pos, ImGuiCond_Always, window_pos_pivot);
		window_flags |= ImGuiWindowFlags_NoMove;
		ImGui::SetNextWindowBgAlpha(0.95f); // Transparent background
		if (ImGui::Begin("Playtester Portal", b_debug, window_flags)) {
			ImGui::Text("Playtester Portal");
			ImGui::Separator();
			ImGuiTabBarFlags tab_bar_flags = ImGuiTabBarFlags_None;
			if (ImGui::BeginTabBar("MyTabBar", tab_bar_flags)) {
				if (ImGui::BeginTabItem("General")) {
					ImGui::Checkbox("Limit Framerate", &limit_framerate);
					ImGui::InputInt("Frame Limit", &frame_limit);
					limit_framerate ? services.window->get().setFramerateLimit(frame_limit) : services.window->get().setFramerateLimit(0);
					if (ImGui::Button("Dogfight")) { game_state->set_current_state(std::make_unique<automa::Dogfight>(services, *player, automa::dogfight_id_v)); }
					if (ImGui::Button("Exit to Main Menu")) { game_state->set_current_state(std::make_unique<automa::MainMenu>(services, *player, *m_context)); }
					ImGui::Text("In Game? %s", services.in_game() ? "Yes" : "No");
					ImGui::Text("debug mode: %s", services.debug_mode() ? "Enabled" : "Disabled");
					ImGui::Text("demo mode: %s", services.demo_mode() ? "Enabled" : "Disabled");
					if (ImGui::Button("Toggle Debug Mode")) { services.toggle_debug(); }
					if (ImGui::Button("Toggle Demo Mode")) { services.debug_flags.test(automa::DebugFlags::demo_mode) ? services.debug_flags.reset(automa::DebugFlags::demo_mode) : services.debug_flags.set(automa::DebugFlags::demo_mode); }
					ImGui::Separator();
					ImGui::Text("Rendering");
					ImGui::Text("Draw Calls: %i", debug::draw_calls);
					ImGui::SliderInt("Calls", &debug::draw_calls, 0, 500, "%i", ImGuiSliderFlags_NoInput | ImGuiSliderFlags_Logarithmic);
					debug::draw_calls = 0;
					ImGui::Text("World Time: %s", services.world_clock.get_string().c_str());
					ImGui::Text("Time of Day: %s", services.world_clock.tod_as_string(services.world_clock.get_time_of_day()));
					ImGui::Text("Previous Time of Day: %s", services.world_clock.tod_as_string(services.world_clock.get_previous_time_of_day()));
					ImGui::Text("World Clock Transition: %f", services.world_clock.get_transition());
					ImGui::Text("World Clock RNG (weekly): %f", services.world_clock.get_rng(WorldClockInterval::week));
					ImGui::Text("World Clock RNG (daily): %f", services.world_clock.get_rng(WorldClockInterval::day));
					ImGui::Text("World Clock RNG (hourly): %f", services.world_clock.get_rng(WorldClockInterval::hour));
					ImGui::Separator();
					static int clock_speed{services.world_clock.get_rate()};
					if (ImGui::Button("Dawn")) { services.world_clock.set_time(5, 59); }
					if (ImGui::Button("Morning")) { services.world_clock.set_time(6, 59); }
					if (ImGui::Button("Dusk")) { services.world_clock.set_time(17, 59); }
					if (ImGui::Button("Night")) { services.world_clock.set_time(18, 59); }
					ImGui::Text("World clock transitioning? %s", services.world_clock.is_transitioning() ? "yes" : "no");
					ImGui::SliderInt("Clock Speed", &clock_speed, 4, 196);
					services.world_clock.set_speed(clock_speed);
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Camera")) {
					ImGui::Text("Target Position: (%.2f, %.2f)", services.camera_controller.get_position().x, services.camera_controller.get_position().y);
					ImGui::Text("Actual Position: (%.2f, %.2f)", player->get_actual_camera_position().x, player->get_actual_camera_position().y);
					ImGui::Text("Player Camera Position: (%.2f, %.2f)", player->get_camera_position().x, player->get_camera_position().y);
					ImGui::Text("Camera state: %s", services.camera_controller.is_free() ? "free" : "constrained");
					if (auto const anpos = services.camera_controller.get_anchor_position()) { ImGui::Text("Anchor Position: (%.2f, %.2f)", anpos->x, anpos->y); }
					ImGui::Text("Anchor weight: %.3f", services.camera_controller.get_anchor_weight());
					static int freq = 6;
					static float ener = 2.4f;
					static int time = 900;
					static int damp = 30;
					ImGui::SliderInt("freq", &freq, 1, 30);
					ImGui::SliderFloat("energy", &ener, 0.1f, 5.f, "%.3f");
					ImGui::SliderInt("time", &time, 40, 2000);
					ImGui::SliderInt("dampen", &damp, 1, 500);
					if (ImGui::Button("Shake")) { services.camera_controller.shake(freq, ener, time, damp); }
					if (ImGui::Button("Toggle Freedom")) { services.camera_controller.is_free() ? services.camera_controller.constrain() : services.camera_controller.free(); }
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Ticker")) {
					ImGui::Text("Ticker");
					ImGui::Text("dt: %.8f", services.ticker.dt.count());
					ImGui::Text("accumulator: %.8f", services.ticker.accumulator.count());
					ImGui::Text("residue: %.8f", services.ticker.residue.count());
					ImGui::Separator();
					ImGui::Text("Seconds Passed: %.2f", services.ticker.seconds_passed.count());
					ImGui::Text("Total Seconds Passed: %.2f", services.ticker.total_seconds_passed.count());
					ImGui::Text("Seconds Passed In-Game: %.2f", services.ticker.in_game_seconds_passed.count());
					ImGui::Text("Milliseconds Passed: %.0f", services.ticker.total_milliseconds_passed.count());
					ImGui::Text("Total Ticks: %if", services.ticker.ticks);
					ImGui::Text("Ticks Per Frame: %.2f", services.ticker.ticks_per_frame);
					ImGui::Text("Frames Per Second: %.2f", services.ticker.fps);
					ImGui::Text("Average Frame Time: %.4fms", average_frame_time);
					ImGui::Separator();
					if (ImGui::SliderFloat("DeltaTime Scalar", &services.ticker.global_scalar, 0.0f, 2.f, "%.3f")) { services.ticker.scale_dt(); };
					if (ImGui::Button("Reset")) { services.ticker.reset_dt(); }

					ImGui::Text("Ticker Freeze-Frame");
					ImGui::ProgressBar(services.ticker.get_freezeframe(), {300.f, 4.f}, "");
					ImGui::Text("Ticker Slowdown");
					ImGui::ProgressBar(services.ticker.get_slowdown(), {300.f, 4.f}, "");
					ImGui::Text("DT Scalar: %.4f", services.ticker.dt_scalar);
					if (ImGui::Button("Slowdown Test")) { services.ticker.slow_down(0.7f, 0.2f, 0.4f); }
					if (ImGui::Button("Freezeframe Test")) { services.ticker.freeze_frame(0.18f); }
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Save")) {
					if (ImGui::Button("Generate save jsons")) { services.data.generate_save_jsons(); }
					if (ImGui::Button("Generate save binaries")) { services.data.generate_save_binaries(); }
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("World")) {
					if (map) {
						ImGui::Separator();
						if (ImGui::Button("Reveal World in MiniMap")) {
							for (auto const& entry : services.data.map_table["rooms"].as_array()) { services.data.reveal_room(entry["room_id"].as<int>()); }
						}
						if (ImGui::Button("Warm up")) { map->get().set_warmed_up(true); }
						if (ImGui::Button("Freeze")) { map->get().set_warmed_up(false); }
						ImGui::Separator();
						map->get().debug();
						ImGui::Separator();
						ImGui::Text("Room ID: %i", map->get().room_id);
						ImGui::Text("Zone ID: %u", map->get().get_zone_id());
						ImGui::Text("Save Point ID: %i", services.state_controller.save_point_id);
						ImGui::Text("Zone State: %u", services.data.get_zone_state(map->get().get_zone_id()));
						ImGui::Text("Temperature: %.2f", map->get().get_temperature());
						ImGui::Separator();
						ImGui::SeparatorText("Entities");
						ImGui::Text("Active Loot: %i", map->get().active_loot.size());
						ImGui::Indent();
						for (auto& loot : map->get().active_loot) { ImGui::Text("Loot Size: %i", loot.get_size()); }
						ImGui::Text("Active Projectiles: %i", map->get().active_projectiles.size());
						ImGui::Text("Active Falling Blocks: %i", map->get().falling_blocks.size());
						ImGui::Text("Active Emitters: %i", map->get().get_active_emitters_size());
						ImGui::Separator();
						ImGui::Text("Registered Colliders: %i", map->get().num_colliders());
						ImGui::Text("Registered Chunks: %i", map->get().num_registered_chunks());
						if (ImGui::TreeNode("Chunk Collisions")) {
							for (auto i = 0; i < map->get().num_registered_chunks(); ++i) { ImGui::Text("Colliders in chunk %i: %i", i, map->get().num_colliders_in_chunk(i)); }
							ImGui::TreePop();
						}
						ImGui::Text("Collision checks: %i", debug::collision_checks);
						ImGui::Text("Collision calculations: %i", debug::collision_resolutions);

						ImGui::Separator();
						ImGui::Text("Calculated chunks for player:");
						if (player->has_collider()) {
							for (auto const& chunk : player->get_collider().print_chunks()) {
								ImGui::SameLine();
								ImGui::Text("[%s]", chunk);
							}
						}
						if (ImGui::CollapsingHeader("World Loot")) {
							for (auto const& entry : services.data.loot_register()) { ImGui::Text("%i of %s", entry.second, entry.first.c_str()); }
						}
						if (ImGui::CollapsingHeader("Opened Chests")) {
							for (auto const& c : services.data.opened_chests) { ImGui::Text("%llu", c); }
						}
					}
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Data")) {
					ImGui::Text("Destroyed Inspectables: ");
					for (auto& i : services.data.get_destroyed_inspectables()) { ImGui::Text("%i, ", i); }
					ImGui::SeparatorText("Bestiary: ");
					for (auto const& e : services.data.get_bestiary()) { ImGui::Text("%s: %i", e.tag, e.fallen); }
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Tests")) {
					if (ImGui::Button("Test Notification")) { services.notifications.push_notification(services, "This is a test notification."); }
					ImGui::Text("Angle");
					if (ImGui::Button("Test")) { NANI_LOG_DEBUG(m_logger, "Pressed"); }
					ImGui::Text("{-1.f, 1.f} ; down-left: %.2f", util::get_angle_from_direction({-1.f, 1.f}));
					ImGui::Text("{1.f, -1.f} ; top-right: %.2f", util::get_angle_from_direction({1.f, -1.f}));
					ImGui::Text("{1.f, 0.f} ; horiz-right: %.2f", util::get_angle_from_direction({1.f, 0.f}));
					ImGui::Separator();
					ImGui::Text("Parity");
					ImGui::Text("-1 and 2: %s", util::same_parity(-1.f, 2.f) ? "Yes" : "No");
					ImGui::Text("3 and 5: %s", util::same_parity(3.f, 5.f) ? "Yes" : "No");
					ImGui::Text("-0.001 and 5: %s", util::same_parity(-0.001f, 5.f) ? "Yes" : "No");
					ImGui::Text("-0.1 and -5: %s", util::same_parity(-0.1f, -5.f) ? "Yes" : "No");
					ImGui::Separator();
					ImGui::Text("Random");
					ImGui::Text("Ten percent chance: %.2f", static_cast<float>(rng_test.sample) / static_cast<float>(rng_test.total));
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Input")) {
					static util::Cooldown left_triggered{128};
					if (services.input_system.direction_triggered(input::AnalogAction::move, input::MoveDirection::left)) { left_triggered.start(); }
					auto d = services.input_system.last_device_used();
					ImGui::Text("Current Input Device: %s", d == input::InputDevice::gamepad ? "Gamepad" : d == input::InputDevice::keyboard ? "Keyboard" : "None");
					ImGui::SeparatorText("Input Queries");
					ImGui::Text("Jump............: %s", services.input_system.digital(input::DigitalAction::jump).held ? "held" : "");
					ImGui::Text("Shoot...........: %s", services.input_system.digital(input::DigitalAction::shoot).held ? "held" : "");
					ImGui::Text("Open Inventory..: %s", services.input_system.digital(input::DigitalAction::inventory).held ? "held" : "");
					ImGui::Text("Close Inventory.: %s", services.input_system.digital(input::DigitalAction::menu_close).held ? "held" : "");
					ImGui::Text("Slide...........: %s", services.input_system.digital(input::DigitalAction::slide).held ? "held" : "");
					ImGui::Text("Left............: %s", services.input_system.direction_held(input::AnalogAction::move, input::MoveDirection::left) ? "held" : "");
					ImGui::Text("Right...........: %s", services.input_system.direction_held(input::AnalogAction::move, input::MoveDirection::right) ? "held" : "");
					ImGui::Text("Up..............: %s", services.input_system.direction_held(input::AnalogAction::move, input::MoveDirection::up) ? "held" : "");
					ImGui::Text("Down............: %s", services.input_system.direction_held(input::AnalogAction::move, input::MoveDirection::down) ? "held" : "");
					ImGui::Text("Left Triggered..: %i", left_triggered.get());
					ImGui::Text("Movement cooldown.....: %i", player->controller.get_movement_cooldown());
					ImGui::SeparatorText("Key Repeat");
					ImGui::Text("Up..............: %s", services.input_system.menu_move(input::MoveDirection::up, input::DigitalActionQueryType::repeat) ? "pulse" : "");
					ImGui::Text("Down............: %s", services.input_system.menu_move(input::MoveDirection::down, input::DigitalActionQueryType::repeat) ? "pulse" : "");
					ImGui::Text("Left............: %s", services.input_system.menu_move(input::MoveDirection::left, input::DigitalActionQueryType::repeat) ? "pulse" : "");
					ImGui::Text("Right...........: %s", services.input_system.menu_move(input::MoveDirection::right, input::DigitalActionQueryType::repeat) ? "pulse" : "");
					ImGui::SeparatorText("Gamepad and Joystick");
					ImGui::Text("Joystick Raw Input (LEFT): %.3f", services.input_system.analog_axis_value(services.input_system.analog(input::AnalogAction::move), input::MoveDirection::left));
					ImGui::Text("Joystick Raw Input (RIGHT): %.3f", services.input_system.analog_axis_value(services.input_system.analog(input::AnalogAction::move), input::MoveDirection::right));
					ImGui::Text("Joystick Sensitivity: [%.2f, %.2f]", services.input_system.get_joystick_sensitivity().x, services.input_system.get_joystick_sensitivity().y);
					ImGui::Text("Joystick Thresholds: [%.2f, %.2f]", services.input_system.get_joystick_threshold().x, services.input_system.get_joystick_threshold().y);
					ImGui::Text("Move Input: %.3f", services.input_system.analog(input::AnalogAction::move).x);
					ImGui::Text("Pan Input: %.3f", services.input_system.analog(input::AnalogAction::pan).y);
					ImGui::Text("Menu Pan Input: %.3f", services.input_system.analog(input::AnalogAction::map_pan).y);
					ImGui::Text("Prev Menu Pan Input: %.3f", services.input_system.analog(input::AnalogAction::map_pan).prev_y);
					ImGui::Text("Gamepad Status: %s", services.input_system.is_gamepad_connected() ? "Connected" : "Disconnected");
					ImGui::Text("Controller Handle: %i", static_cast<std::uint64_t>(services.input_system.get_controller_handle()));
					ImGui::Text("Current Action Set:");
					ImGui::SameLine();
					switch (services.input_system.get_active_action_set()) {
					case input::ActionSet::END: ImGui::Text("<invalid>"); break;
					case input::ActionSet::Platformer: ImGui::Text("Platformer"); break;
					case input::ActionSet::Menu: ImGui::Text("Menu"); break;
					}
					ImGui::SeparatorText("Joystick Sensitivity");
					auto sensitivity = services.input_system.get_joystick_sensitivity();
					if (ImGui::SliderFloat("Sensitivity X", &sensitivity.x, 0.f, 1.f, "%.2f")) { services.input_system.set_joystick_sensitivity(sensitivity); }
					if (ImGui::SliderFloat("Sensitivity Y", &sensitivity.y, 0.f, 1.f, "%.2f")) { services.input_system.set_joystick_sensitivity(sensitivity); }
					ImGui::SeparatorText("Mouse");
					ImGui::Text("Left Mouse Button: %s", services.input_system.left_clicked() ? "clicked" : "");
					ImGui::Text("Mouse Active: %s", services.input_system.is_mouse_active() ? "Yes" : "No");

					left_triggered.update();
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("RNG / Travel")) {
					ImGui::Text("Vendor Seed: %u", random::get_vendor_seed());
					ImGui::Separator();

					ImGui::Text("Room Deque: ");
					for (auto [i, room] : std::views::enumerate(player->visit_history.get_list())) {
						ImGui::Text("%i, ", room);
						if (i % 6 != 5) { ImGui::SameLine(); }
					}
					ImGui::NewLine();
					ImGui::Text("Collapsed List: ");
					for (auto room : player->visit_history.collapsed_path()) {
						ImGui::Text("%i, ", room);
						ImGui::SameLine();
					}
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Time Trials")) {
					auto list = services.data.time_trial_registry.readout_attempts(9902);
					if (list) {
						for (auto const& time : list.value()) { ImGui::Text("%.3f", time.time); }
					}
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("NPC")) {
					ImGui::Separator();
					for (auto& entry : services.data.npc_locations) {
						ImGui::Text("NPC: %i", entry.first);
						ImGui::SameLine();
						ImGui::Text(" ; Location: %i", entry.second);
					}
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Enemy")) {
					ImGui::Separator();
					for (auto& entry : services.data.fallen_enemies) {
						ImGui::Text("Room ID: %i", entry.code.first);
						ImGui::SameLine();
						ImGui::Text(" ; External ID: %i", entry.code.second);
						ImGui::SameLine();
						ImGui::Text(" ; Respawn Distance: %i", entry.respawn_distance);
						if (entry.permanent) {
							ImGui::SameLine();
							ImGui::Text(" ; permanent");
						}
					}
					ImGui::Separator();
					static int t_room{};
					ImGui::InputInt("Test", &t_room);
					ImGui::Text("Distance Traveled from 223: %i", player->visit_history.distance_traveled_from(t_room));
					ImGui::Text("Visit History: ");
					ImGui::Separator();
					ImGui::Text("Room Deque: ");
					for (auto [i, room] : std::views::enumerate(player->visit_history.get_list())) {
						ImGui::Text("%i, ", room);
						if (i % 6 != 5) { ImGui::SameLine(); }
					}
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Audio")) {
					ImGui::Separator();
					ImGui::Text("Music Volume %f", services.music_player.get_volume());
					ImGui::Text("Music Volume Base %f", services.music_player.volume.get_base());
					ImGui::Text("Soundboard Volume Base %f", services.soundboard.volume.get_base());
					ImGui::Text("Sound pool size: %i", static_cast<int>(services.soundboard.number_of_playng_sounds()));
					ImGui::Separator();
					if (ImGui::BeginTabBar("NPCs", tab_bar_flags)) {
						if (ImGui::BeginTabItem("Bryn")) {
							for (auto i = 0; i <= static_cast<int>(audio::NPCBryn::oeugh); ++i) {
								ImGui::PushID(i);
								if (ImGui::Button("OOO##i")) { services.soundboard.npc_map.at("bryn")(i); }
								ImGui::PopID();
							}
							ImGui::EndTabItem();
						}
						if (ImGui::BeginTabItem("Minigus")) {
							for (auto i = 0; i <= static_cast<int>(audio::NPCMinigus::grunt); ++i) {
								ImGui::PushID(i);
								if (ImGui::Button("OOO##i")) { services.soundboard.npc_map.at("minigus")(i); }
								ImGui::PopID();
							}
							ImGui::EndTabItem();
						}
						if (ImGui::BeginTabItem("Mirin")) {
							for (auto i = 0; i <= static_cast<int>(audio::NPCMirin::haha); ++i) {
								ImGui::PushID(i);
								if (ImGui::Button("OOO##i")) { services.soundboard.npc_map.at("mirin")(i); }
								ImGui::PopID();
							}
							ImGui::EndTabItem();
						}
						if (ImGui::BeginTabItem("Willett")) {
							for (auto i = 0; i <= static_cast<int>(audio::NPCDrWillett::yes); ++i) {
								ImGui::PushID(i);
								if (ImGui::Button("OOO##i")) { services.soundboard.npc_map.at("dr_willett")(i); }
								ImGui::PopID();
							}
							ImGui::EndTabItem();
						}
						if (ImGui::BeginTabItem("Loth")) {
							for (auto i = 0; i <= static_cast<int>(audio::NPCLoth::nani); ++i) {
								ImGui::PushID(i);
								if (ImGui::Button("OOO##i")) { services.soundboard.npc_map.at("loth")(i); }
								ImGui::PopID();
							}
							ImGui::EndTabItem();
						}
						ImGui::EndTabBar();
					}
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("Story")) {
					ImGui::SeparatorText("Cutscenes");
					ImGui::Text("Cutscene Active (svc)? %s", services.state_flags.test(automa::StateFlags::cutscene) ? "Yes" : "No");
					ImGui::Text("Cutscene Active (plr)? %s", player->has_flag_set(player::PlayerFlags::cutscene) ? "Yes" : "No");
					ImGui::Text("Number of active cutscenes: %i", game_state->get_current_state().get_context().cutscene_catalog.cutscenes.size());
					if (game_state->get_current_state().get_context().cutscene_catalog.cutscenes.size() > 0) {
						ImGui::Text("Current cutscene progress: %i", game_state->get_current_state().get_context().cutscene_catalog.cutscenes.at(0)->get_progress());
					}
					ImGui::SeparatorText("Quest Info");
					for (auto i = 0; i < services.quest_registry.get_size(); ++i) {
						auto const& meta = services.quest_registry.get_quest_metadata(i);
						auto tag = meta.get_tag().data();
						if (services.quest_table.get_quest_progression(tag) == 0) { continue; }
						ImGui::Separator();
						ImGui::Text(services.quest_table.print_progressions(tag).c_str());
					}
					ImGui::Separator();
					ImGui::Text("Piggybacking? %s", static_cast<bool>(player->piggybacker) ? "Yes" : "No");
					ImGui::Separator();
					ImGui::Text("Quest Progress:");
					ImGui::Separator();
					ImGui::Text("Stats:");
					ImGui::Text("Death count: %i", services.stats.player.death_count.get_count());
					ImGui::Text("Bullets fired: %i", services.stats.player.bullets_fired.get_count());
					ImGui::Text("Guns collected: %i", services.stats.player.guns_collected.get_count());
					ImGui::Text("Items collected: %i", services.stats.player.items_collected.get_count());
					ImGui::Text("Orbs collected: %i", services.stats.treasure.total_orbs_collected.get_count());
					ImGui::Text("Blue orbs collected: %i", services.stats.treasure.blue_orbs.get_count());
					ImGui::Text("Highest indicator amount: %i", services.stats.treasure.highest_indicator_amount.get_count());
					ImGui::Text("Rooms discovered: %i", services.stats.world.rooms_discovered.get_count());
					ImGui::Text("Enemies killed: %i", services.stats.enemy.enemies_killed.get_count());
					ImGui::EndTabItem();
				}
				if (services.in_game()) {
					static float player_hp{};
					if (ImGui::BeginTabItem("Player")) {
						player->health.debug();
						if (ImGui::BeginTabBar("PlayerTabBar", tab_bar_flags)) {
							if (ImGui::BeginTabItem("General")) {
								ImGui::Text("Player");
								ImGui::Separator();
								ImGui::Text("Distant Vicinity: %i", player->distant_vicinity.vertices.size());
								ImGui::Text("Last Requested Direction: %s", player->controller.last_requested_direction().print().c_str());
								ImGui::Text("Desired Direction: %s", player->get_desired_direction().print().c_str());
								ImGui::Text("Actual Direction: %s", player->get_actual_direction().print().c_str());
								ImGui::Text("Movement Direction: %s", player->directions.movement.print().c_str());
								ImGui::Text("Input Direction: %s", player->directions.input.print().c_str());
								ImGui::Text("Collider Direction: %s", player->get_collider().get_direction().print().c_str());
								ImGui::Text("Ability Direction: %s", player->controller.get_ability_direction().print().c_str());
								ImGui::Separator();
								ImGui::Text("Grounded? %s", player->grounded() ? "Yes" : "No");
								ImGui::Text("Slide Grounded? %s", player->get_collider().slide_grounded() ? "Yes" : "No");
								ImGui::Text("Perma Grounded? %s", player->get_collider().perma_grounded() ? "Yes" : "No");
								ImGui::Text("On Water Surface? %s", player->on_water_surface() ? "Yes" : "No");
								ImGui::Text("Horizontal Movement: %f", player->controller.horizontal_movement());
								ImGui::Text("Push Time: %i", player->cooldowns.push.get());
								ImGui::Text("Acceleration Multiplier: %f", player->get_collider().acceleration_multiplier);
								ImGui::SeparatorText("Player Momentum");
								static sf::Vector2f force{};
								ImGui::SliderFloat("X", &force.x, -10.f, 10.f, "%.3f");
								ImGui::SliderFloat("y", &force.y, -10.f, 10.f, "%.3f");
								if (ImGui::Button("Apply Momentum")) { player->apply_impulse(force); }
								ImGui::Text("Has Momentum? %s", player->get_collider().has_flag_set(shape::ColliderFlags::momentum) ? "Yes" : "No");
								auto total = sf::Vector2f{};
								for (auto v : player->accumulated_momentum) { total += v; }
								ImGui::Text("Accumumalted Momentum: (%.1f, %.1f)", total.x, total.y);
								ImGui::Text("Accumumalted Momentum Count: %i", player->accumulated_momentum.size());
								ImGui::Separator();
								ImGui::SliderFloat("Antenna Force", &player->physics_stats.antenna_force, 0.1f, 3.f);
								ImGui::SliderFloat("Antenna Friction", &player->physics_stats.antenna_friction, 0.8f, 1.f);
								ImGui::Separator();
								ImGui::Text("Stunned? %s", player->is_stunned() ? "Yes" : "No");
								if (ImGui::Button("Stun")) { player->stun(); }
								if (ImGui::Button("Hurt and Stun")) { player->hurt_and_stun(); }
								if (ImGui::Button("Knock Over")) { player->knock_over(); }
								ImGui::Separator();
								ImGui::SeparatorText("Ability");
								ImGui::Text("Current: ");
								auto ability_type = player->controller.get_ability_type();
								if (ability_type) {
									ImGui::SameLine();
									switch (ability_type.value()) {
									case player::AbilityType::dash: ImGui::Text("dash"); break;
									case player::AbilityType::jump: ImGui::Text("jump"); break;
									case player::AbilityType::doublejump: ImGui::Text("doublejump"); break;
									case player::AbilityType::slide: ImGui::Text("slide"); break;
									case player::AbilityType::roll: ImGui::Text("roll"); break;
									case player::AbilityType::walljump: ImGui::Text("walljump"); break;
									case player::AbilityType::wallslide: ImGui::Text("wallslide"); break;
									case player::AbilityType::dash_kick: ImGui::Text("dash_kick"); break;
									}
								}
								ImGui::Separator();
								ImGui::Text("Dash Usage: %i", player->get_ability_usage().dash.get_count());
								ImGui::Text("DoubleJump Usage: %i", player->get_ability_usage().doublejump.get_count());
								ImGui::Separator();
								ImGui::Text("Trial Mode? %s", player->has_flag_set(player::PlayerFlags::trial) ? "Yes" : "No");
								ImGui::Text("Cutscene? %s", player->has_flag_set(player::PlayerFlags::cutscene) ? "Yes" : "No");
								ImGui::Text("Can Move? %s", player->controller.can_move() ? "Yes" : "No");
								ImGui::Text("Walking Autonomously? %s", player->controller.walking_autonomously() ? "Yes" : "No");
								ImGui::Separator();
								ImGui::Text("Sliding? %s", player->controller.is_sliding() ? "Yes" : "No");
								ImGui::Text("Can Slide? %s", player->can_slide() ? "Yes" : "No");
								ImGui::Text("Post-Slide Cooldown");
								ImGui::ProgressBar(player->controller.post_slide.get_normalized(), {300.f, 4.f}, "");
								ImGui::Separator();
								ImGui::Text("No Turn? %s", player->has_flag_set(player::PlayerFlags::no_turn) ? "Yes" : "No");
								ImGui::Text("Push Cooldown");
								ImGui::ProgressBar(player->cooldowns.push.get_normalized(), {300.f, 4.f}, "");
								ImGui::Text("Post-Push Cooldown");
								ImGui::ProgressBar(player->cooldowns.post_push.get_normalized(), {300.f, 4.f}, "");
								ImGui::Separator();
								ImGui::Text("Crouching? %s", player->controller.is_crouching() ? "Yes" : "No");
								ImGui::Text("Inspecting? %s", player->controller.inspecting() ? "Yes" : "No");
								ImGui::Text("In Front of Door? %s", player->has_flag_set(player::PlayerFlags::in_front_of_door) ? "Yes" : "No");
								ImGui::Separator();
								ImGui::Text("Jumping? %s", player->get_collider().jumping() ? "Yes" : "No");
								ImGui::Text("Can Jump? %s", player->can_jump() ? "Yes" : "No");
								ImGui::Text("Downhill? %s", player->get_collider().downhill() ? "Yes" : "No");
								ImGui::Text("Wallsliding? %s", player->controller.is_wallsliding() ? "Yes" : "No");
								ImGui::Text("Walljumping? %s", player->controller.is_walljumping() ? "Yes" : "No");
								ImGui::Text("On Ramp? %s", player->get_collider().on_ramp() ? "Yes" : "No");
								ImGui::Text("On Ice? %s", player->get_collider().has_flag_set(shape::ColliderFlags::on_ice) ? "Yes" : "No");
								ImGui::Separator();
								ImGui::Text("Water Exit Cooldown");
								ImGui::ProgressBar(player->cooldowns.water_exit.get_normalized(), {300.f, 4.f}, "");
								ImGui::Text("Submerged? %s", player->get_collider().has_flag_set(shape::ColliderFlags::submerged) ? "Yes" : "No");
								ImGui::Text("In Water? %s", player->get_collider().has_flag_set(shape::ColliderFlags::in_water) ? "Yes" : "No");
								ImGui::Separator();
								ImGui::Text("X Position: %.2f", player->get_collider().physics.position.x / constants::f_cell_size);
								ImGui::Text("Y Position: %.2f", player->get_collider().physics.position.y / constants::f_cell_size);
								ImGui::Text("X Velocity: %.2f", player->get_collider().physics.velocity.x);
								ImGui::Text("Y Velocity: %.2f", player->get_collider().physics.velocity.y);
								ImGui::Text("Apparent X Velocity: %.2f", player->get_collider().physics.apparent_velocity().x);
								ImGui::Text("Apparent Y Velocity: %.2f", player->get_collider().physics.apparent_velocity().y);
								ImGui::Text("Actual X Velocity: %.2f", player->get_collider().physics.actual_velocity().x);
								ImGui::Text("Actual Y Velocity: %.2f", player->get_collider().physics.actual_velocity().y);
								ImGui::Text("Actual Speed: %.2f", player->get_collider().physics.actual_speed());
								ImGui::Separator();
								ImGui::Text("Inventory Size: %i", static_cast<int>(player->catalog.inventory.items_view().size()));
								ImGui::EndTabItem();
							}
							if (ImGui::BeginTabItem("Death")) {
								ImGui::Text("Is player dead? %s", player->is_dead() ? "Yes" : "No");
								ImGui::Text("Death type: %i", player->get_i_death_type());
								ImGui::EndTabItem();
							}
							if (ImGui::BeginTabItem("Collision")) {
								ImGui::Text("On Ramp? %s", player->get_collider().on_ramp() ? "Yes" : "No");
								ImGui::Text("Grounded? %s", player->grounded() ? "Yes" : "No");
								ImGui::Text("Slide Grounded? %s", player->get_collider().slide_grounded() ? "Yes" : "No");
								ImGui::Text("Perma Grounded? %s", player->get_collider().perma_grounded() ? "Yes" : "No");
								ImGui::Separator();
								ImGui::Text("Slide Grounded %s", player->get_collider().flags.external_state.test(shape::ExternalState::slide_grounded) ? "Yes" : "No");
								ImGui::Text("World Grounded %s", player->get_collider().flags.external_state.test(shape::ExternalState::world_grounded) ? "Yes" : "No");
								ImGui::Text("Grounded %s", player->get_collider().flags.external_state.test(shape::ExternalState::grounded) ? "Yes" : "No");
								ImGui::Separator();
								ImGui::Text("MTV vertical: (%.2f, %.2f)", player->get_collider().mtv_snapshot.vertical.x, player->get_collider().mtv_snapshot.vertical.y);
								ImGui::Text("MTV horizontal: (%.2f, %.2f)", player->get_collider().mtv_snapshot.horizontal.x, player->get_collider().mtv_snapshot.horizontal.y);
								ImGui::Text("MTV combined: (%.2f, %.2f)", player->get_collider().mtv_snapshot.combined.x, player->get_collider().mtv_snapshot.combined.y);
								ImGui::Text("MTV actual: (%.2f, %.2f)", player->get_collider().mtv_snapshot.actual.x, player->get_collider().mtv_snapshot.actual.y);
								ImGui::Text("Has Head Collision? %s", player->get_collider().flags.external_state.test(shape::ExternalState::head_collision) ? "Yes" : "No");
								ImGui::Text("Has Left Collision? %s", player->get_collider().flags.collision.test(shape::Collision::has_left_collision) ? "Yes" : "No");
								ImGui::Text("Has Right Collision? %s", player->get_collider().flags.collision.test(shape::Collision::has_right_collision) ? "Yes" : "No");
								ImGui::EndTabItem();
							}
							if (ImGui::BeginTabItem("Inventory")) {
								if (ImGui::Button("Give All Items")) {
									for (auto const& i : services.data.item.as_array()) { player->give_item(i["tag"].as_string(), 1); }
								}
								ImGui::Text("Equipped Items:");
								for (auto const& ei : player->catalog.inventory.equipped_items_view()) {
									ImGui::Text("[%i]", ei);
									ImGui::Text("Number of Equipped Items: %i", player->catalog.inventory.get_number_of_equipped_items());
									ImGui::SameLine();
								}
								ImGui::EndTabItem();
							}
							if (ImGui::BeginTabItem("Animation")) {
								ImGui::Text("Under construction...");
								ImGui::EndTabItem();
							}
							if (ImGui::BeginTabItem("Weapon")) {
								if (ImGui::Button("Give Pulsar")) { services.events.acquire_weapon_event.dispatch(services, "pulsar"); }
								ImGui::SeparatorText("Current Weapon:");
								if (player->hotbar) {
									auto& gun = player->equipped_weapon();
									ImGui::Text("%s", gun.get_label().data());
									ImGui::Text("Ammo Capacity: %i", gun.ammo.get_capacity());
									ImGui::Text("Ammo Count: %i", gun.ammo.get_count());
									ImGui::Text("Is Instanced? %s", gun.is_instanced() ? "yes" : "no");
									ImGui::Text("Live Instances: %i", gun.get_live_instances());
									ImGui::Text("Max Instances: %i", gun.get_max_instances());
								}
								ImGui::SeparatorText("Loadout:");
								if (player->arsenal) {
									for (auto& gun : player->arsenal.value().get_loadout()) { ImGui::Text("%s", gun.get()->get_label().data()); }
								}
								ImGui::Text("Hotbar:");
								if (player->hotbar) {
									for (auto& gun : player->hotbar.value().get_tags()) { ImGui::Text("%s", gun.c_str()); }
								}
								ImGui::Text("Player has arsenal? %s", player->arsenal ? "Yes" : "No");
								ImGui::Text("Loadout Size: %zu", player->arsenal ? player->arsenal.value().size() : 0);

								if (ImGui::Button("Clear Loadout")) {
									if (player->arsenal) { player->arsenal = {}; }
								}
								ImGui::EndTabItem();
							}
							if (ImGui::BeginTabItem("Catalog")) {
								ImGui::Separator();
								ImGui::SeparatorText("Inventory");
								for (auto& item : player->catalog.inventory.items_view()) { ImGui::Text("%s", item.item->get_label().data()); }
								ImGui::SeparatorText("Item Log");
								for (auto& item : player->catalog.inventory.item_log_view()) { ImGui::Text("%s", item.c_str()); }

								ImGui::EndTabItem();
							}
							if (ImGui::BeginTabItem("Parameters")) {
								ImGui::Text("Vertical Movement");
								ImGui::SliderFloat("GRAVITY", &player->physics_stats.grav, -2.0f, 2.8f, "%.5f");
								ImGui::SliderFloat("JUMP VELOCITY", &player->physics_stats.jump_velocity, 0.5f, 18.0f, "%.5f");
								ImGui::SliderFloat("JUMP RELEASE MULTIPLIER", &player->physics_stats.jump_release_multiplier, 0.005f, 1.f, "%.5f");
								ImGui::SliderFloat("MAX Y VELOCITY", &player->physics_stats.maximum_velocity.y, 1.0f, 60.0f);

								ImGui::Separator();
								ImGui::Text("Horizontal Movement");
								ImGui::SliderFloat("AIR MULTIPLIER", &player->physics_stats.air_multiplier, 0.0f, 5.0f);
								ImGui::SliderFloat("GROUND FRICTION", &player->physics_stats.ground_fric, 0.800f, 1.000f);
								ImGui::SliderFloat("AIR FRICTION", &player->physics_stats.air_fric, 0.800f, 1.000f);
								ImGui::SliderFloat("GROUND SPEED", &player->physics_stats.x_acc, 0.0f, 3.f);
								ImGui::SliderFloat("SPRINT MULTIPLIER", &player->physics_stats.sprint_multiplier, 1.0f, 4.0f);
								ImGui::SliderFloat("MAX X VELOCITY", &player->physics_stats.maximum_velocity.x, 1.0f, 10.0f);

								ImGui::Separator();
								ImGui::Text("Abilities");
								ImGui::SliderFloat("Dash Speed", &player->physics_stats.dash_speed, 1.0f, 30.0f);
								ImGui::SliderFloat("Vertical Dash Multiplier", &player->physics_stats.vertical_dash_multiplier, 0.0f, 10.0f);
								ImGui::SliderFloat("Dash Dampen", &player->physics_stats.dash_dampen, 0.7f, 2.0f);
								ImGui::SliderFloat("Wallslide Speed", &player->physics_stats.wallslide_speed, 0.2f, 3.0f);

								ImGui::Separator();
								if (ImGui::Button("Save Parameters")) { services.data.save_player_params(*player); }
								ImGui::EndTabItem();
							}
							ImGui::EndTabBar();
						}
						ImGui::EndTabItem();
					}
				}
				ImGui::EndTabBar();
			}
		}
		ImVec2 prev_size = ImGui::GetWindowSize();
		ImGui::End();
	}
}

void Game::take_screenshot(sf::Texture& screencap, bool pixel_perfect) {
	// generate texture
	services.window->screencap.update(services.window->get());
	sf::Sprite cap{screencap};
	if (pixel_perfect) { cap.setScale(sf::Vector2f{1.f, 1.f} / constants::f_scale_factor); }
	sf::RenderTexture texture = sf::RenderTexture{};
	auto fs_sz = pixel_perfect ? services.window->get_display_dimensions() / static_cast<unsigned int>(constants::u_scale_factor) : services.window->get_display_dimensions();
	auto sz = services.window->is_fullscreen() ? fs_sz : services.window->u_screen_dimensions();
	if (!texture.resize(sz)) { NANI_LOG_ERROR(m_logger, "Failed to save screenshot!"); }
	texture.clear(colors::transparent);
	texture.draw(cap);
	texture.display();

	// generate name
	std::time_t now = std::time(nullptr);
	std::string time_str(21, '\0');
	std::strftime(time_str.data(), time_str.size(), "%FT%TZ", std::gmtime(&now));
	time_str.resize(std::strlen(time_str.c_str()));

	// save out
	std::erase_if(time_str, [](auto const& c) { return c == ':' || isspace(c); });
	auto destination = std::filesystem::path{services.finder.paths.screenshots.string()};
	auto filename = std::filesystem::path{"screenshot_" + time_str + ".png"};
	auto target = destination / filename;
	if (texture.getTexture().copyToImage().saveToFile(target.string())) {
		NANI_LOG_INFO(m_logger, "screenshot {} saved to {}", filename.string(), destination.string());
		services.notifications.push_notification(services, "Saved screenshot to location:\n" + target.string());
	}
}

void Game::restart_trial(std::filesystem::path const& levelpath) {
	if (player) { game_state->set_current_state(std::make_unique<automa::Trial>(services, *player, services.state_controller.next_state)); }
}

} // namespace fornani
