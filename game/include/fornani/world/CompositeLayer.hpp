
#pragma once

#include <SFML/Graphics.hpp>
#include <fornani/core/Fwd.hpp>
#include <fornani/world/Layer.hpp>

namespace fornani::world {

class CompositeLayer {
  public:
	explicit CompositeLayer(sf::Vector2u const dim);

	void clear();
	void create(sf::Vector2u dimensions, bool has_border);

  public:
	sf::RenderTexture texture;
	bool bordered{};
};

} // namespace fornani::world
