
#include <fornani/story/Quest.hpp>

namespace fornani {

QuestProgression::QuestProgression(std::vector<std::pair<QuestIdentifier, ProgressionState>> status) {
	for (auto& s : status) { progressions.insert({s.first, s.second}); }
}

void QuestProgression::progress(QuestIdentifier const identifier, int const amount, int const source) {
	if (!progressions.contains(identifier)) { progressions.insert({identifier, 0}); }
	if (std::find(m_sources.begin(), m_sources.end(), source) == m_sources.end() || source == -1) {
		progressions.at(identifier) += amount;
		if (source != -1) { m_sources.push_back(source); }
	}
}

void QuestProgression::progress(Subquest const identifier, int const amount, int const source) {
	if (!subquest_progressions.contains(identifier)) { subquest_progressions.insert({identifier, 0}); }
	if (std::find(m_sources.begin(), m_sources.end(), source) == m_sources.end() || source == -1) {
		subquest_progressions.at(identifier) += amount;
		if (source != -1) { m_sources.push_back(source); }
	}
}

void QuestProgression::set_progression(QuestIdentifier const identifier, int const amount, std::vector<int> const sources, QuestRequirementType type) {
	if (!progressions.contains(identifier)) { progressions.insert({identifier, 0}); }
	progressions.at(identifier) = type == QuestRequirementType::strict ? amount : std::max(progressions.at(identifier), amount);
	m_sources = sources;
}

void QuestProgression::set_progression(Subquest const identifier, int const amount, std::vector<int> const sources, QuestRequirementType type) {
	if (!subquest_progressions.contains(identifier)) { subquest_progressions.insert({identifier, 0}); }
	subquest_progressions.at(identifier) = type == QuestRequirementType::strict ? amount : std::max(subquest_progressions.at(identifier), amount);
	m_sources = sources;
}

Quest::Quest(dj::Json const& in) {
	m_title = in["title"].as_string();
	m_tag = in["tag"].as_string();
	m_progression_target = in["target"].as<int>();
	if (in["dialogue"].as_bool()) { m_attributes.set(QuestAttributes::dialogue); }
	for (auto const& objective : in["objectives"].as_array()) { m_objectives.push_back(objective.as_string()); }
	if (in["subquests"].is_array()) {
		m_subquests = std::vector<Subquest>{};
	} else {
		m_subquests.reset();
	}
	if (m_subquests) {
		for (auto const& subquest : in["subquests"].as_array()) { m_subquests->push_back(Subquest{subquest["tag"].as_string(), subquest["id"].as<int>()}); }
	}
}

auto Quest::get_objectives() const -> std::string {
	auto ret = std::string{};
	for (auto const& objective : m_objectives) { ret += objective + "\n"; }
	return ret;
}

QuestRegistry::QuestRegistry(ResourceFinder& finder) {
	auto path = std::filesystem::path{finder.resource_path().data()} / "data" / "quest" / "quests.json";
	auto quest_data_result = dj::Json::from_file(path.string());
	if (!quest_data_result) {
		NANI_LOG_ERROR(m_logger, "Failed to load quest data from path {}.", path.string());
		return;
	}
	m_quest_data = std::move(*quest_data_result);
	auto index = 0;
	for (auto const& entry : m_quest_data.as_array()) {
		m_registry.insert({index, Quest{entry}});
		m_indeces.insert({entry["tag"].as_string(), index});
		++index;
	}
}

auto QuestRegistry::get_json(std::string_view tag) const& -> dj::Json {
	for (auto const& quest : m_quest_data.as_array()) {
		if (quest["tag"].as_string() == tag) { return quest; }
	}
	return m_quest_data[0];
}

QuestTable::QuestTable(QuestRegistry& registry) : m_registry(&registry) {}

void QuestTable::serialize(dj::Json& to_save) {
	to_save["quests"] = dj::Json::empty_array();
	for (auto const& [tag, quest] : m_quests) {
		dj::Json out_quest{};
		out_quest["tag"] = tag;
		for (auto& progression : quest.progressions) {
			dj::Json out_status{};
			out_status.push_back(progression.first);
			out_status.push_back(progression.second);
			out_quest["status"].push_back(out_status);
		}
		for (auto& progression : quest.subquest_progressions) {
			dj::Json out_status{};
			out_status["tag"] = progression.first.tag;
			out_status["id"] = progression.first.id;
			out_status["status"].push_back(progression.second);
			out_quest["subquests"].push_back(out_status);
		}
		to_save["quests"].push_back(out_quest);
	}
}

void QuestTable::serialize_dialogue(dj::Json& to_save) {
	for (auto const& [tag, quest] : m_quests) {
		if (!m_registry->get_quest_metadata(tag).has_attribute(QuestAttributes::dialogue)) { continue; }
		dj::Json out_quest{};
		out_quest["tag"] = tag;
		bool found = false;
		for (auto const& existing : to_save["quests"].as_array()) {
			if (existing["tag"].as_string() == tag) {
				// overwrite existing
				// don't need to do anything here, as if the quest exists, the dialogue has been serialized already
				// note, I'll have to change this if I want to use this function for anything but boss dialogue
				found = true;
			}
		}
		if (!found) {
			// create new
			for (auto& progression : quest.progressions) {
				dj::Json out_status{};
				out_status.push_back(progression.first);
				out_status.push_back(progression.second);
				out_quest["status"].push_back(out_status);
			}
			for (auto& progression : quest.subquest_progressions) {
				dj::Json out_status{};
				out_status["tag"] = progression.first.tag;
				out_status["id"] = progression.first.id;
				out_status["status"].push_back(progression.second);
				out_quest["subquests"].push_back(out_status);
			}
			to_save["quests"].push_back(out_quest);
		}
	}
}

/*{
	  "status": [[18, 0]],
	  "subquests": [
		{
		  "id": 420,
		  "status": [1],
		  "tag": "bryn"
		}
	  ],
	  "tag": "npc_dialogue"
	}*/
void QuestTable::unserialize(dj::Json const& from_save) {
	m_quests.clear();
	for (auto const& in_quest : from_save["quests"].as_array()) {
		auto status = std::vector<std::pair<int, ProgressionState>>{};
		for (auto const& s : in_quest["status"].as_array()) { status.push_back({s[0].as<int>(), s[1].as<int>()}); }
		if (in_quest["subquests"].is_array()) {
			for (auto const& subquest : in_quest["subquests"].as_array()) { set_quest_progression(in_quest["tag"].as_string(), Subquest{subquest["tag"].as_string(), subquest["id"].as<int>()}, subquest["status"][0].as<int>(), {}); }
		}
		m_quests.insert({in_quest["tag"].as_string(), QuestProgression{status}});
	}
}

void QuestTable::start_quest(std::string_view tag, std::vector<std::pair<QuestIdentifier, ProgressionState>> const identifiers) { m_quests.insert({tag.data(), QuestProgression{identifiers}}); }

void QuestTable::progress_quest(std::string_view tag, int const amount, int const source, QuestIdentifier const identifier) {
	if (!m_quests.contains(tag.data())) { start_quest(tag, {{identifier, 0}}); }
	m_quests.at(tag.data()).progress(identifier, amount, source);
	NANI_LOG_DEBUG(m_logger, "Progressed quest {} by {} from source {}", tag, amount, source);
}

void QuestTable::progress_quest(std::string_view tag, Subquest const subquest, int const amount, int const source, QuestIdentifier const identifier) {
	if (!m_quests.contains(tag.data())) { start_quest(tag, {{identifier, 0}}); }
	m_quests.at(tag.data()).progress(subquest, amount, source);
}

void QuestTable::set_quest_progression(std::string_view tag, int const amount, QuestRequirementType type) { set_quest_progression(tag, 0, amount, {}, type); }

void QuestTable::set_quest_progression(std::string_view tag, QuestIdentifier const identifier, int const amount, std::vector<int> sources, QuestRequirementType type) {
	if (!m_quests.contains(tag.data())) { start_quest(tag, {{identifier, 0}}); }
	m_quests.at(tag.data()).set_progression(identifier, amount, sources, type);
}

void QuestTable::set_quest_progression(std::string_view tag, Subquest const subquest, int const amount, std::vector<int> const sources, QuestIdentifier const identifier) {
	if (!m_quests.contains(tag.data())) { start_quest(tag, {{identifier, amount}}); }
	m_quests.at(tag.data()).set_progression(subquest, amount, sources);
	for (auto const& src : sources) {
		NANI_LOG_DEBUG(m_logger, "Set progression of quest {} to {} from source {}", tag, amount, src);
		NANI_LOG_DEBUG(m_logger, " - Subquest info: tag: {}, id: {}", subquest.tag, subquest.id);
	}
}

auto QuestTable::print_progressions(std::string_view tag, std::string_view identifier) const -> std::string {
	if (!m_quests.contains(tag.data())) { return "<null>"; }
	auto ret = std::string{};
	for (auto const& p : m_quests.at(tag.data()).progressions) {
		std::string next = tag.data();
		auto id = identifier.empty() ? std::to_string(p.first) : identifier.data();
		ret += next + ": " + id + " - " + std::to_string(p.second) + "\n";
	}
	for (auto const& p : m_quests.at(tag.data()).subquest_progressions) {
		std::string next = tag.data();
		auto label = identifier.empty() ? p.first.tag.data() : identifier.data();
		auto id = identifier.empty() ? std::to_string(p.first.id) : identifier.data();
		ret += label + next + ": " + id + " - " + std::to_string(p.second) + "\n";
	}
	return ret;
}

auto QuestTable::readout(std::string_view tag, std::string_view identifier) const -> std::string {
	std::string current_objective = "<no data>";
	if (!m_quests.contains(std::string{tag})) { return current_objective; }
	for (auto const& objective : m_registry->get_json(tag)["objectives"].as_array()) {
		if (objective["index"].as<int>() == get_quest_progression(tag)) { return objective["readout"].as_string(); }
		if (objective["index_range"]) {
			auto const l = objective["index_range"][0].as<int>();
			auto const r = objective["index_range"][1].as<int>();
			if (get_quest_progression(tag) >= l && get_quest_progression(tag) <= r) { current_objective = objective["readout"].as_string(); }
		}
	}
	return current_objective;
}

auto QuestTable::are_contingencies_met(QuestContingencySet const& set) const -> bool {
	for (auto const& contingency : set.contingencies) {
		if (contingency.strict) {
			if (contingency.subquest) {
				if (get_quest_progression(contingency.tag, *contingency.subquest) != contingency.requirement) { return false; }
			} else {
				if (get_quest_progression(contingency.tag) != contingency.requirement) { return false; }
			}
		} else {
			if (contingency.subquest) {
				if (get_quest_progression(contingency.tag, *contingency.subquest) < contingency.requirement) { return false; }
			} else {
				if (get_quest_progression(contingency.tag) < contingency.requirement) { return false; }
			}
		}
	}
	return true;
}

auto QuestTable::is_quest_complete(std::string_view tag) const -> bool { return get_quest_progression(tag) >= m_registry->get_json(tag)["target"].as<int>(); }

QuestContingency::QuestContingency(dj::Json const& in) {
	tag = in["tag"].as_string();
	requirement = in["requirement"].as<int>();
	strict = in["strict"].as_bool();
	if (in["subquest"]) { subquest.emplace(in["subquest"]["tag"].as_string(), in["subquest"]["id"].as<int>()); }
}

void QuestContingency::serialize(dj::Json& out) const {
	auto entry = dj::Json{};
	entry["tag"] = tag;
	entry["requirement"] = requirement;
	entry["strict"] = strict;
	if (subquest) {
		entry["subquest"]["tag"] = subquest->tag;
		entry["subquest"]["id"] = subquest->id;
	}
	out.push_back(entry);
}

QuestContingencySet::QuestContingencySet(std::vector<QuestContingency> const& cont) { contingencies = cont; }

QuestContingencySet::QuestContingencySet(dj::Json const& in) {
	for (auto const& contingency : in.as_array()) { contingencies.push_back(QuestContingency(contingency)); }
}

void QuestContingencySet::serialize(dj::Json& out) const {
	for (auto& contingency : contingencies) { contingency.serialize(out); }
}

void QuestContingencySet::add(QuestContingency cont) { contingencies.push_back(cont); }

} // namespace fornani
