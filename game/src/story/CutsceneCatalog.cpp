
#include "fornani/story/CutsceneCatalog.hpp"
#include <fornani/story/cutscene/AirTravel.hpp>
#include <fornani/story/cutscene/AshtownCall.hpp>
#include <fornani/story/cutscene/BanditConfrontation.hpp>
#include <fornani/story/cutscene/BanditEncounter.hpp>
#include <fornani/story/cutscene/BattleArena.hpp>
#include <fornani/story/cutscene/BitCell.hpp>
#include <fornani/story/cutscene/BrynPostMiaag.hpp>
#include <fornani/story/cutscene/EncounterLynx.hpp>
#include <fornani/story/cutscene/EncounterMastiff.hpp>
#include <fornani/story/cutscene/EncounterMinigus.hpp>
#include <fornani/story/cutscene/FamilyReunion.hpp>
#include <fornani/story/cutscene/FirstwindEscapePod.hpp>
#include <fornani/story/cutscene/HaunchEscape.hpp>
#include <fornani/story/cutscene/HaunchIntro.hpp>
#include <fornani/story/cutscene/HaunchRaid.hpp>
#include <fornani/story/cutscene/LadyNimbusIntro.hpp>
#include <fornani/story/cutscene/Landing.hpp>
#include <fornani/story/cutscene/LothAtWorm.hpp>
#include <fornani/story/cutscene/MainIntro.hpp>
#include <fornani/story/cutscene/MomsGrave.hpp>
#include <fornani/story/cutscene/NightsideStation.hpp>
#include <fornani/story/cutscene/NightsideWall.hpp>
#include <fornani/story/cutscene/PioneerBaseDebrief.hpp>
#include <fornani/story/cutscene/RetrieveLynx.hpp>
#include <fornani/story/cutscene/ReturnToBase.hpp>
#include <fornani/story/cutscene/SpencerReveal.hpp>
#include <fornani/story/cutscene/SwitchBlockPan.hpp>

namespace fornani {

CutsceneCatalog::CutsceneCatalog(automa::ServiceProvider& svc) {}

void CutsceneCatalog::update(automa::ServiceProvider& svc, SceneContext& context, world::Map& map, player::Player& player) {
	std::erase_if(cutscenes, [this](auto const& c) {
		m_register.remove(c->get_id());
		return c->delete_me();
	});
	for (auto& cutscene : cutscenes) { cutscene->update(svc, context, map, player); }
}

void CutsceneCatalog::push_cutscene(automa::ServiceProvider& svc, world::Map& map, player::Player& player, int id, int special_id) {
	if (m_register.contains(id)) {
		NANI_LOG_INFO(m_logger, "Cutscene {} already exists!", id);
		return;
	}
	switch (id) {
	case 1: cutscenes.push_back(std::make_unique<MainIntro>(svc, map, player)); break;
	case 2: cutscenes.push_back(std::make_unique<SwitchBlockPan>(svc, special_id)); break;
	case 101: cutscenes.push_back(std::make_unique<BitCell>(svc)); break;
	case 117: cutscenes.push_back(std::make_unique<EncounterMinigus>(svc)); break;
	case 118: cutscenes.push_back(std::make_unique<FirstwindEscapePod>(svc, map)); break;
	case 227: cutscenes.push_back(std::make_unique<EncounterLynx>(svc)); break;
	case 400: cutscenes.push_back(std::make_unique<HaunchRaid>(svc, map)); break;
	case 401: cutscenes.push_back(std::make_unique<EncounterMastiff>(svc)); break;
	case 601: cutscenes.push_back(std::make_unique<LadyNimbusIntro>(svc)); break;
	case 509: cutscenes.push_back(std::make_unique<BrynPostMiaag>(svc)); break;
	case 300: cutscenes.push_back(std::make_unique<PioneerBaseDebrief>(svc, map, player)); break;
	case 402: cutscenes.push_back(std::make_unique<MomsGrave>(svc)); break;
	case 901: cutscenes.push_back(std::make_unique<NightsideStation>(svc)); break;
	case 903: cutscenes.push_back(std::make_unique<NightsideWall>(svc)); break;
	case 268: cutscenes.push_back(std::make_unique<LothAtWorm>(svc)); break;
	case 900: cutscenes.push_back(std::make_unique<HaunchIntro>(svc)); break;
	case 902: cutscenes.push_back(std::make_unique<HaunchEscape>(svc)); break;
	case 209: cutscenes.push_back(std::make_unique<ReturnToBase>(svc)); break;
	case 1002: cutscenes.push_back(std::make_unique<BanditEncounter>(svc)); break;
	case 1300: cutscenes.push_back(std::make_unique<AshtownCall>(svc)); break;
	case 1301: cutscenes.push_back(std::make_unique<BanditConfrontation>(svc)); break;
	case 1310: cutscenes.push_back(std::make_unique<SpencerReveal>(svc)); break;
	case 407: cutscenes.push_back(std::make_unique<FamilyReunion>(svc)); break;
	case 607: cutscenes.push_back(std::make_unique<RetrieveLynx>(svc, map, player)); break;
	case arena_id_v: cutscenes.push_back(std::make_unique<BattleArena>(svc, map)); break;
	case air_travel_id_v: cutscenes.push_back(std::make_unique<AirTravel>(svc, map)); break;
	case landing_id_v: cutscenes.push_back(std::make_unique<Landing>(svc, map)); break;
	default: NANI_LOG_INFO(m_logger, "You forgot to add cutscene {} to catalog.", id); return;
	}
	m_register.add(id);
	NANI_LOG_INFO(m_logger, "Pushed Cutscene: {}", id);
}

} // namespace fornani
