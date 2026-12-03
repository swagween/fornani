
#pragma once

#include <SFML/Graphics.hpp>
#include <fornani/utils/BitFlags.hpp>

namespace pi {

enum class EditorContextFlags : std::uint8_t { new_room };

struct EditorContext {
	fornani::util::BitFlags<EditorContextFlags> flags{};
	sf::Vector2i metagrid_position{};
	sf::Vector2f camera{};
};

} // namespace pi
