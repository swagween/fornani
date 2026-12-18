#pragma once

#include <SFML/Graphics.hpp>
#include <fornani/core/Fwd.hpp>
#include <fornani/particle/Sparkler.hpp>
#include <fornani/physics/Shape.hpp>
#include <fornani/utils/Flaggable.hpp>
#include <memory>
#include <optional>

namespace fornani::world {

class Map;

enum class FireFlags { no_smoke };

class Fire : public Animatable, public Flaggable<FireFlags> {
  public:
	Fire(automa::ServiceProvider& svc, sf::Vector2f position, int lookup);
	void update(automa::ServiceProvider& svc, player::Player& player, Map& map, std::optional<std::unique_ptr<gui::Console>>& console);
	void render(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam);
	void submit(Renderer& renderer);

  private:
	int size{};
	shape::Shape bounding_box{};
	vfx::Sparkler sparkler;
	sf::Vector2f sprite_offset{};
};

} // namespace fornani::world
