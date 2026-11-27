
#pragma once
#include <SFML/Graphics.hpp>
#include <string_view>
#include <unordered_map>
#include "fornani/utils/BitFlags.hpp"

#include "fornani/io/Logger.hpp"
#include "fornani/utils/Polymorphic.hpp"

namespace fornani::graphics {
class TextureUpdater;
}

namespace fornani::player {

enum class ApparelType : std::uint8_t { hairstyle, accessory, shirt, pants, END };
enum class ApparelPants : std::uint8_t { standard, red_jeans, chalcedony_skirt, punk_pants, ceremonial_skirt };
enum class ApparelShirt : std::uint8_t { standard, skycorps_tee, chalcedony_shirt, punk_shirt, ceremonial_garb };
enum class ApparelAccessory : std::uint8_t { none };
enum class ApparelHairstyle : std::uint8_t { standard, gas_mask, tiara, punk_hair, pioneer_helmet, ceremonial_headdress, kariba_helmet, scarf };

class Wardrobe {
  public:
	Wardrobe();
	void set_palette(sf::Texture& tex);
	void change_outfit(std::vector<std::pair<sf::Vector2<unsigned int>, sf::Color>> replacement);
	void update(graphics::TextureUpdater& updater);
	void equip(ApparelType type, int variant);
	void unequip(ApparelType type);
	int get_variant(ApparelType type) const;
	std::array<int, static_cast<int>(ApparelType::END)> get();

	[[nodiscard]] auto has_hairstyle(ApparelHairstyle test) const -> bool;
	[[nodiscard]] auto has_accessory(ApparelAccessory test) const -> bool;
	[[nodiscard]] auto has_shirt(ApparelShirt test) const -> bool;
	[[nodiscard]] auto has_pants(ApparelPants test) const -> bool;

  private:
	std::array<int, static_cast<int>(ApparelType::END)> m_outfit{};

	sf::Texture m_palette{};
	io::Logger m_logger{"entities"};
};

} // namespace fornani::player
