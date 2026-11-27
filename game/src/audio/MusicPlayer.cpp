
#include <fornani/audio/MusicPlayer.hpp>
#include <fornani/utils/Constants.hpp>
#include <algorithm>
#include <filesystem>

namespace fornani::audio {

using namespace std::chrono_literals;
constexpr auto global_volume_damp_v = 0.45f; // music is just too loud in general

MusicPlayer::MusicPlayer(capo::IEngine& audio_engine, SoundMixer& mixer) : m_jukebox{audio_engine}, m_ringtone{audio_engine}, m_mixer{&mixer}, m_audio_engine{&audio_engine} {
	m_name_from_id.insert({0, "none"});
	m_name_from_id.insert({1, "glitchified"});
	m_name_from_id.insert({2, "bryns_turn"});
	m_filter.hi_target = 80.f;
	m_filter.lo_target = 40.f;
}

void MusicPlayer::quick_play(ResourceFinder const& finder, std::string_view song_name) {
	fade_out(std::chrono::duration<float>{0.1f});
	if (is_off()) { return; }

	auto const path = std::filesystem::path{finder.resource_path() + "/audio/songs/" + song_name.data() + ".xm"};
	m_ringtone.load_media(path);
	m_ringtone.set_gain(get_volume());
	m_ringtone.play(false);
	m_flags.set(MusicPlayerFlags::ringtone_played);
}

void MusicPlayer::load(ResourceFinder const& finder, std::string_view song_name) {
	if (is_off()) {
		NANI_LOG_DEBUG(m_logger, "Tried loading song {}, but player was off!", song_name);
		return;
	}
	if (song_name.empty() || song_name == m_current_song) { return; }

	NANI_LOG_DEBUG(m_logger, "Loading song: {}", song_name);

	m_current_song = song_name;
	auto const base_path = std::filesystem::path{finder.resource_path()} / "audio/songs";

	m_jukebox.load_media(base_path / (std::string{song_name} + ".xm"));

	auto const night_path = base_path / "night" / (std::string{song_name} + "_night.xm");

	m_night_jukebox.reset();
	m_night_mix = 0.f;
	if (std::filesystem::exists(night_path)) {
		m_night_jukebox.emplace(*m_audio_engine);
		m_night_jukebox->load_media(night_path);
	}
	update_gains();
}

void MusicPlayer::load(std::string_view path) {
	if (is_off()) { return; }
	m_jukebox.load_media(std::filesystem::path{path});
}

void MusicPlayer::play_song_by_id(ResourceFinder const& finder, int id) {
	if (!m_name_from_id.contains(id)) { return; }
	m_jukebox.stop();
	if (is_off()) { return; }
	auto path = std::filesystem::path{finder.resource_path() + "/audio/songs/" + m_name_from_id.at(id).data() + ".xm"};
	m_ringtone.load_media(path);
	m_ringtone.play();
	m_ringtone.set_gain(get_volume());
}

void MusicPlayer::play_once() {
	if (is_off()) { return; }

	m_jukebox.play(false);
	if (m_night_jukebox) { m_night_jukebox->play(false); }
}

void MusicPlayer::play_looped() {
	if (is_off()) { return; }

	m_jukebox.play();
	if (m_night_jukebox) { m_night_jukebox->play(); }

	m_ringtone.stop();
}

void MusicPlayer::pause() {
	m_jukebox.pause();
	if (m_night_jukebox) { m_night_jukebox->pause(); }
}

void MusicPlayer::resume() {
	m_jukebox.play();
	if (m_night_jukebox) { m_night_jukebox->play(); }
}

void MusicPlayer::stop() {
	m_jukebox.stop();
	if (m_night_jukebox) { m_night_jukebox->stop(); }
}

void MusicPlayer::update(float const dt) {
	if (!m_jukebox.has_file()) { return; }

	auto const balance = m_balance;
	auto const hi = m_filter.hi_target * balance;
	auto const lo = (juke::sample_rate_v - m_filter.lo_target) * balance;
	auto const hi_cutoff = std::clamp(hi, constants::small_value, juke::sample_rate_v);
	auto const lo_cutoff = std::clamp(juke::sample_rate_v - lo, constants::small_value, juke::sample_rate_v);

	auto apply_filter = [&](juke::Jukebox& jukebox) {
		jukebox.set_cutoff(juke::FilterType::high, hi_cutoff, juke::sample_rate_v);
		jukebox.set_cutoff(juke::FilterType::low, lo_cutoff, juke::sample_rate_v);
	};

	apply_filter(m_jukebox);
	if (m_night_jukebox) { apply_filter(*m_night_jukebox); }

	if (is_finished_playing() && m_flags.test(MusicPlayerFlags::ringtone_played)) {
		m_flags.reset(MusicPlayerFlags::ringtone_played);
		resume();
		fade_in(std::chrono::duration<float>{1.f});
	}
	if (m_fade != m_fade_target) {
		auto const direction = m_fade_target > m_fade ? 1.f : -1.f;
		m_fade = std::clamp(m_fade + direction * m_fade_speed * dt, 0.f, 1.f);
		update_gains();
	}
}

void MusicPlayer::set_night_mix(float value) {
	m_night_mix = m_night_jukebox ? std::clamp(value, 0.f, 1.f) : 0.f;
	update_gains();
}

void MusicPlayer::update_gains() {
	auto const gain = get_volume() * m_fade;

	m_jukebox.set_gain(gain * (m_night_jukebox ? 1.f - m_night_mix : 1.f));

	if (m_night_jukebox) { m_night_jukebox->set_gain(gain * m_night_mix); }
}

void MusicPlayer::fade_out(std::chrono::duration<float> duration) {
	m_fade_target = 0.f;
	m_fade_speed = duration.count() > 0.f ? 1.f / duration.count() : 0.f;

	if (duration.count() <= 0.f) {
		m_fade = 0.f;
		update_gains();
	}
}

void MusicPlayer::fade_in(std::chrono::duration<float> duration) {
	m_fade_target = 1.f;
	m_fade_speed = duration.count() > 0.f ? 1.f / duration.count() : 0.f;

	if (duration.count() <= 0.f) {
		m_fade = 1.f;
		update_gains();
	}
}

void MusicPlayer::turn_off() {
	stop();
	m_state = MusicPlayerState::off;
}

void MusicPlayer::turn_on() { m_state = MusicPlayerState::on; }

void MusicPlayer::adjust_volume(double delta) {
	volume.adjust_base(delta);
	m_jukebox.set_gain(static_cast<float>(m_mixer->mix(volume.get())) * global_volume_damp_v);
}

auto MusicPlayer::get_volume() const -> float { return static_cast<float>(m_mixer->mix(volume.get())) * global_volume_damp_v; }

void MusicPlayer::debug_imgui() {
	if (!ImGui::Begin("Music Player Debug")) {
		ImGui::End();
		return;
	}

	ImGui::SeparatorText("Volume");
	ImGui::Text("Master volume: %.3f", get_volume());
	ImGui::Text("Day gain: %.3f", m_jukebox.get_gain());

	if (m_night_jukebox) { ImGui::Text("Night gain: %.3f", m_night_jukebox->get_gain()); }

	ImGui::SeparatorText("Fade");
	ImGui::Text("Current: %.3f", m_fade);
	ImGui::Text("Target: %.3f", m_fade_target);
	ImGui::Text("Speed: %.3f", m_fade_speed);

	ImGui::ProgressBar(m_fade, ImVec2(-1.f, 0.f));

	if (ImGui::Button("Fade out (2s)")) { fade_out(std::chrono::duration<float>{2.f}); }
	ImGui::SameLine();
	if (ImGui::Button("Fade in (2s)")) { fade_in(std::chrono::duration<float>{2.f}); }

	ImGui::SeparatorText("Night mix");
	ImGui::Text("Night mix: %.3f", m_night_mix);
	ImGui::SliderFloat("Night mix##debug", &m_night_mix, 0.f, 1.f);
	if (ImGui::IsItemDeactivatedAfterEdit()) { update_gains(); }

	ImGui::End();
}

} // namespace fornani::audio
