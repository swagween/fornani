
#include <fornani/shader/LightShader.hpp>
#include <fornani/utils/Constants.hpp>
#include <fornani/world/CompositeLayer.hpp>

namespace fornani::world {

CompositeLayer::CompositeLayer(sf::Vector2u const dim) { texture.clear(); }

void CompositeLayer::clear() { texture.clear(sf::Color::Transparent); }

void CompositeLayer::create(sf::Vector2u dimensions, bool has_border) {
	auto constexpr padding = 1024u;
	bordered = has_border;
	if (has_border) { dimensions += sf::Vector2u{padding * 2, padding * 2}; }

	texture.resize(dimensions);
	texture.setSmooth(false);

	if (has_border) {
		auto view = texture.getDefaultView();
		view.move({-static_cast<float>(padding), -static_cast<float>(padding)});
		texture.setView(view);
	}
}

} // namespace fornani::world
