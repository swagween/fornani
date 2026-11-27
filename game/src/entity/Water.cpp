
#include <fornani/entities/player/Player.hpp>
#include <fornani/entity/Water.hpp>
#include <fornani/service/ServiceProvider.hpp>
#include <fornani/world/Map.hpp>

namespace fornani {

Water::Water(automa::ServiceProvider& svc, dj::Json const& in) : Entity(svc, in, "water"), m_bounding_box{get_world_dimensions()}, m_replenish_cooldown{260}, m_mode{sf::BlendNone} {
	unserialize(in);
	p_animatable.set_channel(get_i_type());
	auto lookup = sf::Vector2i{66 * static_cast<int>(m_type), 0};
	auto buffer = sf::Vector2i{1, 1};
	repeatable = false;
	copyable = false;

	auto mpos = get_world_position().length() < constants::small_value ? -constants::f_cell_vec : get_world_position();
	m_bounding_box.set_position(mpos);
	auto u_dimensions = sf::Vector2u{p_animatable.get_dimensions()};
	if (!m_texture.resize(u_dimensions)) { NANI_LOG_WARN(m_logger, "Failed to resize map texture"); }
	if (!m_surface_texture.resize(sf::Vector2u{u_dimensions.x, 64})) { NANI_LOG_WARN(m_logger, "Failed to resize map texture"); }
	m_surface_texture.clear(sf::Color::Transparent);

	auto state = sf::RenderStates{m_mode};

	auto wat = sf::Sprite{svc.assets.get_texture("water")};
	auto spr = sf::Sprite{svc.assets.get_texture("water_surface")};
	wat.setTextureRect(sf::IntRect{lookup + buffer, constants::i_resolution_vec * 4});
	spr.setTextureRect(sf::IntRect{lookup + buffer, constants::i_resolution_vec * 4});
	m_texture.draw(wat, state);
	m_surface_texture.draw(spr, state);

	m_texture.display();
	m_surface_texture.display();
	m_texture.setRepeated(true);
	m_surface_texture.setRepeated(true);

	if (m_type == WaterType::curative) {
		m_sparkler.emplace(svc, get_world_dimensions(), colors::nani_white, "curative_water");
		m_sparkler->set_position(get_world_position());
	}
}

Water::Water(automa::ServiceProvider& svc, sf::Vector2u dimensions, int id, WaterType type) : Entity(svc, "water", id, dimensions), m_type{type} {
	repeatable = false;
	copyable = false;
}

void Water::serialize(dj::Json& out) {
	Entity::serialize(out);
	out["type"] = static_cast<int>(m_type);
}

void Water::unserialize(dj::Json const& in) {
	Entity::unserialize(in);
	m_type = static_cast<WaterType>(in["type"].as<int>());
}

void Water::expose() {
	Entity::expose();
	static int type{};
	ImGui::InputInt("Type", &type);
	m_type = static_cast<WaterType>(type);
}

void Water::update([[maybe_unused]] automa::ServiceProvider& svc, [[maybe_unused]] world::Map& map, [[maybe_unused]] SceneContext& context, [[maybe_unused]] player::Player& player) {
	auto const froze = map.is_cold() && map.get_temperature() > 0.99f;
	if (has_flag_set(WaterFlags::frozen) && !froze) { svc.soundboard.play_sound("water_steam"); }
	set_flag(WaterFlags::frozen, froze);
	auto const next_opacity = map.is_cold() ? 1.f - map.get_temperature() : 1.f;
	if (next_opacity > m_opacity) {
		if (map.get_temperature() > 0.3f && map.get_temperature() < 0.6f && svc.ticker.every_x_ticks(10)) {
			auto const p = get_bounding_box().get_position();
			auto const d = get_bounding_box().get_dimensions();
			if (random::percent_chance(20)) {
				auto const spawn_pos = sf::Vector2f{random::range_float(p.x, p.x + d.x), random::range_float(p.y, p.y + d.y)};
				map.spawn_effect(svc, "big_steam", spawn_pos, {0.f, -0.3f});
			}
		}
	}
	m_opacity = next_opacity;
	auto const player_submerged = m_bounding_box.contains_point(player.get_collider().get_top() + sf::Vector2f{0.f, -2.f});
	if (player_submerged) {
		player.get_collider().set_flag(shape::ColliderFlags::on_ice, false);
		if (map.get_temperature() > 0.35f && !map.is_warmed_up() && map.is_cold()) { player.freeze_solid(); }
	}
	if (player_submerged) {
		player.get_collider().set_flag(shape::ColliderFlags::submerged);
	} else if (player.get_collider().has_flag_set(shape::ColliderFlags::in_water)) {
		player.exit_water();
	}
	if (has_flag_set(WaterFlags::frozen)) { return; }
	m_replenish_cooldown.update();
	if (m_sparkler) { m_sparkler->update(svc); }

	if (m_type == WaterType::toxic) {
		auto const player_position = player.get_position();
		auto const& vertices = get_bounding_box().vertices;
		auto const min_x = std::min(vertices[0].x, vertices[2].x);
		auto const max_x = std::max(vertices[0].x, vertices[2].x);
		auto const min_y = std::min(vertices[0].y, vertices[2].y);
		auto const max_y = std::max(vertices[0].y, vertices[2].y);

		auto const sound_position = sf::Vector2f{std::clamp(player_position.x, min_x, max_x), std::clamp(player_position.y, min_y, max_y)};

		svc.soundboard.repeat_sound("bubbling_liquid", 1U, sound_position);
	}
	if (m_bounding_box.contains_point(player.get_collider().get_bottom())) {
		if (!has_flag_set(WaterFlags::touched)) {
			m_replenish_cooldown.start();
			set_flag(WaterFlags::touched);
		}
		if (m_type == WaterType::curative) {
			if (m_replenish_cooldown.is_almost_complete()) {
				m_replenish_cooldown.start();
				player.heal();
				svc.soundboard.play_sound("heal");
			}
			svc.soundboard.repeat_sound("regenerate");
		}
	} else {
		set_flag(WaterFlags::touched, false);
		m_replenish_cooldown.cancel();
	}
	if (m_bounding_box.overlaps(player.waterbox)) {
		if (m_type == WaterType::toxic) {
			auto const rate = player.has_item_equipped("purifier") ? 0.0015f : 0.007f;
			player.add_toxicity(rate);
		}
		if (!has_flag_set(WaterFlags::splashed) && !player.get_collider().has_flag_set(shape::ColliderFlags::in_water)) {
			svc.soundboard.flags.world.set(audio::World::splash);
			map.spawn_effect(svc, "splash", sf::Vector2f{player.get_collider().get_center().x, m_bounding_box.get_position().y}, {}, get_i_type());
		}
		player.get_collider().set_flag(shape::ColliderFlags::in_water);
		set_flag(WaterFlags::splashed);
	} else {
		set_flag(WaterFlags::splashed, false);
	}

	m_wave_timer.update(m_type == WaterType::toxic ? 0.001f : 0.005f);
	m_level = sf::Vector2f{0.f, map.get_water_level() + map.get_biome_properties()["water_level"].as<float>()};
	auto pos = get_world_position() == sf::Vector2f{0.f, 0.f} ? -constants::f_cell_vec : get_world_position();
	m_bounding_box.set_position(pos);
	m_bounding_box.set_position(m_bounding_box.get_position() - m_level);
}

void Water::render(sf::RenderWindow& win, sf::Vector2f cam, float size) {
	if (has_flag_set(WaterFlags::frozen)) { return; }
	highlighted ? drawbox.setFillColor(sf::Color{60, 255, 120, 180}) : drawbox.setFillColor(sf::Color{60, 255, 120, 80});
	Entity::render(win, cam, size);
	if (!m_editor) {
		drawbox.setSize(get_world_dimensions() * size);
		drawbox.setPosition(get_world_dimensions() * size + cam);
		// win.draw(drawbox);
	}
	if (m_editor) { return; }
	auto sprite = sf::Sprite{m_texture.getTexture()};

	auto const offset = sf::Vector2f{0.f, -6.f * m_opacity};
	auto phase = m_wave_timer.get();
	auto wrapped = std::fmod(phase, 2.f * std::numbers::pi);
	auto const shift_multiplier = 2.f;
	m_wave_shift.x = m_type == WaterType::toxic ? 0.f : std::cos(wrapped);
	m_wave_shift.y = std::sin(2.f * wrapped) + 2.f;
	m_wave_shift *= m_opacity;
	if (phase >= 2.f * std::numbers::pi) { m_wave_timer.reset(); }
	auto const final_position = sf::Vector2f{m_bounding_box.get_position().x + m_wave_shift.x * 3.f, m_bounding_box.get_position().y + m_wave_shift.y * shift_multiplier};

	auto const color = sf::Color{255, 255, 255, static_cast<std::uint8_t>(m_opacity * 255.f)};
	auto states = sf::RenderStates{};
	states.blendMode = sf::BlendAlpha;

	sprite.setTextureRect(sf::IntRect{{}, sf::Vector2i{get_world_dimensions() * 0.5f}});
	sprite.setScale(constants::f_scale_vec);
	sprite.setPosition(final_position - cam + sf::Vector2f{0.f, 2.f} + m_wave_shift + offset);
	win.draw(sprite, states);
	auto surface_sprite = sf::Sprite{m_surface_texture.getTexture()};
	surface_sprite.setTextureRect(sf::IntRect{{}, sf::Vector2i{static_cast<int>(get_world_dimensions().x * 0.5f), 32}});
	surface_sprite.setScale(constants::f_scale_vec);
	surface_sprite.setPosition(final_position + m_wave_shift - cam + offset);
	surface_sprite.setColor(color);
	win.draw(surface_sprite, states);
	if (m_sparkler) { m_sparkler->render(win, cam); }
}

} // namespace fornani
