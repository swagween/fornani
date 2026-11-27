
#include "fornani/automa/GameState.hpp"
#include "fornani/service/ServiceProvider.hpp"

namespace fornani::automa {

GameState::GameState(ServiceProvider& svc, player::Player& player) : player(&player), hud(svc, player), p_context{svc} {}

void GameState::tick_update(ServiceProvider& svc, capo::IEngine& engine) {
	svc.music_player.set_night_mix(svc.world_clock.get_transition_multiplier(TimeOfDay::night));
	svc.notifications.update(svc);
	if (p_context.console) {
		p_context.console.value()->update(svc);
		if (p_context.console.value()->exit_requested()) { p_context.console = {}; }
	}
}

} // namespace fornani::automa
