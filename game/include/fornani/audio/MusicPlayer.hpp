
#pragma once

#include <fornani/audio/Balance.hpp>
#include <fornani/audio/SoundMixer.hpp>
#include <fornani/audio/Volume.hpp>
#include <fornani/io/Logger.hpp>
#include <fornani/setup/ResourceFinder.hpp>
#include <fornani/utils/BitFlags.hpp>
#include <fornani/utils/Cooldown.hpp>
#include <juke/juke.hpp>
#include <optional>

namespace fornani::audio {

enum class MusicPlayerState : std::uint8_t { on, off };
enum class MusicPlayerFlags : std::uint8_t { ringtone_played };
constexpr auto lo_pass_v = 100.f;
constexpr auto hi_pass_v = 500.f;

class MusicPlayer {
  public:
	friend class Ambience;
	explicit MusicPlayer(capo::IEngine& audio_engine, SoundMixer& mixer);
	void quick_play(ResourceFinder const& finder, std::string_view song_name);
	void load(ResourceFinder const& finder, std::string_view song_name);
	void load(std::string_view path);
	void play_song_by_id(ResourceFinder const& finder, int id);
	void play_once();
	void play_looped();
	void update(float const dt);
	void set_night_mix(float value);
	void update_gains();
	void pause();
	void stop();
	void resume();
	void fade_out(std::chrono::duration<float> duration);
	void fade_in(std::chrono::duration<float> duration);
	void turn_on();
	void turn_off();
	void set_balance(double const to) { m_balance = to; }
	void adjust_volume(double delta);

	[[nodiscard]] auto get_volume() const -> float;
	[[nodiscard]] auto is_on() const -> bool { return m_state == MusicPlayerState::on; }
	[[nodiscard]] auto is_off() const -> bool { return m_state == MusicPlayerState::off; }
	[[nodiscard]] auto is_finished_playing() const -> bool { return !m_ringtone.is_playing(); }

	[[nodiscard]] auto is_playing() const -> bool { return m_jukebox.is_playing(); }
	[[nodiscard]] auto is_stopped() const -> bool { return m_jukebox.is_stopped(); }

	Volume volume{};

	void debug_imgui();

  private:
	void set_gain(float const to) { m_jukebox.set_gain(to); }
	MusicPlayerState m_state{};
	util::BitFlags<MusicPlayerFlags> m_flags{};
	juke::Jukebox m_jukebox;
	std::optional<juke::Jukebox> m_night_jukebox{};
	juke::Jukebox m_ringtone;
	std::string m_current_song{};
	struct {
		float lo{juke::sample_rate_v};
		float hi{0.f};
		float hi_target{};
		float lo_target{};
	} m_filter{};

	float m_balance{};
	float m_night_mix{};
	float m_fade{1.f};
	float m_fade_target{1.f};
	float m_fade_speed{1.f};

	std::unordered_map<int, std::string> m_name_from_id{};

	SoundMixer* m_mixer;
	capo::IEngine* m_audio_engine;

	io::Logger m_logger{"Audio"};
};

} // namespace fornani::audio
