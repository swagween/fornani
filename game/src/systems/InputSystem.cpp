
#include <imgui.h>
#include <djson/json.hpp>
#include <fornani/gui/ActionControlIconQuery.hpp>
#include <fornani/io/Loader.hpp>
#include <fornani/systems/InputSystem.hpp>

namespace fornani::input {

constexpr auto default_joystick_sensitivity_v = 0.4f;
constexpr auto max_joystick_throttle_v = 0.99f;
constexpr auto min_joystick_throttle_v = 0.01f;
constexpr auto max_analog_input_v = 0.95f;

static auto get_action_set_from_action(AnalogAction action) -> ActionSet {
	switch (action) {
	case AnalogAction::move:
	case AnalogAction::pan: return ActionSet::Platformer;
	case AnalogAction::map_pan: return ActionSet::Menu;
	}
	return ActionSet::Platformer;
}

static auto get_action_set_from_action(DigitalAction action) -> ActionSet {
	switch (action) {
	case DigitalAction::up:
	case DigitalAction::down:
	case DigitalAction::left:
	case DigitalAction::right:
	case DigitalAction::jump:
	case DigitalAction::shoot:
	case DigitalAction::sprint:
	case DigitalAction::crouch:
	case DigitalAction::slide:
	case DigitalAction::dash:
	case DigitalAction::inspect:
	case DigitalAction::tab_left:
	case DigitalAction::tab_right:
	case DigitalAction::inventory:
	case DigitalAction::pause: return ActionSet::Platformer;

	case DigitalAction::menu_close:
	case DigitalAction::menu_left:
	case DigitalAction::menu_right:
	case DigitalAction::menu_up:
	case DigitalAction::menu_down:
	case DigitalAction::menu_select:
	case DigitalAction::menu_tab_right:
	case DigitalAction::menu_tab_left:
	case DigitalAction::menu_back:
	case DigitalAction::menu_confirm: return ActionSet::Menu;

	case DigitalAction::END:
	default: assert(false && "Invalid action set in get_action_set_from_action");
	}
	assert(false && "Invalid action set in get_action_set_from_action");
	return ActionSet::Platformer; // This will never be hit
}

InputSystem::InputSystem(ResourceFinder& finder, io::Loader& loader) : m_mouse_active{1200}, m_joystick_sensitivity{default_joystick_sensitivity_v, default_joystick_sensitivity_v}, m_vertical_sensitivity_multiplier{0.2f} {
	loader.add(
		[&] {
			NANI_LOG_INFO(m_logger, "Initializing Steam Input");
			if (!SteamInput()->Init(true)) {
				NANI_LOG_WARN(m_logger, "Could not initialize Steam Input!");
			} else {
				NANI_LOG_INFO(m_logger, "Steam Input initialized");
			}
		},
		"init steam input");
	std::string input_action_manifest_path = finder.resource_path() + "/text/input/steam_input_manifest.vdf";
	if (!std::filesystem::exists(input_action_manifest_path)) { NANI_LOG_ERROR(m_logger, "Manifest file does not exist on disk!"); }
	if (!SteamInput()->SetInputActionManifestFilePath(input_action_manifest_path.c_str())) {
		NANI_LOG_ERROR(m_logger, "Could not set Action Manifest file path!");
		NANI_LOG_ERROR(m_logger, "Path: {}", input_action_manifest_path);
	}
	loader.add([&] { SteamInput()->EnableDeviceCallbacks(); }, "enable device callbacks");
	loader.add([&] { init_steam_action_sets(); }, "init steam action sets");
	loader.add([&] { register_actions(); }, "register action handles");
	loader.add([&] { setup_action_handles(); }, "set up action handles");
	loader.add([&] { load_keyboard_controls(finder); }, "load keyboard controls");
	InputHandle_t handles[STEAM_INPUT_MAX_COUNT];
	int count = SteamInput()->GetConnectedControllers(handles);
	NANI_LOG_INFO(m_logger, "Available Steam Input Controllers: {}", count);
}

void InputSystem::init_steam_action_sets() {
	m_steam_action_sets[static_cast<size_t>(ActionSet::Platformer)] = SteamInput()->GetActionSetHandle("Platformer");
	m_steam_action_sets[static_cast<size_t>(ActionSet::Menu)] = SteamInput()->GetActionSetHandle("Menu");
}

void InputSystem::load_keyboard_controls(ResourceFinder& finder) { // load keyboard bindings
	auto controls = dj::Json::from_file((finder.paths.config / "controls.json").string());
	if (!controls) {
		NANI_LOG_ERROR(m_logger, "Failed to load input data for InputSystem.");
		return;
	}
	auto controls_result = std::move(*controls);
	assert(controls_result["controls"] && controls_result["controls"].is_object());
	for (auto const& [key, item] : controls_result["controls"].as_object()) {
		assert(item.is_object());
		if (item.as_object().contains("primary_key")) { set_primary_keyboard_binding(action_from_string(key), scancode_from_string(item["primary_key"].as_string())); }
		if (item.as_object().contains("secondary_key")) { set_secondary_keyboard_binding(action_from_string(key), scancode_from_string(item["secondary_key"].as_string())); }
	}
}

void InputSystem::register_actions() {
	// Digital actions
#define DEFINE_ACTION(action_name) m_digital_actions.try_emplace(DigitalAction::action_name, DigitalActionData{0, sf::Keyboard::Scancode::Unknown, sf::Keyboard::Scancode::Unknown});

	DEFINE_ACTION(up);
	DEFINE_ACTION(down);
	DEFINE_ACTION(left);
	DEFINE_ACTION(right);
	DEFINE_ACTION(jump);
	DEFINE_ACTION(shoot);
	DEFINE_ACTION(sprint);
	DEFINE_ACTION(crouch);
	DEFINE_ACTION(slide);
	DEFINE_ACTION(dash);
	DEFINE_ACTION(inspect);
	DEFINE_ACTION(tab_left);
	DEFINE_ACTION(tab_right);
	DEFINE_ACTION(inventory);
	DEFINE_ACTION(pause);
	DEFINE_ACTION(menu_left);
	DEFINE_ACTION(menu_right);
	DEFINE_ACTION(menu_up);
	DEFINE_ACTION(menu_down);
	DEFINE_ACTION(menu_select);
	DEFINE_ACTION(menu_tab_left);
	DEFINE_ACTION(menu_tab_right);
	DEFINE_ACTION(menu_back);
	DEFINE_ACTION(menu_confirm);
	DEFINE_ACTION(menu_close);

#undef DEFINE_ACTION

	// Analog actions
	m_analog_actions.try_emplace(AnalogAction::move, AnalogActionData{});
	m_analog_actions.try_emplace(AnalogAction::pan, AnalogActionData{});
	m_analog_actions.try_emplace(AnalogAction::map_pan, AnalogActionData{});
}

void InputSystem::setup_action_handles() {
#define XSTR(a) STR(a)
#define STR(a) #a
#define DEFINE_ACTION(action_name) m_digital_actions.at(DigitalAction::action_name).steam_handle = SteamInput()->GetDigitalActionHandle(XSTR(action_name));

	DEFINE_ACTION(up);
	DEFINE_ACTION(down);
	DEFINE_ACTION(left);
	DEFINE_ACTION(right);
	DEFINE_ACTION(jump);
	DEFINE_ACTION(shoot);
	DEFINE_ACTION(sprint);
	DEFINE_ACTION(crouch);
	DEFINE_ACTION(slide);
	DEFINE_ACTION(dash);
	DEFINE_ACTION(inspect);
	DEFINE_ACTION(tab_left);
	DEFINE_ACTION(tab_right);
	DEFINE_ACTION(inventory);
	DEFINE_ACTION(pause);
	DEFINE_ACTION(menu_left);
	DEFINE_ACTION(menu_right);
	DEFINE_ACTION(menu_up);
	DEFINE_ACTION(menu_down);
	DEFINE_ACTION(menu_select);
	DEFINE_ACTION(menu_tab_left);
	DEFINE_ACTION(menu_tab_right);
	DEFINE_ACTION(menu_back);
	DEFINE_ACTION(menu_confirm);
	DEFINE_ACTION(menu_close);

#undef DEFINE_ACTION
#undef STR
#undef XSTR

	m_analog_actions.at(AnalogAction::move).steam_handle = SteamInput()->GetAnalogActionHandle("move");
	m_analog_actions.at(AnalogAction::pan).steam_handle = SteamInput()->GetAnalogActionHandle("pan");
	m_analog_actions.at(AnalogAction::map_pan).steam_handle = SteamInput()->GetAnalogActionHandle("map_pan");
}

void InputSystem::handle_event(std::optional<sf::Event> const event) {
	auto& left_mouse = m_mouse.left_button;
	set_flag(InputSystemFlags::any_key_pressed, false);
	if (auto const* key_pressed = event->getIf<sf::Event::KeyPressed>()) {
		m_last_device_used = InputDevice::keyboard;
		m_last_key_pressed = key_pressed->scancode;
		set_flag(InputSystemFlags::key_was_pressed);
		set_flag(InputSystemFlags::any_key_pressed);
		if (key_pressed->scancode != sf::Keyboard::Scancode::Unknown) { keys_pressed.insert(key_pressed->scancode); }
		set_flag(InputSystemFlags::keyboard_input_detected);
	} else if (auto const* key_released = event->getIf<sf::Event::KeyReleased>()) {
		keys_pressed.erase(key_released->scancode);
	}
	if (auto const* mouse_pressed = event->getIf<sf::Event::MouseButtonPressed>()) {
		if (mouse_pressed->button == sf::Mouse::Button::Left) {
			left_mouse.triggered = true;
			left_mouse.held = true;
		}
	}
	if (auto const* mouse_released = event->getIf<sf::Event::MouseButtonReleased>()) {
		if (mouse_released->button == sf::Mouse::Button::Left) {
			left_mouse.released = true;
			left_mouse.held = false;
		}
	}
}

void InputSystem::sync_mouse(sf::RenderWindow& window) {
	if (!window.hasFocus()) {
		m_mouse_active.cancel();
		return;
	}
	m_mouse.previous_position = m_mouse.position;
	m_mouse.position = window.mapPixelToCoords(sf::Mouse::getPosition() - window.getPosition());
}

void InputSystem::update() {
	if (!SteamInput()) { NANI_LOG_ERROR(m_logger, "SteamInput not initialized!"); }
	SteamInput()->RunFrame();
	gather_raw_input();
	resolve_input();
	if (has_mouse_moved()) { m_mouse_active.start(); }
	if (is_any_key_pressed()) { m_mouse_active.cancel(); }
	m_mouse_active.update();
}

void InputSystem::flush_inputs() {
	NANI_LOG_INFO(m_logger, "Flushing Inputs...");

	flush_mouse_input();
	keys_pressed.clear();

	for (auto& state : m_resolved_digital) {
		state.held = false;
		state.triggered = false;
		state.released = false;
	}

	// Analog actions
	for (auto& state : m_resolved_analog) {
		state.x = 0.f;
		state.y = 0.f;
		state.active = false;
	}
	for (auto& raw : m_raw_digital) {
		raw.held = false;
		raw.active = false;
	}
	for (auto& raw : m_raw_analog) {
		raw.x = 0.f;
		raw.y = 0.f;
		raw.active = false;
	}
}

void InputSystem::flush_triggers() {
	for (auto& state : m_resolved_digital) { state.triggered = false; }
}

void InputSystem::cancel_input(DigitalAction action) {
	m_raw_digital[static_cast<size_t>(action)].held = false;
	m_raw_digital[static_cast<size_t>(action)].active = false;
	m_resolved_digital[static_cast<size_t>(action)].triggered = false;
	m_resolved_digital[static_cast<size_t>(action)].held = false;
}

bool InputSystem::is_action_allowed(DigitalAction action) const { return get_action_set_from_action(action) == m_active_action_set; }

bool InputSystem::is_action_allowed(AnalogAction action) const { return get_action_set_from_action(action) == m_active_action_set; }

void InputSystem::gather_raw_input() {
	// -----------------------------
	// 1) Clear per-frame scratch
	// -----------------------------
	for (auto& state : m_raw_digital) {
		state.held = false;
		state.active = false;
	}
	for (auto& state : m_raw_analog) {
		state.x = 0.f;
		state.y = 0.f;
		state.active = false;
	}

	// -----------------------------
	// 2) Digital actions (keyboard + gamepad)
	// -----------------------------
	for (int i = 0; i < static_cast<int>(DigitalAction::END); ++i) {
		auto action = static_cast<DigitalAction>(i);
		auto& raw = m_raw_digital[i];

		// --- Keyboard input ---
		auto primary = get_primary_keyboard_binding(action);
		auto secondary = get_secondary_keyboard_binding(action);

		bool keyboard_pressed = keys_pressed.contains(primary) || keys_pressed.contains(secondary);

		// --- Gamepad input ---
		bool gamepad_pressed = false;
		if (m_controller_handle != 0) {
			auto data = SteamInput()->GetDigitalActionData(m_controller_handle, steam_handle_for(action));
			gamepad_pressed = data.bActive && data.bState;
		}
		raw.held = keyboard_pressed || gamepad_pressed;
		raw.active = is_action_allowed(action);
		if (keyboard_pressed) { m_last_device_used = InputDevice::keyboard; }
		if (gamepad_pressed) { m_last_device_used = InputDevice::gamepad; }
	}

	// -----------------------------
	// 3) Analog actions (sticks / triggers)
	// -----------------------------
	for (int i = 0; i < static_cast<int>(AnalogAction::END); ++i) {
		auto action = static_cast<AnalogAction>(i);
		auto& raw = m_raw_analog[i];

		raw.prev_x = raw.x;
		raw.prev_y = raw.y;

		if (m_controller_handle != 0) {
			auto data = SteamInput()->GetAnalogActionData(m_controller_handle, steam_handle_for(action));
			if (data.bActive) {
				raw.x = data.x;
				raw.y = -data.y; // negative because steam's vertical axis is inverted (???)
			}
		}

		raw.active = is_action_allowed(action);
		if (std::abs(raw.x) > get_joystick_threshold().x) { m_last_device_used = InputDevice::gamepad; }
		if (std::abs(raw.y) > get_joystick_threshold().y) { m_last_device_used = InputDevice::gamepad; }
	}
}

void InputSystem::resolve_input() {
	for (int i = 0; i < static_cast<int>(DigitalAction::END); ++i) {
		auto action = static_cast<DigitalAction>(i);
		auto& raw = m_raw_digital[i];
		auto& state = m_resolved_digital[i];

		bool pressed = raw.held;

		// Update release first
		state.released = !pressed && state.held;
		if (state.released) {
			state.locked = false; // unlock when the button is released
		}

		state.repeat = false;

		// Triggered only if not locked
		if (pressed && !state.held && !state.locked) {
			state.triggered = true;
			state.locked = true; // lock until release
			m_key_repeat[i].key_repeat.start();
			state.repeat = true;
		} else {
			state.triggered = false;
		}

		// repeat
		m_key_repeat[i].key_repeat.update();
		m_key_repeat[i].key_delay.update();
		// Repeating after the initial delay
		if (state.held && m_key_repeat[i].key_repeat.is_complete() && m_key_repeat[i].key_delay.is_complete()) {
			state.repeat = true;
			m_key_repeat[i].key_delay.start();
		}

		// Update held
		state.held = pressed;
		if (!is_action_allowed(action)) { state = {}; }
		if (has_flag_set(InputSystemFlags::changed_action_sets)) {
			state.triggered = false;
			state.held = false;
		}
	}
	set_flag(InputSystemFlags::changed_action_sets, false);

	// -----------------------------
	// 2) Analog actions
	// -----------------------------
	for (int i = 0; i < static_cast<int>(AnalogAction::END); ++i) {
		auto action = static_cast<AnalogAction>(i);
		auto& raw = m_raw_analog[i];
		auto& state = m_resolved_analog[i];

		state.prev_x = state.x;
		state.prev_y = state.y;

		if (raw.active) {
			state.x = raw.x;
			state.y = raw.y;
		} else {
			state.x = 0.f;
			state.y = 0.f;
		}
	}
}

void InputSystem::update_steam_controllers() {
	if (!SteamInput()) {
		m_controller_handle = 0;
		return;
	}

	InputHandle_t controllers[STEAM_INPUT_MAX_COUNT]{};
	auto const count = SteamInput()->GetConnectedControllers(controllers);

	if (count == 0) {
		m_controller_handle = 0;
		return;
	}

	auto const new_controller = controllers[0];

	if (m_controller_handle != new_controller) {
		m_controller_handle = new_controller;

		NANI_LOG_INFO(m_logger, "Activated Controller {}.", m_controller_handle);
	}

	auto const desired_set = m_steam_action_sets[static_cast<size_t>(m_active_action_set)];

	auto const current_set = SteamInput()->GetCurrentActionSet(m_controller_handle);

	if (current_set != desired_set) { SteamInput()->ActivateActionSet(m_controller_handle, desired_set); }
}

void InputSystem::set_action_set(ActionSet new_set) {
	if (m_active_action_set == new_set) { return; }

	m_active_action_set = new_set;
	set_flag(InputSystemFlags::changed_action_sets);

	update_steam_controllers();
}

float InputSystem::analog_axis_value(ResolvedAnalogState const& a, MoveDirection dir, bool previous) const {
	auto query_x = previous ? a.prev_x : a.x;
	auto query_y = previous ? a.prev_y : a.y;
	switch (dir) {
	case MoveDirection::left: return -query_x;
	case MoveDirection::right: return query_x;
	case MoveDirection::up: return -query_y;
	case MoveDirection::down: return query_y;
	}
	return 0.f;
}

bool InputSystem::query_digital_axis(MoveDirection dir, DigitalActionQueryType type, ActionSet set) const {
	auto start = set == ActionSet::Menu ? DigitalAction::menu_up : DigitalAction::up;
	auto iaction = static_cast<int>(start) + static_cast<int>(dir);
	auto action = digital(static_cast<DigitalAction>(iaction));
	switch (type) {
	case DigitalActionQueryType::held: return action.held;
	case DigitalActionQueryType::triggered: return action.triggered;
	case DigitalActionQueryType::released: return action.released;
	case DigitalActionQueryType::repeat: return action.repeat;
	}
	return false;
}

auto InputSystem::direction_triggered(AnalogAction action, MoveDirection dir) const -> bool {
	if (is_gamepad()) {
		auto const& a = analog(action);
		auto const& axis = dir == MoveDirection::up || dir == MoveDirection::down ? get_joystick_threshold().y * m_vertical_sensitivity_multiplier : get_joystick_threshold().x;
		return analog_axis_value(a, dir, true) <= axis && analog_axis_value(a, dir) > axis;
	}
	return query_digital_axis(dir, DigitalActionQueryType::triggered);
}

auto InputSystem::direction_held(AnalogAction action, MoveDirection dir) const -> bool {
	if (is_gamepad()) {
		auto const& axis = dir == MoveDirection::up || dir == MoveDirection::down ? get_joystick_threshold().y * m_vertical_sensitivity_multiplier : get_joystick_threshold().x;
		return analog_axis_value(analog(action), dir) > axis;
	}
	return query_digital_axis(dir, DigitalActionQueryType::held);
}

auto InputSystem::direction_released(AnalogAction action, MoveDirection dir) const -> bool {
	if (is_gamepad()) {
		auto const& a = analog(action);
		auto const& axis = dir == MoveDirection::up || dir == MoveDirection::down ? get_joystick_threshold().y * m_vertical_sensitivity_multiplier : get_joystick_threshold().x;
		return analog_axis_value(a, dir, true) >= axis && analog_axis_value(a, dir) < axis;
	}
	return query_digital_axis(dir, DigitalActionQueryType::released);
}

auto InputSystem::query_direction(AnalogAction action, MoveDirection dir, DigitalActionQueryType type) const -> bool {
	switch (type) {
	case DigitalActionQueryType::held: return direction_held(action, dir);
	case DigitalActionQueryType::triggered: return direction_triggered(action, dir);
	case DigitalActionQueryType::released: return direction_released(action, dir);
	}
	return false;
}

auto InputSystem::menu_move(MoveDirection dir, DigitalActionQueryType type) const -> bool { return query_digital_axis(dir, type, ActionSet::Menu) || query_direction(AnalogAction::map_pan, dir, type); }

auto InputSystem::is_any_direction_held(AnalogAction action) const -> bool {
	return query_direction(action, MoveDirection::up, DigitalActionQueryType::held) || query_direction(action, MoveDirection::down, DigitalActionQueryType::held) ||
		   query_direction(action, MoveDirection::left, DigitalActionQueryType::held) || query_direction(action, MoveDirection::right, DigitalActionQueryType::held);
}

void InputSystem::set_steam_action_set(InputActionSetHandle_t to_set) {
	if (!m_controller_handle) { return; }
	NANI_LOG_INFO(m_logger, "Setting controller action set...");
	NANI_LOG_INFO(m_logger, "Handle: {}", m_controller_handle);
	InputHandle_t controllers[STEAM_INPUT_MAX_COUNT];
	int count = SteamInput()->GetConnectedControllers(controllers);
	NANI_LOG_INFO(m_logger, "Count: {}", count);
	set_flag(InputSystemFlags::changed_action_sets);
	SteamInput()->ActivateActionSet(m_controller_handle, to_set);
}

void InputSystem::set_primary_keyboard_binding(DigitalAction action, sf::Keyboard::Scancode key) {
	if (m_digital_actions.contains(action)) { m_digital_actions.at(action).primary_binding = key; }
}
void InputSystem::set_secondary_keyboard_binding(DigitalAction action, sf::Keyboard::Scancode key) {
	if (m_digital_actions.contains(action)) { m_digital_actions.at(action).secondary_binding = key; }
}

void InputSystem::on_steam_overlay_activated(GameOverlayActivated_t* callback) {
	m_steam_overlay_open = callback->m_bActive != 0;
	NANI_LOG_INFO(m_logger, "Steam Overlay opened.");
}

auto InputSystem::get_primary_keyboard_binding(DigitalAction action) const -> sf::Keyboard::Scancode { return m_digital_actions.at(action).primary_binding; }

auto InputSystem::get_secondary_keyboard_binding(DigitalAction action) const -> sf::Keyboard::Scancode { return m_digital_actions.at(action).secondary_binding; }

auto InputSystem::get_joystick_throttle(AnalogAction action) const -> sf::Vector2f {
	auto const input = analog(action);
	auto const threshold = get_joystick_threshold();

	auto const normalize = [](float value, float deadzone) {
		auto const magnitude = std::abs(value);
		if (magnitude <= deadzone) { return 0.f; }

		auto const remapped = std::clamp((magnitude - deadzone) / (max_analog_input_v - deadzone), 0.f, 1.f);
		return std::copysign(remapped, value);
	};

	return {normalize(input.x, threshold.x), normalize(input.y, threshold.y)};
}

auto InputSystem::get_i_joystick_throttle(bool exclusive) const -> sf::Vector2i {
	if (last_device_used() != InputDevice::gamepad) { return {}; }

	auto const throttle = get_joystick_throttle(AnalogAction::move);

	auto x = (throttle.x > 0.f) - (throttle.x < 0.f);
	auto y = (throttle.y > 0.f) - (throttle.y < 0.f);

	if (exclusive) {
		if (std::abs(throttle.x) > std::abs(throttle.y)) {
			y = 0;
		} else {
			x = 0;
		}
	}

	return {x, y};
}

void InputSystem::set_joystick_sensitivity(sf::Vector2f sensitivity) {
	m_joystick_sensitivity = sf::Vector2f{std::clamp(sensitivity.x, min_joystick_throttle_v, max_joystick_throttle_v), std::clamp(sensitivity.y, min_joystick_throttle_v, max_joystick_throttle_v)};
}

void InputSystem::set_joystick_sensitivity(float sensitivity) { set_joystick_sensitivity({sensitivity, sensitivity}); }

void InputSystem::adjust_joystick_sensitivity(sf::Vector2f amount) { set_joystick_sensitivity(m_joystick_sensitivity + amount); }

void InputSystem::adjust_joystick_sensitivity(float amount) { adjust_joystick_sensitivity({amount, amount}); }

void InputSystem::handle_gamepad_connection(SteamInputDeviceConnected_t* data) {
	NANI_LOG_INFO(m_logger, "Connected controller with handle [{}]", data->m_ulConnectedDeviceHandle);
	m_controller_handle = data->m_ulConnectedDeviceHandle;
	m_last_device_used = InputDevice::gamepad;
	setup_action_handles();
	update_steam_controllers();
}

void InputSystem::handle_gamepad_disconnection(SteamInputDeviceDisconnected_t* data) {
	NANI_LOG_INFO(m_logger, "Disconnected controller with handle [{}] ", data->m_ulDisconnectedDeviceHandle);
	if (is_gamepad_connected()) { set_flag(InputSystemFlags::gamepad_disconnected); }
	m_controller_handle = 0;
	m_last_device_used = InputDevice::keyboard;
	setup_action_handles();
}

auto InputSystem::has_mouse_moved() const -> bool { return (m_mouse.position - m_mouse.previous_position).length() > constants::tiny_value; }

void InputSystem::flush_mouse_input() {
	m_mouse.left_button.triggered = false;
	m_mouse.left_button.released = false;
	m_mouse.right_button.triggered = false;
	m_mouse.right_button.released = false;
}

void InputSystem::open_bindings_overlay() const {
	if (!is_gamepad_connected()) { return; }
	SteamInput()->ShowBindingPanel(m_controller_handle);
}

bool InputSystem::process_gamepad_disconnection() {
	auto ret = has_flag_set(InputSystemFlags::gamepad_disconnected);
	set_flag(InputSystemFlags::gamepad_disconnected, false);
	return ret;
}

void InputSystem::debug() {
	auto const controller = m_controller_handle;
	auto const connected = controller != 0;

	// -----------------------------
	// Controller status
	// -----------------------------
	ImGui::SeparatorText("Controller");

	ImGui::TextColored(connected ? ImVec4(0.3f, 1.f, 0.4f, 1.f) : ImVec4(1.f, 0.3f, 0.3f, 1.f), "%s", connected ? "CONNECTED" : "DISCONNECTED");

	ImGui::SameLine();
	ImGui::Text("Handle: %llu", static_cast<unsigned long long>(controller));

	ImGui::Text("Last device: %s", m_last_device_used == InputDevice::gamepad ? "Gamepad" : "Keyboard");

	if (connected) {
		switch (get_active_action_set()) {
		case input::ActionSet::END: ImGui::Text("<invalid>"); break;
		case input::ActionSet::Platformer: ImGui::Text("Platformer"); break;
		case input::ActionSet::Menu: ImGui::Text("Menu"); break;
		}
	}

	ImGui::SeparatorText("Digital Actions");

	// -----------------------------
	// Digital actions
	// -----------------------------
	if (ImGui::BeginTable("DigitalActions", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable)) {

		ImGui::TableSetupColumn("Action");
		ImGui::TableSetupColumn("Keyboard");
		ImGui::TableSetupColumn("Gamepad");
		ImGui::TableSetupColumn("Active");
		ImGui::TableSetupColumn("Handle");
		ImGui::TableHeadersRow();

		for (int i = 0; i < static_cast<int>(DigitalAction::END); ++i) {
			auto const action = static_cast<DigitalAction>(i);
			auto const primary = get_primary_keyboard_binding(action);
			auto const secondary = get_secondary_keyboard_binding(action);

			auto const keyboard_pressed = keys_pressed.contains(primary) || keys_pressed.contains(secondary);

			InputDigitalActionData_t data{};
			if (connected) { data = SteamInput()->GetDigitalActionData(controller, steam_handle_for(action)); }

			auto const gamepad_pressed = data.bActive && data.bState;

			ImGui::TableNextRow();

			ImGui::TableNextColumn();
			ImGui::Text("%d", i);

			ImGui::TableNextColumn();
			ImGui::TextColored(keyboard_pressed ? ImVec4(0.3f, 0.7f, 1.f, 1.f) : ImVec4(0.5f, 0.5f, 0.5f, 1.f), "%s", keyboard_pressed ? "PRESSED" : "-");

			ImGui::TableNextColumn();
			ImGui::TextColored(gamepad_pressed ? ImVec4(0.8f, 0.5f, 1.f, 1.f) : ImVec4(0.5f, 0.5f, 0.5f, 1.f), "%s", gamepad_pressed ? "PRESSED" : "-");

			ImGui::TableNextColumn();
			ImGui::TextColored(!connected ? ImVec4(0.5f, 0.5f, 0.5f, 1.f) : data.bActive ? ImVec4(0.3f, 1.f, 0.4f, 1.f) : ImVec4(1.f, 0.3f, 0.3f, 1.f), "%s", !connected ? "N/A" : data.bActive ? "YES" : "NO");

			ImGui::TableNextColumn();
			ImGui::Text("%llu", static_cast<unsigned long long>(steam_handle_for(action)));
		}

		ImGui::EndTable();
	}

	ImGui::SeparatorText("Analog Actions");

	// -----------------------------
	// Analog actions
	// -----------------------------
	if (ImGui::BeginTable("AnalogActions", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable)) {

		ImGui::TableSetupColumn("Action");
		ImGui::TableSetupColumn("X");
		ImGui::TableSetupColumn("Y");
		ImGui::TableSetupColumn("Active");
		ImGui::TableSetupColumn("Handle");
		ImGui::TableHeadersRow();

		for (int i = 0; i < static_cast<int>(AnalogAction::END); ++i) {
			auto const action = static_cast<AnalogAction>(i);
			InputAnalogActionData_t data{};

			if (connected) { data = SteamInput()->GetAnalogActionData(controller, steam_handle_for(action)); }

			auto const moving = std::abs(data.x) > 0.01f || std::abs(data.y) > 0.01f;

			ImGui::TableNextRow();

			ImGui::TableNextColumn();
			ImGui::Text("%d", i);

			ImGui::TableNextColumn();
			ImGui::TextColored(std::abs(data.x) > 0.01f ? ImVec4(0.8f, 0.5f, 1.f, 1.f) : ImVec4(0.6f, 0.6f, 0.6f, 1.f), "%.3f", data.x);

			ImGui::TableNextColumn();
			ImGui::TextColored(std::abs(data.y) > 0.01f ? ImVec4(0.8f, 0.5f, 1.f, 1.f) : ImVec4(0.6f, 0.6f, 0.6f, 1.f), "%.3f", data.y);

			ImGui::TableNextColumn();
			ImGui::TextColored(!connected ? ImVec4(0.5f, 0.5f, 0.5f, 1.f) : data.bActive ? ImVec4(0.3f, 1.f, 0.4f, 1.f) : ImVec4(1.f, 0.3f, 0.3f, 1.f), "%s", !connected ? "N/A" : data.bActive ? "YES" : "NO");

			ImGui::TableNextColumn();
			ImGui::Text("%llu", static_cast<unsigned long long>(steam_handle_for(action)));
		}

		ImGui::EndTable();
	}
}

auto InputSystem::has_forbidden_duplicate_binding() const -> bool {
	for (auto& binding : m_digital_actions) {
		for (auto& other : m_digital_actions) {
			if (get_action_set_from_action(binding.first) != get_action_set_from_action(other.first)) { continue; }
			if (other.first != binding.first && binding.second.primary_binding == other.second.primary_binding) {
				if (binding.first == DigitalAction::menu_select) { return true; }
				if (binding.first == DigitalAction::menu_confirm) { return true; }
				if (binding.first == DigitalAction::menu_up) { return true; }
				if (binding.first == DigitalAction::menu_down) { return true; }
				if (binding.first == DigitalAction::menu_left) { return true; }
				if (binding.first == DigitalAction::menu_right) { return true; }
			}
		}
	}
	return false;
}

auto InputSystem::is_bound_to_same_input(DigitalAction first, DigitalAction second) const -> bool { return m_digital_actions.at(first).primary_binding == m_digital_actions.at(second).primary_binding; }

void InputSystem::set_last_key_pressed(sf::Keyboard::Scancode to_key) { m_last_key_pressed = to_key; }

[[nodiscard]] auto InputSystem::get_digital_action_source_name(DigitalAction action) const -> std::string_view {
	if (m_controller_handle) {
		auto action_set = get_action_set_from_action(action);
		InputActionSetHandle_t handle{};
		switch (action_set) {
		case ActionSet::Menu: handle = m_steam_action_sets[static_cast<size_t>(ActionSet::Menu)]; break;
		case ActionSet::Platformer: handle = m_steam_action_sets[static_cast<size_t>(ActionSet::Platformer)]; break;
		}

		EInputActionOrigin origins[STEAM_INPUT_MAX_ORIGINS];
		if (SteamInput()->GetDigitalActionOrigins(m_controller_handle, handle, m_digital_actions.at(action).steam_handle, origins) > 0) {
			return SteamInput()->GetStringForActionOrigin(origins[0]);
		} else {
			return "Unassigned";
		}
	} else {
		return string_from_scancode(m_digital_actions.at(action).primary_binding);
	}
}

[[nodiscard]] auto InputSystem::get_digital_action_source(DigitalAction action) const -> DigitalActionSource {
	auto controller_origin = k_EInputActionOrigin_None;
	if (m_controller_handle) {
		auto action_set = get_action_set_from_action(action);
		InputActionSetHandle_t handle{};
		switch (action_set) {
		case ActionSet::Menu: handle = m_steam_action_sets[static_cast<size_t>(ActionSet::Menu)]; break;
		case ActionSet::Platformer: handle = m_steam_action_sets[static_cast<size_t>(ActionSet::Platformer)]; break;
		}

		EInputActionOrigin origins[STEAM_INPUT_MAX_ORIGINS];
		if (SteamInput()->GetDigitalActionOrigins(m_controller_handle, handle, m_digital_actions.at(action).steam_handle, origins) > 0) {
			if (origins[0] < k_EInputActionOrigin_Count) { controller_origin = origins[0]; }
		}
	}
	return DigitalActionSource{.controller_origin = controller_origin, .key = get_primary_keyboard_binding(action)};
}

auto InputSystem::get_icon_lookup_by_action(DigitalAction action) const -> sf::Vector2i {
	auto source = get_digital_action_source(action);
	return (source.controller_origin == k_EInputActionOrigin_None) ? gui::get_key_coordinates(source.key) : gui::get_controller_button_coordinates(source.controller_origin);
}

KeyRepeatState::KeyRepeatState() : key_repeat{64}, key_delay{17} {}

} // namespace fornani::input
