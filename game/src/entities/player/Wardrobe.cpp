
#include <fornani/entities/player/Wardrobe.hpp>
#include <fornani/graphics/TextureUpdater.hpp>

namespace fornani::player {

Wardrobe::Wardrobe() = default;

void Wardrobe::set_palette(sf::Texture& tex) { m_palette = tex; }

void Wardrobe::change_outfit(std::vector<std::pair<sf::Vector2<unsigned int>, sf::Color>> replacement) {
	sf::Image image = m_palette.copyToImage();
	for (auto& pixel : replacement) { image.setPixel(pixel.first, pixel.second); }
	if (!m_palette.loadFromImage(image)) { NANI_LOG_WARN(m_logger, "Outfit palette could not be loaded."); }
}

void Wardrobe::update(graphics::TextureUpdater& updater) {
	sf::Image image = m_palette.copyToImage();

	auto set = [&](sf::Vector2u position, sf::Color color) { image.setPixel(position, color); };

	switch (static_cast<ApparelPants>(get_variant(ApparelType::pants))) {
	case ApparelPants::standard:
		set({2, 0}, {76, 176, 199});
		set({3, 0}, {55, 151, 174});
		break;
	case ApparelPants::red_jeans:
		set({2, 0}, {215, 0, 75});
		set({3, 0}, {160, 18, 63});
		break;
	case ApparelPants::chalcedony_skirt:
		set({2, 0}, {229, 234, 160});
		set({3, 0}, {196, 213, 119});
		break;
	case ApparelPants::punk_pants:
	case ApparelPants::ceremonial_skirt:
		set({2, 0}, {33, 34, 30});
		set({3, 0}, {20, 19, 16});
		break;
	}

	switch (static_cast<ApparelHairstyle>(get_variant(ApparelType::hairstyle))) {
	case ApparelHairstyle::standard:
		set({0, 1}, sf::Color::White);
		set({2, 1}, {156, 142, 212});
		break;
	case ApparelHairstyle::punk_hair:
		set({0, 1}, {131, 52, 227});
		set({2, 1}, {118, 114, 249});
		break;
	default: break;
	}

	switch (static_cast<ApparelShirt>(get_variant(ApparelType::shirt))) {
	case ApparelShirt::standard: set({3, 2}, {24, 34, 66}); break;
	case ApparelShirt::chalcedony_shirt: set({3, 2}, {132, 113, 250}); break;
	case ApparelShirt::punk_shirt: set({3, 2}, {194, 217, 211}); break;
	case ApparelShirt::ceremonial_garb:
		set({3, 2}, {33, 34, 30});
		set({3, 0}, {20, 19, 16});
		break;
	default: break;
	}

	if (!m_palette.loadFromImage(image)) { NANI_LOG_WARN(m_logger, "Outfit palette could not be loaded."); }

	updater.switch_to_palette(m_palette);
}

void Wardrobe::equip(ApparelType type, int variant) {
	auto const index = static_cast<std::size_t>(type);
	if (index >= m_outfit.size()) { return; }
	m_outfit[index] = variant;
}

void Wardrobe::unequip(ApparelType type) { equip(type, 0); }

int Wardrobe::get_variant(ApparelType type) const {
	auto const index = static_cast<std::size_t>(type);
	if (index >= m_outfit.size()) { return 0; }
	return m_outfit[index];
}

std::array<int, static_cast<int>(ApparelType::END)> Wardrobe::get() { return m_outfit; }

auto Wardrobe::has_hairstyle(ApparelHairstyle test) const -> bool { return get_variant(ApparelType::hairstyle) == static_cast<int>(test); }

auto Wardrobe::has_accessory(ApparelAccessory test) const -> bool { return get_variant(ApparelType::accessory) == static_cast<int>(test); }

auto Wardrobe::has_shirt(ApparelShirt test) const -> bool { return get_variant(ApparelType::shirt) == static_cast<int>(test); }

auto Wardrobe::has_pants(ApparelPants test) const -> bool { return get_variant(ApparelType::pants) == static_cast<int>(test); }

} // namespace fornani::player
