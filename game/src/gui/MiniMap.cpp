
#include <fornani/entities/player/Player.hpp>
#include <fornani/entity/NPC.hpp>
#include <fornani/gui/MiniMap.hpp>
#include <fornani/service/ServiceProvider.hpp>
#include <fornani/world/Map.hpp>
#include <algorithm>

namespace fornani::gui {

MiniMap::MiniMap(automa::ServiceProvider& svc)
	: m_texture(svc), m_speed{64.f}, m_scale{32.f}, m_flat_shader{svc.finder},
	  m_colors{.tile{colors::pioneer_dark_red}, .border{201, 9, 42}, .hovered_center{136, 19, 43}, .hovered_border{colors::pioneer_red}, .undiscovered_center{colors::pioneer_black}, .undiscovered_border{colors::navy_blue}},
	  m_services{&svc} {
	m_border.setOutlineColor(colors::pioneer_dark_red);
	m_border.setOutlineThickness(-4.f);
	m_border.setFillColor(sf::Color::Transparent);
	m_physics.set_global_friction(0.9f);
}

void MiniMap::set_textures(automa::ServiceProvider& svc) {
	m_reticle.emplace(svc, "map_reticle", sf::Vector2i{12, 12});
	m_reticle->center();
	m_reticle->push_and_set_animation("basic", {0, 4, 40, -1});
	m_border.setSize(svc.window->f_screen_dimensions());
}

void MiniMap::set_markers(world::Map& map, player::Player& player) {
	auto room_id = map.room_id;
	auto it = std::find_if(m_atlas.begin(), m_atlas.end(), [room_id](auto const& e) { return e->get_id() == room_id; });
	if (it == m_atlas.end()) { return; }
	auto room_pos = (*it)->get_position();

	m_player_position = player.get_collider().get_center() * m_texture_scale / constants::f_cell_size + room_pos;

	auto mit = std::find_if(m_markers.begin(), m_markers.end(), [](auto const& marker) { return marker.type == MapIconFlags::nani; });
	if (mit != m_markers.end()) {
		mit->position = m_player_position;
	} else {
		m_markers.push_back({MapIconFlags::nani, m_player_position, map.room_id, {}, "nani"});
	}

	if (player.has_item("gobe_plugin")) {
		auto npcs = map.get_entities<NPC>();
		auto git = std::ranges::find_if(npcs, [](auto& n) { return n->get_specifier() == 3 && !n->is_hidden(); });
		if (git != npcs.end()) {
			auto& gobe = *git;
			auto gobepos = gobe->get_world_position() * m_texture_scale / constants::f_cell_size + room_pos;
			m_markers.push_back({MapIconFlags::gobe, gobepos, map.room_id, {}, "gobe"});
		}
	}
}

void MiniMap::add_quest_marker(QuestMarkerType type, int room_id) {
	auto it = std::find_if(m_atlas.begin(), m_atlas.end(), [room_id](auto const& e) { return e->get_id() == room_id; });
	if (it == m_atlas.end()) { return; }
	auto room_pos = (*it)->get_center();
	m_markers.push_back(MapIcon{MapIconFlags::quest, room_pos, room_id, {}, "quest"});
}

void MiniMap::add_pin(automa::ServiceProvider& svc, MapPinType type) {
	auto scaled_port = m_port_dimensions.componentWiseDiv(m_view.getSize());
	auto pos = (m_view.getCenter().componentWiseMul(scaled_port) - m_physics.position) / get_ratio();
	switch (type) {
	case MapPinType::treasure: m_markers.push_back(MapIcon{MapIconFlags::chest, pos}); break;
	case MapPinType::boss: m_markers.push_back(MapIcon{MapIconFlags::boss, pos}); break;
	case MapPinType::landmark: m_markers.push_back(MapIcon{MapIconFlags::landmark, pos}); break;
	}
	svc.data.add_map_pin(static_cast<int>(type), pos);
}

void MiniMap::set_pin(automa::ServiceProvider& svc, MapPinType type, sf::Vector2f pos) {
	auto scaled_port = m_port_dimensions.componentWiseDiv(m_view.getSize());
	switch (type) {
	case MapPinType::treasure: m_markers.push_back(MapIcon{MapIconFlags::chest, pos}); break;
	case MapPinType::boss: m_markers.push_back(MapIcon{MapIconFlags::boss, pos}); break;
	case MapPinType::landmark: m_markers.push_back(MapIcon{MapIconFlags::landmark, pos}); break;
	}
	svc.data.add_map_pin(static_cast<int>(type), pos);
}

void MiniMap::remove_pin(automa::ServiceProvider& svc) {
	auto scaled_port = m_port_dimensions.componentWiseDiv(m_view.getSize());
	auto pos = (m_view.getCenter().componentWiseMul(scaled_port) - m_physics.position) / get_ratio();
	if (m_reticle) {
		auto itype = MapIconFlags{};
		switch (m_hovered_pin) {
		case MapPinType::treasure: itype = MapIconFlags::chest; break;
		case MapPinType::boss: itype = MapIconFlags::boss; break;
		case MapPinType::landmark: itype = MapIconFlags::landmark; break;
		default: return; // ignore static pin types
		}
		std::erase_if(m_markers, [&](auto const& marker) {
			auto delete_me = marker.type == itype && m_reticle->get_sprite().getGlobalBounds().contains(marker.window_position);
			if (delete_me) { svc.data.remove_map_pin(static_cast<int>(m_hovered_pin), marker.position); }
			return delete_me;
		});
	}
}

void MiniMap::clear_custom_pins() {
	std::erase_if(m_markers, [&](auto const& marker) { return marker.type == MapIconFlags::chest || marker.type == MapIconFlags::landmark || marker.type == MapIconFlags::boss; });
}

void MiniMap::bake(automa::ServiceProvider& svc, dj::Json const& in) {
	m_atlas.push_back(std::make_unique<MapTexture>(svc));
	auto& current_map{m_atlas.back()};
	m_texture_scale = current_map->get_scale();
	current_map->bake(in);
	m_extent.position.x = std::min(current_map->get_position().x, m_extent.position.x);
	m_extent.size.x = std::max(current_map->get_position().x + current_map->get_dimensions().x, m_extent.size.x);
	m_extent.position.y = std::min(current_map->get_position().y, m_extent.position.y);
	m_extent.size.y = std::max(current_map->get_position().y + current_map->get_dimensions().y, m_extent.size.y);

	if (!in["meta"]["minimap"].as_bool()) { return; }

	// keep track of total items in world
	for (auto const& chest : in["entities"]["chests"].as_array()) {
		if (chest["type"].as<int>() == 1) { continue; } // skip orb chests
		svc.data.register_loot(chest);
	}

	auto room_id = in["meta"]["room_id"].as<int>();
	auto it = std::find_if(m_atlas.begin(), m_atlas.end(), [room_id](auto const& e) { return e->get_id() == room_id; });
	if (it == m_atlas.end()) { return; }
	auto room_pos = (*it)->get_position();
	for (auto const& bed : in["entities"]["beds"].as_array()) { m_markers.push_back({MapIconFlags::bed, sf::Vector2f{bed["position"][0].as<float>(), bed["position"][1].as<float>()} * m_texture_scale + room_pos, room_id}); }
	for (auto const& portal : in["entities"]["portals"].as_array()) {
		if (!portal["activate_on_contact"].as_bool()) {
			auto pos = sf::Vector2f{portal["position"][0].as<float>(), portal["position"][1].as<float>()} * m_texture_scale + room_pos;
			m_markers.push_back({MapIconFlags::door, pos, room_id});
			auto dest_room_id = portal["destination_id"].as<int>();
			auto dest_it = std::find_if(m_atlas.begin(), m_atlas.end(), [dest_room_id](auto const& e) { return e->get_id() == dest_room_id; });
			if (dest_it == m_atlas.end()) { continue; }
			auto dest_room_pos = (*dest_it)->get_position();
			auto dest_room = svc.data.get_map_json_from_id(dest_room_id);
			if (!dest_room) { continue; }
			auto in_dest = dest_room->get()["entities"]["portals"];
			for (auto const& dest_port : in_dest.as_array()) {
				if (dest_port["destination_id"].as<int>() != room_id) { continue; }
				auto dest_pos = sf::Vector2f{dest_port["position"][0].as<float>(), dest_port["position"][1].as<float>()} * m_texture_scale + dest_room_pos;
				m_dotted_lines.push_back(DoorConnection{room_id, dest_room_id, DottedLine{std::make_pair(pos, dest_pos), 12.f, {colors::pioneer_dark_red, 4.f}}});
			}
		}
	}
	for (auto const& save : in["entities"]["save_point"].as_array()) {
		m_markers.push_back({MapIconFlags::save, sf::Vector2f{save["position"][0].as<float>(), save["position"][1].as<float>()} * m_texture_scale + room_pos, room_id});
		if (save["id"].as<int>() != room_id) { NANI_LOG_ERROR(m_logger, "Found corrupted save point in room {}!", room_id); }
	}
}

void MiniMap::render(automa::ServiceProvider& svc, sf::RenderWindow& win, player::Player& player, sf::Vector2f cam, sf::Sprite& icon_sprite) {
	static auto flash_frame{util::Circuit{4}};
	if (svc.ticker.every_x_frames(10)) { flash_frame.modulate(1); }
	m_view = svc.window->get_view();
	auto port = svc.window->get_viewport();
	auto letterbox = svc.window->get_letterbox();
	auto divisor = m_view.getSize();
	auto scaled_port = svc.window->get_viewport();

	scaled_port.size = m_port_dimensions.componentWiseDiv(divisor);
	port.size.x = m_port_dimensions.x / divisor.x;
	port.size.y = (m_port_dimensions.y / divisor.y) - (1.f - letterbox.y);

	scaled_port.position = m_port_position.componentWiseDiv(divisor);
	port.position.x = m_port_position.x / divisor.x - cam.x / divisor.x;
	port.position.y = (m_port_position.y / divisor.y - cam.y / divisor.y) + (1.f - letterbox.y) * 0.5f;

	m_view.setScissor(svc.window->get_viewport());

	m_view.setViewport(port);
	win.setView(m_view);

	if (port.size.x == 0.f || port.size.y == 0.f) { return; }

	if (has_flag_set(MiniMapFlags::open) && m_mode != MiniMapMode::minimal) {
		for (auto& line : m_dotted_lines) {
			if (!svc.data.is_room_discovered(line.source) || !svc.data.is_room_discovered(line.destination)) { continue; }
			line.line.render(win, get_ratio(), m_physics.position, scaled_port.size);
		}
	}

	for (auto& room : m_atlas) {

		auto is_discovered = svc.data.is_room_discovered(room->get_id());
		auto color = m_colors.tile;

		// check if the undiscovered room is adjacent to a discovered one
		auto undiscovered_adjacent = false;
		auto hovered = room->get_id() == get_currently_hovered_room();
		if (!is_discovered) { undiscovered_adjacent = svc.data.is_room_adjacent_to_discovered(room->get_id()); }
		if (!is_discovered && !undiscovered_adjacent) { continue; }
		if (undiscovered_adjacent) { color = m_colors.undiscovered_center; }

		auto const out_of_range = has_flag_set(MiniMapFlags::limited) && room->get_biome() != "firstwind";
		if (out_of_range) { continue; }

		room->set_resolution(m_resolution);
		m_map_sprite.emplace(room->get());
		m_map_sprite->setTexture(room->get(), true);
		auto outline{sf::Sprite{room->get()}};

		auto const lores = m_resolution == Resolution::low;
		auto const medres = m_resolution == Resolution::medium;
		auto const lod_divisor = lores ? 4.f : medres ? 2.f : 1.f;

		m_map_sprite->setScale((get_ratio_vec2()).componentWiseDiv(scaled_port.size) * lod_divisor);
		m_map_sprite->setPosition((room->get_position() * get_ratio() + m_physics.position).componentWiseDiv(scaled_port.size));
		outline.setScale((get_ratio_vec2()).componentWiseDiv(scaled_port.size) * lod_divisor);
		for (auto i{-1}; i < 2; ++i) {
			for (auto j{-1}; j < 2; ++j) {
				if ((std::abs(i) % 2 == 0 && std::abs(j) % 2 == 0) || (std::abs(i) % 2 == 1 && std::abs(j) % 2 == 1)) { continue; }
				auto skew{sf::Vector2f{static_cast<float>(i), static_cast<float>(j)}};
				auto skew_factor = m_resolution == Resolution::high ? 2.f : m_resolution == Resolution::medium ? 2.f : 2.f;
				auto adjustment = (skew * skew_factor).componentWiseDiv(scaled_port.size);
				outline.setPosition((room->get_position() * get_ratio() + m_physics.position).componentWiseDiv(scaled_port.size) + adjustment);
				color = undiscovered_adjacent ? m_colors.undiscovered_border : hovered ? m_colors.hovered_border : m_colors.border;
				m_flat_shader.finalize(color);
				m_flat_shader.submit(win, outline);
			}
		}
		if (m_map_sprite->getGlobalBounds().contains(svc.window->f_center_screen())) {
			auto const map_data = svc.data.get_map_json_from_id(room->get_id());
			if (!map_data) { continue; }
			auto const& result = std::move(*map_data);
			if (svc.data.is_room_discovered(room->get_id()) && !result.get()["meta"]["properties"]["hidden"].as_bool()) { m_currently_hovered_room = room->get_id(); }
			if (m_currently_hovered_room != m_previously_hovered_room && has_flag_set(MiniMapFlags::open)) { svc.soundboard.play_sound("pioneer_pap"); }
			m_previously_hovered_room = m_currently_hovered_room;
		}
		if (m_map_sprite) {
			color = undiscovered_adjacent ? m_colors.undiscovered_center : hovered ? m_colors.hovered_center : m_colors.tile;
			m_flat_shader.finalize(color);
			m_flat_shader.submit(win, *m_map_sprite);
		}
	}
	icon_sprite.setScale(constants::f_scale_vec.componentWiseDiv(port.size));
	auto icon_dim{8};
	if (m_mode != MiniMapMode::minimal) {
		for (auto& element : m_markers) {
			auto skip = element.type != MapIconFlags::quest && element.type != MapIconFlags::chest && element.type != MapIconFlags::landmark && element.type != MapIconFlags::boss;
			if (!svc.data.is_room_discovered(element.room_id) && skip) { continue; }
			if (element.type == MapIconFlags::save && !player.has_item("save_plugin")) { continue; }
			icon_sprite.setTextureRect(sf::IntRect{{icon_dim * flash_frame.get(), static_cast<int>(element.type) * icon_dim}, {icon_dim, icon_dim}});
			icon_sprite.setPosition((element.position * get_ratio() + m_physics.position).componentWiseDiv(scaled_port.size));
			element.window_position = (element.position * get_ratio() + m_physics.position).componentWiseDiv(scaled_port.size);
			if (element.type == MapIconFlags::nani) { icon_sprite.setScale(icon_sprite.getScale().componentWiseMul(player.get_facing_scale())); }
			win.draw(icon_sprite);
		}
		if (m_reticle && has_flag_set(MiniMapFlags::open)) {
			m_reticle->set_scale(constants::f_scale_vec.componentWiseDiv(scaled_port.size));
			m_reticle->set_position(svc.window->f_center_screen());
			win.draw(*m_reticle);
			if (has_flag_set(MiniMapFlags::marker_hovered)) {
				if (m_tooltip) { m_tooltip->render(win, cam, constants::f_scale_vec.componentWiseDiv(port.size)); }
			}
		}
		if (has_flag_set(MiniMapFlags::open) && m_message && has_flag_set(MiniMapFlags::out_of_range)) {
			m_message->setPosition(svc.window->f_center_screen() + sf::Vector2f{0.f, 170.f});
			static auto const start_time = std::chrono::steady_clock::now();
			auto const elapsed_seconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - start_time).count();
			auto const t = 0.5f + 0.5f * std::sin(elapsed_seconds * 2.5f);
			m_message->setFillColor(color_lerp(colors::pioneer_red, colors::pioneer_dark_red, t));
			win.draw(*m_message);
		}
	}
	svc.window->restore_view();

	if (!debug::is_production()) {
		ImGui::SetNextWindowSize(ImVec2{256.f, 128.f});
		if (ImGui::Begin("Map Debug")) {
			ImGui::Text("m_texture_scale: %.2f", m_texture_scale);
			ImGui::Text("position: (%.2f, %.2f)", get_position().x, get_position().y);
			ImGui::End();
		}
	}
}

void MiniMap::update() {
	auto min = sf::Vector2f{-m_extent.size.x * get_ratio() + m_view.getCenter().x, -m_extent.size.y * get_ratio() + m_view.getCenter().y};
	auto max = sf::Vector2f{-m_extent.position.x * get_ratio() + m_view.getCenter().x, -m_extent.position.y * get_ratio() + m_view.getCenter().y};

	m_physics.position.x = std::clamp(m_physics.position.x, min.x, max.x);
	m_physics.position.y = std::clamp(m_physics.position.y, min.y, max.y);

	m_pan_limit_x = m_physics.position.x == min.x || m_physics.position.x == max.x;
	m_pan_limit_y = m_physics.position.y == min.y || m_physics.position.y == max.y;

	m_resolution = m_scale < 32.f ? Resolution::high : m_scale < 128.f ? Resolution::medium : Resolution::low;
	if (has_flag_set(MiniMapFlags::moving)) {
		m_physics.set_global_friction(0.9f);
		if ((m_target_position - m_physics.position).length() > constants::small_value) {
			m_steering.target(m_physics, m_target_position, 0.003f);
		} else {
			m_target_position = m_physics.position;
		}
	} else {
		m_physics.set_global_friction(0.5f);
		m_steering.target(m_physics, m_target_position, 0.1f);
	}
	set_flag(MiniMapFlags::moving, false);
	m_physics.simple_update();
	if (m_reticle) {
		set_flag(MiniMapFlags::marker_hovered, false);
		for (auto const& m : m_markers) {
			if (m_reticle->get_sprite().getGlobalBounds().contains(m.window_position)) {
				switch (m.type) {
				case MapIconFlags::chest: m_hovered_pin = MapPinType::treasure; break;
				case MapIconFlags::landmark: m_hovered_pin = MapPinType::landmark; break;
				case MapIconFlags::boss: m_hovered_pin = MapPinType::boss; break;
				default: m_hovered_pin = MapPinType::NONE; break;
				}
				set_flag(MiniMapFlags::marker_hovered);
				if (m.tag && !m_tooltip) { m_tooltip.emplace(*m_services, "dark", *m.tag, m.window_position + sf::Vector2f{16.f, 16.f}); }
			}
		}
		m_reticle->tick();
		has_flag_set(MiniMapFlags::marker_hovered) ? m_reticle->set_channel(0) : m_reticle->set_channel(1);
	}
	if (!has_flag_set(MiniMapFlags::marker_hovered)) { m_tooltip.reset(); }
	if (m_tooltip) { m_tooltip->update(); }
	if (!m_message) {
		auto const& svc = *m_services;
		m_message.emplace(svc.text.fonts.title.font);
		m_message->setString(svc.data.gui_text["minimap"]["out_of_range"].as_string());
		m_message->setCharacterSize(svc.text.fonts.title.glyph_size);
		m_message->setFillColor(colors::pioneer_red);
		m_message->setOrigin(m_message->getLocalBounds().getCenter());
	}
}

void MiniMap::clear_atlas() { m_atlas.clear(); }

void MiniMap::move(sf::Vector2f direction) {
	auto speed = m_speed;
	if (std::abs(direction.x) + std::abs(direction.y) > 1.f) { speed /= std::sqrt(2.f); }
	m_steering.target(m_physics, m_physics.position - direction * speed, 0.002f);
	m_target_position = m_physics.position;
	set_flag(MiniMapFlags::moving);
}

void MiniMap::zoom(float amount) {
	auto prev_ratio = get_ratio();
	auto max_scale{64.f};
	m_scale = std::clamp(m_scale + amount, m_texture_scale, m_texture_scale * max_scale);
	m_zoom_limit = m_scale == m_texture_scale || m_scale == m_texture_scale * max_scale;
	auto r_delta = get_ratio() - prev_ratio;
	auto sz{m_port_dimensions.componentWiseDiv(m_view.getSize())};
	m_center_position = (m_physics.position - m_view.getCenter().componentWiseMul(sz)) / prev_ratio;
	if (std::abs(r_delta) > 0.f) { m_physics.position += m_center_position * r_delta; }
	m_target_position = m_physics.position;
}

void MiniMap::toggle_mode() {
	switch (m_mode) {
	case MiniMapMode::full: m_mode = MiniMapMode::icons_only; break;
	case MiniMapMode::icons_only: m_mode = MiniMapMode::minimal; break;
	case MiniMapMode::minimal: m_mode = MiniMapMode::full; break;
	}
}

void MiniMap::center() {
	auto sz{m_port_dimensions.componentWiseDiv(m_view.getSize())};
	m_target_position = -m_player_position * get_ratio() + m_view.getCenter().componentWiseMul(sz);
}

void MiniMap::set_port_position(sf::Vector2f to_position) { m_port_position = to_position; }

void MiniMap::set_port_dimensions(sf::Vector2f to_dimensions) { m_port_dimensions = to_dimensions; }

} // namespace fornani::gui
