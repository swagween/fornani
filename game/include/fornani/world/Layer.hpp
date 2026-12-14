
#pragma once

#include <SFML/Graphics.hpp>
#include <djson/json.hpp>

#include <fornani/graphics/LayerTexture.hpp>
#include <fornani/utils/Circuit.hpp>
#include "fornani/io/Logger.hpp"
#include "fornani/world/Grid.hpp"

#include <optional>

namespace fornani {
class LightShader;
class Palette;
} // namespace fornani

namespace fornani::automa {
struct ServiceProvider;
}

namespace fornani::graphics {
class DayNightShifter;
}

namespace fornani::world {

enum class LayerType : std::uint8_t { background, middleground, foreground, reverse_obscuring, obscuring };
enum class LayerCompositeOrder : std::uint8_t { backdrop, background, foreground, reverse_obscuring, obscuring, COUNT };
enum class LayerFlags : std::uint8_t { ignore_lighting, animated };

struct AnimatedLayerTexture {
	std::array<sf::RenderTexture, 6> frames{};
};

struct LayerRenderFlags {
	bool is_bg = false;
	bool day_night_shift = false;
	std::optional<float> temp_shift{};
};

class Layer {
  public:
	friend class Map;
	Layer(std::uint8_t o, sf::Vector2i partition, sf::Vector2<std::uint32_t> dim, dj::Json& source, float spacing, bool has_obscuring, bool has_reverse_obscuring, float parallax = 1.f, bool ignore_lighting = false, bool animated = false)
		: m_render_order(o), collidable(o == partition.x), dimensions(dim), grid(dim, source, spacing), m_parallax{parallax} {
		auto order = static_cast<int>(o);
		if (order < partition.x) { m_type = LayerType::background; }
		if (order == partition.x) { m_type = LayerType::middleground; }
		if (order > partition.x) { m_type = LayerType::foreground; }
		if (order == partition.y - 2 && has_reverse_obscuring) { m_type = LayerType::reverse_obscuring; }
		if (order == partition.y - 1 && has_obscuring) { m_type = LayerType::obscuring; }
		ignore_lighting ? m_flags.set(LayerFlags::ignore_lighting) : m_flags.reset(LayerFlags::ignore_lighting);
		animated ? m_flags.set(LayerFlags::animated) : m_flags.reset(LayerFlags::animated);
		m_composite_order = LayerCompositeOrder::obscuring;
		if (m_type == LayerType::obscuring) { m_composite_order = LayerCompositeOrder::reverse_obscuring; }
		if (m_type == LayerType::middleground || m_type == LayerType::foreground) { m_composite_order = LayerCompositeOrder::foreground; }
		if (m_type == LayerType::background) { m_composite_order = LayerCompositeOrder::background; }
		if (order == 0) { m_composite_order = LayerCompositeOrder::backdrop; }
	}
	void update(automa::ServiceProvider& svc);
	void render(automa::ServiceProvider& svc, sf::RenderTarget& win, graphics::DayNightShifter& shifter, float fade, sf::Vector2f cam, LayerRenderFlags flags = {}) const;
	void render(automa::ServiceProvider& svc, sf::RenderTarget& win, LightShader& shader, Palette& palette, graphics::DayNightShifter& shifter, float fade, sf::Vector2f cam, LayerRenderFlags flags = {}) const;
	[[nodiscard]] auto background() const -> bool { return m_type == LayerType::background; }
	[[nodiscard]] auto foreground() const -> bool { return m_type == LayerType::foreground; }
	[[nodiscard]] auto middleground() const -> bool { return m_type == LayerType::middleground; }
	[[nodiscard]] auto obscuring() const -> bool { return m_type == LayerType::obscuring; }
	[[nodiscard]] auto reverse_obscuring() const -> bool { return m_type == LayerType::reverse_obscuring; }
	[[nodiscard]] auto not_obscuring() const -> bool { return !obscuring() && !reverse_obscuring(); }
	[[nodiscard]] auto get_render_order() const -> std::uint8_t { return m_render_order; }
	[[nodiscard]] auto get_i_render_order() const -> int { return static_cast<int>(m_render_order); }
	[[nodiscard]] auto get_layer_type() const -> LayerType { return m_type; }
	[[nodiscard]] auto get_composite_order() const -> LayerCompositeOrder { return m_composite_order; }
	[[nodiscard]] auto get_s_composite_order() const -> std::size_t { return static_cast<std::size_t>(m_composite_order); }
	[[nodiscard]] auto ignore_lighting() const -> bool { return m_flags.test(LayerFlags::ignore_lighting); }
	[[nodiscard]] auto is_animated() const -> bool { return m_flags.test(LayerFlags::animated); }
	auto get_texture() const -> sf::Texture const&;
	bool collidable{};
	sf::Vector2<std::uint32_t> dimensions{};

	Grid grid;

  private:
	void set_sprite(sf::Sprite& sprite, sf::Vector2f const cam) const;

  private:
	void generate_textures(sf::Texture const& tex, bool day_night_shift, bool temp);
	std::uint8_t m_render_order{};
	LayerType m_type{};
	LayerCompositeOrder m_composite_order{};
	LayerTexture m_texture{};
	std::optional<AnimatedLayerTexture> m_animated_texture{};
	util::Circuit m_current_frame{6};
	float m_parallax;
	util::BitFlags<LayerFlags> m_flags{};

	io::Logger m_logger{"world"};
};

} // namespace fornani::world
