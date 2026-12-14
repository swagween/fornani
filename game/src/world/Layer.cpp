
#include "fornani/world/Layer.hpp"
#include <fornani/core/Debug.hpp>
#include <fornani/service/ServiceProvider.hpp>
#include <fornani/shader/LightShader.hpp>
#include <fornani/shader/Palette.hpp>
#include <cmath>
#include "fornani/graphics/DayNightShifter.hpp"
#include "fornani/utils/Constants.hpp"
#include "fornani/utils/WorldClock.hpp"

namespace fornani::world {

auto Layer::get_texture() const -> sf::Texture const& { return m_texture.day.getTexture(); }

void Layer::set_sprite(sf::Sprite& sprite, sf::Vector2f const cam) const {
	auto const border = sf::Vector2i{512, 512};
	sprite.setScale(constants::f_scale_vec);
	if (middleground()) {
		sprite.setTextureRect(sf::IntRect{-border, {sf::Vector2i{m_texture.day.getSize()} + 2 * border}});
		sprite.setPosition(-cam - sf::Vector2f{2 * border});
	} else {
		sprite.setTextureRect(sf::IntRect{{}, sf::Vector2i{m_texture.day.getSize()}});
		sprite.setPosition({-cam.x * m_parallax, -cam.y});
	}
}

void Layer::generate_textures(sf::Texture const& tex, bool day_night_shift, bool temp) {
	m_texture.day.clear(sf::Color::Transparent);
	m_texture.twilight.clear(sf::Color::Transparent);
	m_texture.night.clear(sf::Color::Transparent);
	if (!m_flags.test(LayerFlags::animated)) {
		auto amt = day_night_shift ? static_cast<int>(fornani::TimeOfDay::END) : temp ? 2 : 1;
		for (int cycle = 0; cycle < amt; ++cycle) {
			auto time = !day_night_shift && !temp ? TimeOfDay::day : static_cast<fornani::TimeOfDay>(cycle);
			auto const is_day = time == fornani::TimeOfDay::day;
			auto const is_twilight = time == fornani::TimeOfDay::dawn || time == fornani::TimeOfDay::dusk;
			auto const is_night = time == fornani::TimeOfDay::night;
			auto lookup = is_day ? 0 : is_twilight ? 1 : 2;
			if (tex.getSize().x < 512) { lookup = 0; }

			auto& texture = is_day ? m_texture.day : (is_twilight ? m_texture.twilight : m_texture.night);
			sf::Vector2u size = grid.dimensions * constants::ui_cell_resolution;
			if (!texture.resize(size)) { NANI_LOG_ERROR(m_logger, "Layer texture not created."); }
			texture.clear(sf::Color::Transparent);
			sf::Sprite tile{tex};
			for (auto& cell : grid.cells) {
				auto x_coord = static_cast<int>((cell.value % constants::tileset_dimensions.x + lookup * constants::tileset_dimensions.x) * constants::i_cell_resolution);
				auto y_coord = static_cast<int>(std::floor(cell.value / constants::tileset_dimensions.x) * constants::i_cell_resolution);
				tile.setTextureRect(sf::IntRect({x_coord, y_coord}, constants::i_resolution_vec));
				tile.setPosition(cell.position() / constants::f_scale_factor);
				if (cell.is_occupied() && !cell.is_special()) { texture.draw(tile); }
			}
			texture.display();
		}
	} else {
		m_animated_texture.emplace();
		for (auto [i, frame] : std::views::enumerate(m_animated_texture->frames)) {
			sf::Vector2u size = grid.dimensions * constants::ui_cell_resolution;
			if (!frame.resize(size)) { NANI_LOG_ERROR(m_logger, "Layer texture not created."); }
			frame.clear(sf::Color::Transparent);

			sf::Sprite tile{tex};
			for (auto& cell : grid.cells) {
				auto x_coord = static_cast<int>((cell.value % constants::tileset_dimensions.x) * constants::i_cell_resolution);
				auto y_coord = static_cast<int>(std::floor(cell.value / constants::tileset_dimensions.x) * constants::i_cell_resolution + i * constants::tileset_dimensions.y * constants::i_cell_resolution);
				tile.setTextureRect(sf::IntRect({x_coord, y_coord}, constants::i_resolution_vec));
				tile.setPosition(cell.position() / constants::f_scale_factor);
				if (cell.is_occupied() && !cell.is_special()) { frame.draw(tile); }
			}
			frame.display();
		}
	}
}

void Layer::render(automa::ServiceProvider& svc, sf::RenderTarget& win, graphics::DayNightShifter& shifter, float fade, sf::Vector2f cam, LayerRenderFlags flags) const {
	if (!debug::is_production()) { return; }
	if (background() != flags.is_bg) { return; }

	std::uint8_t alpha = std::lerp(0, 255, fade);
	std::uint8_t revalpha = std::lerp(0, 255, 1.f - fade);
	if (flags.day_night_shift) {
		auto sprites = std::vector<sf::Sprite>{sf::Sprite{m_texture.day.getTexture()}, sf::Sprite{m_texture.twilight.getTexture()}, sf::Sprite{m_texture.night.getTexture()}};
		for (auto [i, sprite] : std::views::enumerate(sprites)) {
			set_sprite(sprite, cam);
			if (obscuring()) { shifter.render(svc, win, sprite, i, alpha); }
			if (reverse_obscuring()) { shifter.render(svc, win, sprite, i, revalpha); }
			if (not_obscuring()) { shifter.render(svc, win, sprite, i); }
		}
	} else if (flags.temp_shift) {
		auto sprites = std::vector<sf::Sprite>{sf::Sprite{m_texture.day.getTexture()}, sf::Sprite{m_texture.twilight.getTexture()}};
		for (auto [i, sprite] : std::views::enumerate(sprites)) {
			set_sprite(sprite, cam);
			if (obscuring()) { shifter.render(svc, win, sprite, i, alpha, *flags.temp_shift); }
			if (reverse_obscuring()) { shifter.render(svc, win, sprite, i, revalpha, *flags.temp_shift); }
			if (not_obscuring()) { shifter.render(svc, win, sprite, i, *flags.temp_shift); }
		}
	} else {
		auto sprite = sf::Sprite{m_texture.day.getTexture()};
		auto states = sf::RenderStates{};
		set_sprite(sprite, cam);
		if (obscuring()) {
			if (alpha < 255) { states.blendMode = sf::BlendNone; }
			sprite.setColor({255, 255, 255, alpha});
			win.draw(sprite, states);
			sprite.setColor(sf::Color::White);
		}
		states = {};
		if (reverse_obscuring()) {
			if (revalpha < 255) { states.blendMode = sf::BlendNone; }
			sprite.setColor({255, 255, 255, revalpha});
			win.draw(sprite, states);
			sprite.setColor(sf::Color::White);
		}
		if (not_obscuring()) {
			win.draw(sprite);
			sprite.setColor(sf::Color::White);
		}
	}
}

void Layer::update(automa::ServiceProvider& svc) {
	if (svc.ticker.every_x_ticks(48)) { m_current_frame.modulate(1); }
}

void Layer::render(automa::ServiceProvider& svc, sf::RenderTarget& win, LightShader& shader, Palette& palette, graphics::DayNightShifter& shifter, float fade, sf::Vector2f cam, LayerRenderFlags flags) const {
	if (!debug::is_production()) { return; }
	if (background() != flags.is_bg) { return; }

	if (m_flags.test(LayerFlags::animated) && m_animated_texture) {
		auto sprite = sf::Sprite{m_animated_texture->frames[m_current_frame.get()].getTexture()};
		set_sprite(sprite, cam);
		shader.submit(win, palette, sprite);
	} else {
		if (flags.day_night_shift) {
			auto sprites = std::vector<sf::Sprite>{sf::Sprite{m_texture.day.getTexture()}, sf::Sprite{m_texture.twilight.getTexture()}, sf::Sprite{m_texture.night.getTexture()}};
			for (auto& sprite : sprites) {
				set_sprite(sprite, cam);
				shader.submit(win, palette, sprite);
			}
		} else if (flags.temp_shift) {
			auto const blend = std::clamp(*flags.temp_shift, 0.f, 1.f);

			sf::Sprite twilight{m_texture.twilight.getTexture()};
			set_sprite(twilight, cam);
			shader.submit(win, palette, twilight);

			sf::Sprite day{m_texture.day.getTexture()};
			set_sprite(day, cam);
			day.setColor({255, 255, 255, util::get_uint8_from_normal(blend)});
			shader.submit(win, palette, day);
		} else {
			auto sprite = sf::Sprite{m_texture.day.getTexture()};
			set_sprite(sprite, cam);
			shader.submit(win, palette, sprite);
		}
	}
}

} // namespace fornani::world
