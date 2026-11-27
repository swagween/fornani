
#pragma once

#include <SFML/Graphics.hpp>
#include <fornani/core/Fwd.hpp>
#include <fornani/particle/Chain.hpp>

namespace fornani::item {

class Scarf {
  public:
	Scarf(automa::ServiceProvider& svc, sf::Vector2f const position);
	void update(automa::ServiceProvider& svc, world::Map& map, player::Player& player);
	void render(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam);

  private:
	void debug();

  private:
	std::unique_ptr<vfx::Chain> m_chain{};
	int m_constraint_iterations;
	float m_constraint_stiffness;
};

} // namespace fornani::item
