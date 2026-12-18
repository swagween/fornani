
#pragma once

#include <SFML/Graphics.hpp>
#include <fornani/core/Fwd.hpp>
#include <fornani/events/Subscription.hpp>
#include <fornani/graphics/Transition.hpp>
#include <fornani/io/Logger.hpp>
#include <fornani/utils/BitFlags.hpp>
#include <fornani/utils/Cooldown.hpp>
#include <fornani/utils/Polymorphic.hpp>
#include <optional>
#include <string_view>

namespace fornani::gui {
class Console;
}

namespace fornani {

enum class CutsceneFlags : std::uint8_t { complete, started, delete_me, initialized };

class Cutscene : public UniquePolymorphic {
  public:
	Cutscene(automa::ServiceProvider& svc, int id, std::string_view label);

	virtual void update(automa::ServiceProvider& svc, SceneContext& context, world::Map& map, player::Player& player);
	virtual void render(sf::RenderWindow& win, sf::Vector2f cam) {};
	virtual void render_in_middle(sf::RenderWindow& win, sf::Vector2f cam) {};
	virtual void render_on_top(sf::RenderWindow& win, sf::Vector2f cam) {};
	virtual void end(automa::ServiceProvider& svc, player::Player& player);
	[[nodiscard]] auto get_id() const -> int { return id; }
	[[nodiscard]] auto complete() const -> bool { return flags.test(CutsceneFlags::complete); }
	[[nodiscard]] auto delete_me() const -> bool { return flags.test(CutsceneFlags::delete_me); }
	[[nodiscard]] auto get_progress() const -> int { return progress; }

	void set_progress(int const to);

  protected:
	void debug_window();

  protected:
	util::BitFlags<CutsceneFlags> flags{};
	int progress{};
	int total_conversations{};
	int id{};
	struct {
		bool no_player{};
		bool stall_idle{};
		bool hide_weapon{};
		int target_state_on_end{};
	} metadata{};
	struct {
		util::Cooldown beginning{256};
		util::Cooldown pause{64};
		util::Cooldown long_pause{512};
		util::Cooldown progressor{16};
		util::Cooldown end{256};
	} cooldowns{};

	// debug
	bool debug{};

	io::Logger p_logger{"Cutscene"};

	std::shared_ptr<Slot const> p_slot{std::make_shared<Slot const>()};
};

} // namespace fornani
