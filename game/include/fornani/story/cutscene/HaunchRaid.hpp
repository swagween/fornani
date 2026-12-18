
#pragma once

#include <fornani/entity/NPC.hpp>
#include <fornani/graphics/Animatable.hpp>
#include <fornani/story/Cutscene.hpp>
#include <fornani/utils/RectPath.hpp>

namespace fornani {

enum class HaunchRaidFlags : std::uint8_t { done, over };

class HaunchRaid final : public Cutscene {
  public:
	explicit HaunchRaid(automa::ServiceProvider& svc, world::Map& map);
	void update(automa::ServiceProvider& svc, SceneContext& context, world::Map& map, player::Player& player) override;
	void render_in_middle(sf::RenderWindow& win, sf::Vector2f cam) override;

  private:
	util::Cooldown m_intro;
	util::Cooldown m_outro;
	util::Cooldown m_hulmet_spawn_delay;
	util::FloatCounter m_truck_shake;
	float m_truck_y_offset{};

	// cinematic elements
	Animatable m_army_truck_body;
	Animatable m_army_truck_undercarriage;
	sf::Vector2f m_exhaust_socket{};
	sf::Vector2f m_camera_target{};
	util::RectPath m_truck_path;

	util::BitFlags<HaunchRaidFlags> m_flags{};

	NPC* haunch;
	NPC* jimmy;
	NPC* mak;
	NPC* noble;
	NPC* wames;
	NPC* sylvio;
};

} // namespace fornani
