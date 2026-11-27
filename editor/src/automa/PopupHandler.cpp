
#include "editor/automa/PopupHandler.hpp"
#include <imgui.h>
#include <fornani/entity/AmbientProp.hpp>
#include <fornani/entity/Animator.hpp>
#include <fornani/entity/Bed.hpp>
#include <fornani/entity/BoxCollider.hpp>
#include <fornani/entity/Chest.hpp>
#include <fornani/entity/CutsceneTrigger.hpp>
#include <fornani/entity/Destructible.hpp>
#include <fornani/entity/Enemy.hpp>
#include <fornani/entity/Inspectable.hpp>
#include <fornani/entity/Interactable.hpp>
#include <fornani/entity/Light.hpp>
#include <fornani/entity/NPC.hpp>
#include <fornani/entity/Platform.hpp>
#include <fornani/entity/Portal.hpp>
#include <fornani/entity/SwitchBlock.hpp>
#include <fornani/entity/SwitchButton.hpp>
#include <fornani/entity/Teleporter.hpp>
#include <fornani/entity/TimerBlock.hpp>
#include <fornani/entity/Train.hpp>
#include <fornani/entity/Turret.hpp>
#include <fornani/entity/Vine.hpp>
#include <fornani/entity/Water.hpp>
#include <fornani/entity/special/ExpanderBlock.hpp>
#include <fornani/entity/special/SpecialBlockFactory.hpp>
#include <fornani/service/ServiceProvider.hpp>
#include <fornani/setup/ResourceFinder.hpp>
#include <fornani/utils/Random.hpp>
#include <string>
#include "editor/gui/Console.hpp"
#include "editor/tool/Tool.hpp"

namespace pi {

void PopupHandler::close_popup() {
	ImGui::SameLine();
	if (ImGui::Button("Close")) {
		m_is_open = false;
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

void PopupHandler::launch(fornani::automa::ServiceProvider& svc, fornani::ResourceFinder& finder, Console& console, char const* label, std::unique_ptr<Tool>& tool, int room_id) {
	if (ImGui::BeginPopupModal("Ambient Prop Specifications", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;
		static bool activate_on_contact{};
		static int channel{};
		static std::string tag{"cattail"};
		static float depth{};

		ImGui::Separator();
		ImGui::InputInt("Channel", &channel);

		if (ImGui::BeginCombo("Type", tag.c_str())) {
			for (auto const& [key, prop] : svc.data.props.as_object()) {
				if (ImGui::Selectable(key.c_str())) { tag = key; }
			}
			ImGui::EndCombo();
		}
		ImGui::SliderFloat("Depth", &depth, -1.0, 1.0, "%.1f");

		if (ImGui::Button("Create")) {
			m_is_open = false;
			// switch to entity tool, and store the specified inspectable for placement
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = std::make_unique<fornani::AmbientProp>(svc, channel, tag, depth);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Special Block Specifications", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		static int type_index{};
		static char tag[512] = "expander";
		static int width{1};
		static int height{1};
		static int id{};

		constexpr char const* type_names[] = {"Special Block", "expander", "power_switch"};

		ImGui::Separator();
		ImGui::Combo("Block Type", &type_index, type_names, IM_ARRAYSIZE(type_names));
		ImGui::InputText("Tag", tag, IM_ARRAYSIZE(tag));
		ImGui::InputInt("ID", &id);
		ImGui::InputInt("Width", &width);
		ImGui::InputInt("Height", &height);

		static int time{360};
		static float threshold{0.5f};
		static float factor{3.f};
		static float delay{0.f};

		width = std::max(1, width);
		height = std::max(1, height);

		if (type_index == 1) {
			ImGui::SeparatorText("Expander Settings");
			if (type_index == 1) {
				ImGui::SeparatorText("Expander Settings");

				ImGui::InputInt("Time", &time);
				time = std::max(1, time);

				ImGui::SliderFloat("Threshold", &threshold, 0.f, 1.f);
				ImGui::InputFloat("Expansion Factor", &factor, 0.1f, 0.5f);
				factor = std::max(1.f, factor);
				ImGui::InputFloat("Delay", &delay, 0.0f, 1.0f);
			}
		}

		if (ImGui::Button("Create")) {
			m_is_open = false;

			auto const dimensions = sf::Vector2u{static_cast<unsigned int>(width), static_cast<unsigned int>(height)};

			auto const specs = fornani::ExpanderBlockSpecifications{.time = time, .threshold = threshold, .factor = factor, .delay = delay};

			tool = std::make_unique<EntityEditor>(EntityMode::placer);

			if (type_index == 1) {
				tool->current_entity = fornani::SpecialBlockFactory::create_expander(svc, dimensions, id, tag, specs);
			} else {
				tool->current_entity = fornani::SpecialBlockFactory::create(svc, dimensions, id, tag);
			}

			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}

	if (ImGui::BeginPopupModal("Interactable Specifications", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;
		static bool activate_on_contact{};
		static int channel{};
		static std::string tag{"signal_tower"};

		ImGui::Separator();
		ImGui::InputInt("Channel", &channel);

		if (ImGui::BeginCombo("Type", tag.c_str())) {
			for (auto const& [key, prop] : svc.data.interactables.as_object()) {
				if (ImGui::Selectable(key.c_str())) { tag = key; }
			}
			ImGui::EndCombo();
		}

		if (ImGui::Button("Create")) {
			m_is_open = false;
			// switch to entity tool, and store the specified inspectable for placement
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = std::make_unique<fornani::Interactable>(svc, tag, channel);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Inspectable Specifications", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;
		static bool activate_on_contact{};
		static bool instant{};
		static char keybuffer[128] = "";
		static char msgbuffer[512] = "";

		ImGui::InputTextWithHint("Key", "Title (invisible in-game; must be unique per room)", keybuffer, IM_ARRAYSIZE(keybuffer));
		ImGui::Separator();

		ImGui::InputTextWithHint("Message", "Type message here...", msgbuffer, IM_ARRAYSIZE(msgbuffer));
		ImGui::Separator();

		ImGui::Checkbox("Activate on contact?", &activate_on_contact);
		ImGui::Checkbox("Instant text output when read?", &instant);
		ImGui::SameLine();

		if (ImGui::Button("Create")) {
			m_is_open = false;
			// switch to entity tool, and store the specified inspectable for placement
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->ent_type = EntityType::inspectable;
			tool->current_entity = std::make_unique<fornani::Inspectable>(svc, std::vector<std::vector<fornani::gui::BasicMessage>>{{fornani::gui::BasicMessage{std::string{msgbuffer}}}},
																		  std::vector<std::vector<fornani::gui::BasicMessage>>{}, activate_on_contact, std::string{keybuffer}, 0, instant);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Platform Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;

		static dj::Json in_specs{};
		in_specs = *dj::Json::from_file(std::string{finder.paths.resources.string() + "/data/level/platform.json"}.c_str());
		assert(!in_specs.is_null());

		static int x{1};
		static int y{1};
		static int extent{8};
		static int selected{};
		static std::string type{"standard_up_down"};
		static float start{};

		ImGui::InputInt("X Dimensions", &x);
		ImGui::InputInt("Y Dimensions", &y);
		ImGui::SameLine();
		ImGui::Separator();
		ImGui::NewLine();

		ImGui::InputInt("Extent", &extent);
		ImGui::Separator();
		ImGui::NewLine();

		// platforms.json stuff
		ImGui::Separator();
		ImGui::Text("Type:");
		auto ctr{0};
		for (auto const& [key, count] : in_specs.as_object()) {
			if (ImGui::Selectable(std::string{key}.c_str(), selected == ctr, ImGuiSelectableFlags_DontClosePopups)) {
				type = std::string{key};
				selected = ctr;
			}
			++ctr;
		}
		ImGui::Separator();
		ImGui::NewLine();

		ImGui::InputFloat("Start", &start);
		ImGui::SameLine();
		help_marker("Must be a value between 0 and 1.");
		ImGui::Separator();
		ImGui::NewLine();

		if (ImGui::Button("Create")) {
			m_is_open = false;
			// switch to entity tool, and store the specified portal for placement
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->ent_type = EntityType::platform;
			tool->current_entity = std::make_unique<fornani::Platform>(svc, sf::Vector2<std::uint32_t>{static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y)}, extent, type, start);
			console.add_log(std::string{"Initialized platform with type " + type}.c_str());
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Portal Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;

		static int width{0};
		static int height{0};
		static int destination{0};
		static int channel{0};
		static bool activate_on_contact{};
		static bool already_open{};
		static bool locked{};
		static std::string key_tag{};

		ImGui::InputInt("Width", &width);
		ImGui::Separator();
		ImGui::NewLine();

		ImGui::InputInt("Height", &height);
		ImGui::Separator();
		ImGui::NewLine();

		ImGui::InputInt("Destination Room ID", &destination);
		ImGui::SameLine();
		help_marker("Must be an existing room before being activated in-game. By convention, choose a three-digit number where the first digit indicates the region.");
		ImGui::Separator();
		ImGui::NewLine();

		ImGui::Checkbox("Already open?", &already_open);
		ImGui::SameLine();
		help_marker("Only applies to 1x1 portals that are not activated on contact (doors). If true, the door will appear open.");
		ImGui::Separator();
		ImGui::NewLine();

		ImGui::Checkbox("Activate on contact?", &activate_on_contact);
		ImGui::SameLine();
		help_marker("If left unchecked, the player will have to inspect the portal to activate it.");
		ImGui::Separator();
		ImGui::NewLine();

		ImGui::InputInt("Channel", &channel);
		ImGui::SameLine();
		help_marker("Which type of door to draw. Generally leave as 0.");

		ImGui::Checkbox("Locked?", &locked);
		if (locked) {
			std::vector<std::string> labels{};
			for (auto const& item : svc.data.item.as_array()) {
				if (item["is_key"].as_bool()) { labels.push_back(item["tag"].as_string()); }
			}
			std::ranges::sort(labels, {});
			for (auto const& lbl : labels) {
				if (ImGui::Selectable(lbl.c_str())) { key_tag = lbl.c_str(); }
			}
			ImGui::Separator();
			ImGui::NewLine();
		}

		if (ImGui::Button("Create")) {
			auto specs = fornani::PortalSpecifications{activate_on_contact, already_open, room_id, destination, channel};
			m_is_open = false;
			// switch to entity tool, and store the specified portal for placement
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			if (locked) {
				tool->current_entity = std::make_unique<fornani::Portal>(svc, sf::Vector2u{static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)}, specs, key_tag);
			} else {
				tool->current_entity = std::make_unique<fornani::Portal>(svc, sf::Vector2u{static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)}, specs);
			}
			console.add_log(std::string{"Room ID: " + std::to_string(room_id)}.c_str());
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Enemy Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;
		static int selected{};
		static int variant{};

		ImGui::Text("Type:");
		for (auto const& [key, entry] : svc.data.enemy.as_object()) {
			if (ImGui::Selectable(std::string{key}.c_str(), selected == entry["metadata"]["id"].as<int>(), ImGuiSelectableFlags_DontClosePopups)) { selected = entry["metadata"]["id"].as<int>(); }
		}
		ImGui::InputInt("Variant", &variant);
		if (ImGui::Button("Create")) {
			m_is_open = false;
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = std::make_unique<fornani::Enemy>(svc, selected, variant);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("NPC Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;

		static dj::Json in_specs{};
		in_specs = *dj::Json::from_file(std::string{finder.paths.resources.string() + "/data/npc/npc_data.json"}.c_str());
		assert(!in_specs.is_null());

		static int id{room_id};
		static std::string label{};
		static std::vector<int> quantities{};
		static int iterations{};
		static bool face_player{};
		static std::vector<std::vector<int>> suites{};

		ImGui::Separator();
		ImGui::Text("Name");
		auto ctr{0};
		static int selected{};
		for (auto const& [key, count] : in_specs.as_object()) {
			if (ImGui::Selectable(std::string{key}.c_str(), selected == ctr, ImGuiSelectableFlags_DontClosePopups)) {
				label = std::string{key};
				selected = ctr;
			}
			++ctr;
		}
		ImGui::InputInt("Number of Possible Conversations", &iterations);
		suites.resize(static_cast<std::size_t>(iterations));
		quantities.resize(static_cast<std::size_t>(iterations));
		for (auto i = 0; i < iterations; ++i) {
			ImGui::PushID(i);
			ImGui::SeparatorText(std::to_string(i).c_str());
			ImGui::InputInt("Number of Suites", &quantities.at(i));
			suites.at(i).resize(static_cast<std::size_t>(quantities.at(i)));
			for (auto j = 0; j < quantities.at(i); ++j) {
				ImGui::SeparatorText(std::to_string(j).c_str());
				ImGui::PushID(j);
				ImGui::InputInt(std::to_string(j).c_str(), &suites.at(i).at(j));
				ImGui::PopID();
			}
			ImGui::PopID();
		}

		if (ImGui::Button("Create")) {
			m_is_open = false;
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = std::make_unique<fornani::NPC>(svc, id, label, suites);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Destructible Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;
		static int id{};
		ImGui::InputInt("ID", &id);
		static bool unlit{};
		static bool inverse{};
		static bool enemy_clear{};

		ImGui::Checkbox("Unlit", &unlit);
		ImGui::Checkbox("Inverse", &inverse);
		ImGui::Checkbox("Enemy Clear", &enemy_clear);

		if (ImGui::Button("Create")) {
			m_is_open = false;
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));

			auto attributes = fornani::util::BitFlags<fornani::DestructibleAttributes>{};
			if (unlit) { attributes.set(fornani::DestructibleAttributes::unlit); }
			if (inverse) { attributes.set(fornani::DestructibleAttributes::inverse); }
			if (enemy_clear) { attributes.set(fornani::DestructibleAttributes::enemy_clear); }
			tool->current_entity = std::make_unique<fornani::Destructible>(svc, id, attributes);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Animator Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;
		static int id{};
		static char const* label{"small"};
		static char const* types[2] = {"small", "large"};
		ImGui::InputInt("ID (fix later, should be image buttons)", &id);
		auto ctr{0};
		if (ImGui::BeginCombo("Type", types[0])) {
			for (auto const& t : types) {
				if (ImGui::Selectable(t)) { label = t; }
			}
			ImGui::EndCombo();
		}
		if (ImGui::Button("Create")) {
			m_is_open = false;
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = std::make_unique<fornani::Animator>(svc, id, label);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Bed Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;
		static bool flipped{};
		ImGui::Checkbox("Flipped", &flipped);
		ImGui::SameLine();
		help_marker("By default, the foot of the bed is on the right");
		if (ImGui::Button("Create")) {
			m_is_open = false;
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = std::make_unique<fornani::Bed>(svc, 0, flipped);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Vine Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;
		static int length{};
		static int link_index{-1};
		static bool foreground{};
		static bool reversed{};
		ImGui::InputInt("Length", &length);
		ImGui::InputInt("Platform Link Index", &link_index);
		link_index = std::clamp(link_index, -1, length - 1);
		ImGui::SameLine();
		help_marker("(Optional) Defines which link will contain a platform for the player to jump on. -1 means no platform. It is possible for vines to have multiple platforms, but this editor doesn't yet support this edge case. To do "
					"this, edit the level.json manually.");
		ImGui::Checkbox("Foreground?", &foreground);
		ImGui::Checkbox("Reversed?", &reversed);
		ImGui::SameLine();
		help_marker("(not yet supported)");
		if (ImGui::Button("Create")) {
			m_is_open = false;
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = std::make_unique<fornani::Vine>(svc, length, 2, foreground, reversed, std::vector<int>{link_index});
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Chest Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;

		static int id{fornani::random::range(10000, 99999)};
		static int modifier{};
		static int type{};
		static std::string item_lbl{"item_label"};
		static char const* types[3] = {"gun", "orb", "item"};
		static bool custom{};

		ImGui::Text("ID: %i", id);
		ImGui::SameLine();
		ImGui::Checkbox("##custom", &custom);
		ImGui::SameLine();
		help_marker("Unique ID for the chest. No need to change this unless you want to.");
		if (custom) { ImGui::InputInt("ID", &id); }
		auto ctr{0};
		if (ImGui::BeginCombo("Type", types[type])) {
			for (auto const& t : types) {
				if (ImGui::Selectable(t)) { type = ctr; }
				++ctr;
			}
			ImGui::EndCombo();
		}

		ImGui::SameLine();
		help_marker("0 for gun, 1 for orbs, 2 for item");

		if (type == 0 || type == 2) {
			if (ImGui::BeginCombo("Contents", item_lbl.c_str(), ImGuiComboFlags_HeightLargest)) {
				auto labels = std::vector<std::string>{};
				switch (type) {
				case 0:
					for (auto const& gun : svc.data.weapon.as_object()) {
						if (ImGui::Selectable(gun.first.c_str())) {
							modifier = gun.second["metadata"]["id"].as<int>();
							item_lbl = gun.first.c_str();
							ImGui::SetItemDefaultFocus();
						}
					}
					break;
				case 2:
					for (auto const& item : svc.data.item.as_array()) { labels.push_back(item["tag"].as_string()); }
					std::ranges::sort(labels, {});
					for (auto const& lbl : labels) {
						if (ImGui::Selectable(lbl.c_str())) { item_lbl = lbl.c_str(); }
					}
					break;
				default: break;
				}
				ImGui::EndCombo();
			}
		} else if (type == 1) {
			ImGui::SliderInt("##rarity", &modifier, 1, 100);
			ImGui::SameLine();
			help_marker("Defines the rarity of the contents. 1 is most common, 100 is rarest.");
		}

		if (ImGui::Button("Create")) {
			m_is_open = false;
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = type == 1 ? std::make_unique<fornani::Chest>(svc, type, modifier, id) : std::make_unique<fornani::Chest>(svc, type, std::string(item_lbl), modifier, id);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Switch Button Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;
		static int id{};
		static int type{};
		ImGui::InputInt("ID", &id);
		static char const* types[4] = {"toggler", "permanent", "movable", "alternator"};

		auto ctr{0};
		if (ImGui::BeginCombo("Type", types[type])) {
			for (auto const& t : types) {
				if (ImGui::Selectable(t)) { type = ctr; }
				++ctr;
			}
			ImGui::EndCombo();
		}

		if (ImGui::Button("Create")) {
			m_is_open = false;
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = std::make_unique<fornani::SwitchButton>(svc, id, type);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Switch Block Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;
		static int id{};
		static int type{};
		ImGui::InputInt("ID", &id);
		static char const* types[4] = {"toggler", "permanent", "movable", "alternator"};

		auto ctr{0};
		if (ImGui::BeginCombo("Type", types[type])) {
			for (auto const& t : types) {
				if (ImGui::Selectable(t)) { type = ctr; }
				++ctr;
			}
			ImGui::EndCombo();
		}

		if (ImGui::Button("Create")) {
			m_is_open = false;
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = std::make_unique<fornani::SwitchBlock>(svc, id, type);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Water Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;
		static int id{};
		static int type{};
		static int width{0};
		static int height{0};
		static char const* types[3] = {"normal", "curative", "toxic"};
		auto ctr{0};
		if (ImGui::BeginCombo("Type", types[type])) {
			for (auto const& t : types) {
				if (ImGui::Selectable(t)) { type = ctr; }
				++ctr;
			}
			ImGui::EndCombo();
		}

		ImGui::InputInt("ID", &id);

		ImGui::InputInt("Width", &width);
		ImGui::InputInt("Height", &height);

		if (ImGui::Button("Create")) {
			m_is_open = false;
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = std::make_unique<fornani::Water>(svc, sf::Vector2u{static_cast<unsigned int>(width), static_cast<unsigned int>(height)}, id, static_cast<fornani::WaterType>(type));
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Train Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;
		static int style{};

		ImGui::InputInt("Style", &style);

		if (ImGui::Button("Create")) {
			m_is_open = false;
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = std::make_unique<fornani::Train>(svc, style);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Timer Block Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;
		static int id{};
		static int type{};
		ImGui::InputInt("ID", &id);
		static char const* types[2] = {"start", "finish"};

		auto ctr{0};
		if (ImGui::BeginCombo("Type", types[type])) {
			for (auto const& t : types) {
				if (ImGui::Selectable(t)) { type = ctr; }
				++ctr;
			}
			ImGui::EndCombo();
		}

		if (ImGui::Button("Create")) {
			m_is_open = false;
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = std::make_unique<fornani::TimerBlock>(svc, id, type);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Teleporter Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;
		static int id{};
		static int type{};
		static int dir{};
		ImGui::InputInt("ID", &dir);
		ImGui::InputInt("Direction", &id);
		static char const* types[2] = {"standard", "moving"};

		auto ctr{0};
		if (ImGui::BeginCombo("Type", types[type])) {
			for (auto const& t : types) {
				if (ImGui::Selectable(t)) { type = ctr; }
				++ctr;
			}
			ImGui::EndCombo();
		}

		if (ImGui::Button("Create")) {
			m_is_open = false;
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = std::make_unique<fornani::Teleporter>(svc, id, type, dir);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Turret Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;
		static int type{};
		static int pattern{};
		static int hv{};
		static char const* types[4] = {"laser", "projectile", "stun", "steam"};
		static char const* patterns[4] = {"constant", "repeater", "triggerable", "opportunistic"};
		static char const* dirs[4] = {"up", "down", "left", "right"};
		static float delay{1.f};
		static int duration{256};

		if (ImGui::BeginCombo("Type", types[type])) {
			for (auto [i, t] : std::views::enumerate(types)) {
				if (ImGui::Selectable(t)) { type = i; }
			}
			ImGui::EndCombo();
		}
		if (ImGui::BeginCombo("Pattern", patterns[pattern])) {
			for (auto [i, t] : std::views::enumerate(patterns)) {
				if (ImGui::Selectable(t)) { pattern = i; }
			}
			ImGui::EndCombo();
		}
		if (ImGui::BeginCombo("Direction", dirs[hv])) {
			for (auto [i, t] : std::views::enumerate(dirs)) {
				if (ImGui::Selectable(t)) { hv = i; }
			}
			ImGui::EndCombo();
		}
		ImGui::SliderFloat("Delay", &delay, 0.0, 1.0, "%.1f");
		ImGui::InputInt("Duration", &duration);

		if (ImGui::Button("Create")) {
			m_is_open = false;
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = std::make_unique<fornani::Turret>(svc, 0, static_cast<fornani::TurretType>(type), static_cast<fornani::TurretPattern>(pattern), fornani::CardinalDirection{hv}, fornani::TurretSettings{delay, duration});
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Light Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;
		static int id{fornani::random::range(10000, 99999)};
		static std::string type{};

		auto const& lights = svc.data.light;
		if (ImGui::BeginCombo("Type", type.empty() ? "Select..." : type.c_str())) {
			for (auto const& [name, value] : lights.as_object()) {
				if (ImGui::Selectable(name.c_str(), type == name)) { type = name; }
			}
			ImGui::EndCombo();
		}

		if (ImGui::Button("Create") && !type.empty()) {
			m_is_open = false;
			tool = std::make_unique<EntityEditor>(EntityMode::placer);
			tool->current_entity = std::make_unique<fornani::Light>(svc, id, type);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Cutscene Trigger Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;

		static int width{0};
		static int height{0};
		static int id{0};
		static bool callbox{};

		ImGui::Checkbox("Callbox?", &callbox);

		ImGui::InputInt("Width", &width);
		ImGui::Separator();
		ImGui::NewLine();

		ImGui::InputInt("Height", &height);
		ImGui::Separator();
		ImGui::NewLine();

		ImGui::InputInt("Cutscene ID", &id);
		ImGui::Separator();
		ImGui::NewLine();

		if (ImGui::Button("Create")) {
			m_is_open = false;
			auto attributes = fornani::util::BitFlags<fornani::CutsceneTriggerAttributes>{};
			if (callbox) { attributes.set(fornani::CutsceneTriggerAttributes::callbox); }
			// switch to entity tool, and store the specified portal for placement
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = std::make_unique<fornani::CutsceneTrigger>(svc, sf::Vector2u{static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)}, id, attributes);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
	if (ImGui::BeginPopupModal("Box Collider Specifications", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
		m_is_open = true;

		static int width{1};
		static int height{1};
		static bool wallslide{};

		ImGui::Checkbox("Wallslide?", &wallslide);

		ImGui::InputInt("Width", &width);
		ImGui::Separator();

		ImGui::InputInt("Height", &height);
		ImGui::Separator();

		if (ImGui::Button("Create")) {
			m_is_open = false;
			tool = std::move(std::make_unique<EntityEditor>(EntityMode::placer));
			tool->current_entity = std::make_unique<fornani::BoxCollider>(svc, sf::Vector2u{static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)}, wallslide);
			ImGui::CloseCurrentPopup();
		}
		close_popup();
	}
}

void PopupHandler::help_marker(char const* desc) {
	ImGui::TextDisabled("(?)");
	if (ImGui::IsItemHovered()) {
		ImGui::BeginTooltip();
		ImGui::PushTextWrapPos(ImGui::GetFontSize() * 35.0f);
		ImGui::TextUnformatted(desc);
		ImGui::PopTextWrapPos();
		ImGui::EndTooltip();
	}
}

} // namespace pi
