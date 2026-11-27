
#pragma once

#include <SFML/System/Vector2.hpp>
#include <fornani/utils/Cooldown.hpp>

namespace fornani {

struct ShakeParameters {
	float energy{2.f};
	int frequency{8};
	int lifetime{800};
};

class Shaker {
  public:
	Shaker(ShakeParameters params);
	void tick(sf::Vector2f& point);
	void tick_static(sf::Vector2f& point);
	void set_point(sf::Vector2f point) { m_point = point; }
	void shake();
	void sustain();

	[[nodiscard]] auto get_point() const -> sf::Vector2f { return m_point; }

  private:
	ShakeParameters m_params;
	float m_energy;
	util::Cooldown m_phase;
	util::Cooldown m_lifetime;
	sf::Vector2f m_point{};
	sf::Vector2f m_offset{};
};

} // namespace fornani
