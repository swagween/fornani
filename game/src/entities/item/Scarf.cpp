
#include <fornani/entities/player/Player.hpp>
#include <fornani/service/ServiceProvider.hpp>

namespace fornani::item {

Scarf::Scarf(automa::ServiceProvider& svc, sf::Vector2f const position)
	: m_chain{std::make_unique<vfx::Chain>(svc, "scarf_piece", sf::Vector2i{5, 5}, vfx::SpringParameters{.dampen_factor = 0.98f, .spring_constant = 0.1f, .rest_length = 4.f, .grav = 1.15f, .mass = 1.0f}, position, 2)},
	  m_constraint_iterations{5}, m_constraint_stiffness{0.5f} {}

void Scarf::update(automa::ServiceProvider& svc, world::Map& map, player::Player& player) {
	auto const root_pos = player.get_collider().get_center() + sf::Vector2f{0.f, 6.f};
	m_chain->update(svc, map, player);

	constexpr float rest_length = 4.f;

	for (int i = 0; i < m_constraint_iterations; ++i) {
		for (std::size_t j = 0; j + 1 < m_chain->links.size(); ++j) {
			auto& a = m_chain->links[j];
			auto& b = m_chain->links[j + 1];

			if (j == 0) { a.get_bob() = root_pos; }

			auto const delta = b.get_bob() - a.get_bob();
			auto const distance = delta.length();

			if (distance <= constants::tiny_value) { continue; }

			auto const correction = delta * ((distance - rest_length) / distance * m_constraint_stiffness);

			b.get_bob() -= correction;
		}
	}
	m_chain->set_position(root_pos);
}

void Scarf::render(automa::ServiceProvider& svc, sf::RenderWindow& win, sf::Vector2f cam) {
	m_chain->render(svc, win, cam, false);
	debug();
}

void Scarf::debug() {
	if (ImGui::Begin("Scarf Physics")) {
		ImGui::SeparatorText("Distance Constraints");
		ImGui::SliderFloat("Stiffness", &m_constraint_stiffness, 0.05f, 1.f);
		ImGui::SliderInt("Iterations", &m_constraint_iterations, 1, 12);

		ImGui::SeparatorText("Spring Parameters");

		static float spring_constant = 0.6f;
		static float dampen_factor = 0.97f;

		if (ImGui::SliderFloat("Spring Constant", &spring_constant, 0.01f, 2.f)) { m_chain->set_spring_constant(spring_constant); }

		if (ImGui::SliderFloat("Damping", &dampen_factor, 0.8f, 1.f)) { m_chain->set_dampen(dampen_factor); }
	}
	ImGui::End();
}

} // namespace fornani::item
