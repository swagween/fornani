
#include "fornani/physics/Collider.hpp"
#include <fornani/core/Debug.hpp>
#include <cmath>
#include "fornani/service/ServiceProvider.hpp"
#include "fornani/utils/Math.hpp"
#include "fornani/world/Map.hpp"

namespace fornani::shape {

constexpr auto slidebox_height_v = 10.f;
constexpr auto headbox_height_v = 6.f;
constexpr auto jumpbox_offset_v = 0.f;

Collider::Collider() : ICollider{{default_dim, default_dim}}, m_ricochet{20} {
	dimensions = sf::Vector2f{default_dim, default_dim};
	headbox.set_dimensions(sf::Vector2f(dimensions.x, headbox_height_v));
	jumpbox.set_dimensions(sf::Vector2f(dimensions.x, default_jumpbox_height));
	slidebox.set_dimensions(sf::Vector2f(dimensions.x + 2.f, slidebox_height_v));
	hurtbox.set_dimensions(sf::Vector2f(dimensions.x - 8.f, dimensions.y - 8.f));
	sync_components();
}

Collider::Collider(sf::Vector2f dim, sf::Vector2f hbx_offset) : ICollider{dim}, dimensions(dim), hurtbox_offset(hbx_offset), m_ricochet{20} {
	bounding_box.set_dimensions(dim);
	headbox.set_dimensions(sf::Vector2f(dim.x, headbox_height_v));
	jumpbox.set_dimensions(sf::Vector2f(dim.x + jumpbox_offset_v * 2.f, default_jumpbox_height));
	slidebox.set_dimensions(sf::Vector2f(dim.x + 2.f, slidebox_height_v));
	hurtbox.set_dimensions(sf::Vector2f(dim.x - 8.f, dim.y - 8.f + hurtbox_offset.y));
	sync_components();
}

void Collider::sync_components() {
	bounding_box.set_position(physics.position);
	bounding_box.set_dimensions(dimensions);
	wallslider.set_dimensions({dimensions.x + 2.f * wallslide_pad, dimensions.y * wallslide_buffer});

	vertical.set_dimensions({1.f, dimensions.y - 2.f * depth_buffer});
	horizontal.set_dimensions({dimensions.x - 2.f * depth_buffer, 1.f});

	auto eb = 0.f;
	if (has_attribute(ColliderAttributes::soft_horizontal)) { eb = 1.f; }
	predictive_vertical.set_dimensions({dimensions.x - 2.f * vertical_detector_buffer, dimensions.y + 2.f * vertical_detector_buffer});
	predictive_horizontal.set_dimensions({dimensions.x + 2.f * horizontal_detector_buffer, dimensions.y - 3.f * (horizontal_detector_buffer + eb)});
	predictive_combined.set_dimensions(dimensions - sf::Vector2f{0.f, eb});

	wallslider.set_position(sf::Vector2f{physics.position.x - wallslide_pad, physics.position.y + 2.f});
	if (walljumper) { walljumper->set_position(physics.position + (dimensions * 0.5f) - (walljumper->get_dimensions() * 0.5f)); }
	predictive_vertical.set_position(sf::Vector2f{physics.position.x + vertical_detector_buffer, physics.position.y - vertical_detector_buffer + physics.apparent_velocity().y});
	predictive_horizontal.set_position(sf::Vector2f{physics.position.x - horizontal_detector_buffer + physics.apparent_velocity().x, physics.position.y + horizontal_detector_buffer});
	predictive_combined.set_position(sf::Vector2f{physics.position.x + physics.apparent_velocity().x, physics.position.y + physics.apparent_velocity().y});
	headbox.set_position(sf::Vector2f{physics.position.x, physics.position.y - headbox_height_v});
	jumpbox.set_position(sf::Vector2f{physics.position.x - jumpbox_offset_v, physics.position.y + dimensions.y});
	slidebox.set_position(sf::Vector2f{physics.position.x - 1.f, physics.position.y + dimensions.y - 2.f});
	hurtbox.set_position(sf::Vector2f(physics.position.x + (dimensions.x * 0.5f) - (hurtbox.get_dimensions().x * 0.5f), physics.position.y + (dimensions.y * 0.5f) - (hurtbox.get_dimensions().y * 0.5f) - (hurtbox_offset.y * 0.5f)));
	vertical.set_position(sf::Vector2f{physics.position.x + dimensions.x * 0.5f - 0.5f, physics.position.y + depth_buffer});
	horizontal.set_position(sf::Vector2f{physics.position.x + depth_buffer, physics.position.y + dimensions.y * 0.5f - 0.5f});

	draw_hurtbox.setFillColor(sf::Color::Transparent);
	draw_hurtbox.setOutlineColor(sf::Color::Magenta);
	draw_hurtbox.setOutlineThickness(-1);
	draw_hurtbox.setSize(hurtbox.get_dimensions());
	draw_hurtbox.setPosition(hurtbox.get_position());
}

void Collider::handle_map_collision(world::Tile const& tile) {

	if (collision_depths) {
		if (collision_depths.value().crushed()) { return; }
	}

	flags.collision = {};
	auto const& cell = tile.bounding_box;

	// tile flags
	bool const is_ground_ramp = tile.is_ground_ramp();
	bool const is_ceiling_ramp = tile.is_ceiling_ramp();
	bool const is_plat = tile.is_platform() && (world::is_above_platform(tile, jumpbox.get_position().y) || physics.acceleration.y < 0.0f);
	bool const is_spike = tile.is_spike();
	bool const is_ramp = tile.is_ramp();

	// special tile types
	if (is_plat) { return; }
	if (is_spike) { return; }

	// store all four mtvs
	mtvs.combined = predictive_combined.get_MTV(predictive_combined, cell);
	mtvs.vertical = predictive_vertical.get_MTV(predictive_vertical, cell);
	mtvs.horizontal = predictive_horizontal.get_MTV(predictive_horizontal, cell);
	mtvs.actual = bounding_box.get_MTV(bounding_box, cell);
	mtv_snapshot.vertical.x = std::max(std::abs(mtv_snapshot.vertical.x), std::abs(mtvs.vertical.x));
	mtv_snapshot.vertical.y = std::max(std::abs(mtv_snapshot.vertical.y), std::abs(mtvs.vertical.y));
	mtv_snapshot.horizontal.x = std::max(mtv_snapshot.horizontal.x, mtvs.horizontal.x);
	mtv_snapshot.horizontal.y = std::max(mtv_snapshot.horizontal.y, mtvs.horizontal.y);
	mtv_snapshot.combined.x = std::max(mtv_snapshot.combined.x, mtvs.combined.x);
	mtv_snapshot.combined.y = std::max(mtv_snapshot.combined.y, mtvs.combined.y);
	mtv_snapshot.actual.x = std::max(std::abs(mtv_snapshot.actual.x), std::abs(mtvs.actual.x));
	mtv_snapshot.actual.y = std::max(std::abs(mtv_snapshot.actual.y), std::abs(mtvs.actual.y));

	// let's first settle all actual block collisions
	auto const water_flag = physics.apparent_velocity().y > -0.001f || is_swimming();
	auto is_on_ramp = slidebox.SAT(cell) && !flags.state.test(State::on_flat_surface) && !flags.movement.test(Movement::jumping) && water_flag && bottom() >= cell.top() - 1.f && tile.is_ground_ramp();
	auto const skip_the_corner = tile.ramp_adjacent();
	if (!is_ramp) {
		if (collision_depths) {
			collision_depths.value().calculate(*this, cell);
			if (collision_depths->crushed()) { set_flag(ColliderFlags::crushed); }
		}
		bool vert{};
		if (mtvs.vertical.lengthSquared() > constants::tiny_value) {
			mtvs.vertical.y < 0.f ? flags.collision.set(Collision::has_bottom_collision) : flags.collision.set(Collision::has_top_collision);
			if (flags.collision.test(Collision::has_bottom_collision) && physics.apparent_velocity().y > vert_threshold) {
				flags.state.set(State::just_landed);
				flags.animation.set(Animation::just_landed);
				set_flag(shape::ColliderFlags::landed);
			}
			flags.external_state.set(ExternalState::world_collision);
			flags.external_state.set(ExternalState::vert_world_collision);
			if (physics.apparent_velocity().y < 0.f && predictive_vertical.top() < cell.top()) {
			} else {
				correct_y(mtvs.vertical);
			}
			vert = true;
		}
		if (mtvs.actual.y > constants::tiny_value) {
			correct_y(mtvs.actual);
			sync_components();
		}
		if (mtvs.combined.y > constants::tiny_value) {
			correct_y(mtvs.combined);
			sync_components();
		}
		if (predictive_horizontal.SAT(cell) && !skip_the_corner && !vert) {
			mtvs.horizontal.x > 0.f ? flags.collision.set(Collision::has_left_collision) : flags.collision.set(Collision::has_right_collision);
			flags.dash.set(Dash::dash_cancel_collision);
			flags.external_state.set(ExternalState::world_collision);
			flags.external_state.set(ExternalState::horiz_world_collision);
			flags.external_state.reset(ExternalState::vert_world_collision);
			correct_x(mtvs.horizontal);
		}
		if (predictive_combined.SAT(cell) && !skip_the_corner) {
			flags.collision.set(Collision::any_collision);
			flags.dash.set(Dash::dash_cancel_collision);
			flags.external_state.set(ExternalState::world_collision);
			correct_corner(mtvs.combined);
		}
		if (flags.external_state.test(ExternalState::vert_world_collision)) { flags.external_state.reset(ExternalState::horiz_world_collision); }
	}
	// don't fix ramp position unless we're only colliding with ramps
	// now let's settle ramp collisions. remember, the collider has already been resolved from any previous cell collision
	tile.debug_flag = false;
	if (is_ramp) {
		flags.external_state.set(ExternalState::tile_debug_flag);
		// ground ramp
		// only handle ramp collisions if the bounding_box is colliding with it
		if (bounding_box.SAT(cell)) {
			flags.state.set(State::tickwise_ramp_collision);
			if (is_ground_ramp) {
				flags.external_state.set(ExternalState::on_ramp);
				physics.position.y -= std::abs(mtvs.actual.y);
				//  still zero this because of gravity
				if (!flags.movement.test(Movement::jumping) && bounding_box.bottom() <= cell.bottom()) {
					if (physics.apparent_velocity().y > vert_threshold) {
						flags.state.set(State::just_landed);
						flags.animation.set(Animation::just_landed);
						set_flag(shape::ColliderFlags::landed);
					}
					physics.zero_y();
				}
			}
			if (is_ceiling_ramp) {
				tile.debug_flag = true;
				physics.position.y += std::abs(mtvs.combined.y) * 4.f;
				if (physics.apparent_velocity().y < 0.f) { physics.zero_y(); }
				flags.external_state.set(ExternalState::ceiling_ramp_hit);
				physics.acceleration.x *= 0.9f;
			}
			// cancel dash
			flags.dash.set(Dash::dash_cancel_collision);
			flags.external_state.set(ExternalState::world_collision);
		}
		// collider is on a ramp
		if (is_on_ramp) {
			flags.external_state.set(ExternalState::on_ramp);
			acceleration_multiplier = cell.get_radial_factor();
			auto to_the_right = physics.position.x + dimensions.x > cell.get_position().x + constants::f_cell_size;
			auto positive_input = to_the_right ? cell.get_height_at(physics.position.x + dimensions.x - cell.get_position().x) : cell.get_height_at(physics.position.x + dimensions.x - cell.get_position().x);
			if (tile.is_negative_ramp()) { maximum_ramp_height = std::max(maximum_ramp_height, cell.get_height_at(physics.position.x - cell.get_position().x)); }
			if (tile.is_positive_ramp()) { maximum_ramp_height = std::max(maximum_ramp_height, positive_input); }
			if (!is_swimming() && flags.external_state.test(ExternalState::grounded)) {
				physics.position.y = cell.get_position().y + cell.get_dimensions().y - maximum_ramp_height - dimensions.y;
				set_flag(ColliderFlags::on_ramp);
			} else if (jumpbox.SAT(cell)) {
				physics.velocity.y += -0.01f;
			}
			if ((physics.apparent_velocity().x >= 0.f && tile.is_negative_ramp()) || (physics.apparent_velocity().x <= 0.f && tile.is_positive_ramp())) { flags.external_state.set(ExternalState::downhill); }
		} else if (flags.state.test(State::on_flat_surface)) {
			flags.external_state.reset(ExternalState::downhill);
		}
	}
	if (!is_ramp && jumpbox.SAT(cell) && !tile.covered()) { flags.state.set(State::on_flat_surface); }
	if (!is_ramp && wallslider.overlaps(cell)) { wallslider.vertices.at(0).x > cell.vertices.at(0).x ? flags.state.set(State::left_wallslide_collision) : flags.state.set(State::right_wallslide_collision); }
	if (walljumper && !is_ramp) {
		if (walljumper->left.overlaps(cell)) { set_flag(ColliderFlags::left_walljump); }
		if (walljumper->right.overlaps(cell)) { set_flag(ColliderFlags::right_walljump); }
	}

	// long-winded, but I want to reserve SAT for colliders that actually need it
	if (flags.general.test(General::complex)) {
		if (jumpbox.SAT(cell)) {
			flags.external_state.reset(ExternalState::ceiling_ramp_hit);
			flags.state.set(State::grounded);
			flags.state.set(State::world_grounded);
			flags.external_state.set(ExternalState::world_grounded);
			flags.state.set(State::is_any_jump_collision);
			flags.external_state.set(ExternalState::grounded);
			set_flag(ColliderFlags::on_ice, tile.get_material() == world::TileMaterial::ice);
		} else {
			flags.state.reset(State::grounded);
			flags.state.reset(State::world_grounded);
		}
		if (slidebox.SAT(cell)) { flags.external_state.set(ExternalState::slide_grounded); }
	} else {
		if (jumpbox.overlaps(cell)) {
			flags.external_state.reset(ExternalState::ceiling_ramp_hit);
			flags.state.set(State::grounded);
			flags.state.set(State::world_grounded);
			flags.external_state.set(ExternalState::world_grounded);
			flags.state.set(State::is_any_jump_collision);
			flags.external_state.set(ExternalState::grounded);
			set_flag(ColliderFlags::on_ice, tile.get_material() == world::TileMaterial::ice);
		} else {
			flags.state.reset(State::grounded);
			flags.state.reset(State::world_grounded);
		}
	}
	flags.movement.reset(Movement::dashing);
	sync_components();
	auto const rightc = flags.state.test(State::right_wallslide_collision) && m_direction.right();
	auto const leftc = flags.state.test(State::left_wallslide_collision) && m_direction.left();
	if (rightc || leftc) {
		flags.external_state.set(ExternalState::roll_collision);
		if (!grounded()) { set_flag(ColliderFlags::on_ice, false); }
	}
}

void Collider::detect_map_collision(world::Map& map) {
	if (has_attribute(ColliderAttributes::no_map_collision)) { return; }
	flags.external_state.reset(ExternalState::on_ramp);
	flags.external_state.reset(ExternalState::downhill);
	flags.external_state.reset(ExternalState::tile_debug_flag);
	flags.state.reset(State::tickwise_ramp_collision);
	set_flag(ColliderFlags::on_ramp, false);

	auto& grid = map.get_middleground()->grid;
	auto tt = p_vicinity.vertices.at(0);
	tt.y = std::max(tt.y, constants::small_value);
	auto top = map.get_index_at_position(p_vicinity.vertices.at(0));
	auto bt = p_vicinity.vertices.at(3);
	bt.y = std::clamp(bt.y, constants::small_value, bt.y);
	auto bottom = map.get_index_at_position(p_vicinity.vertices.at(3));
	auto right = map.get_index_at_position(p_vicinity.vertices.at(1)) - top;
	for (auto i{top}; i <= bottom; i += static_cast<std::size_t>(map.dimensions.x)) {
		auto left{0};
		for (auto j{left}; j <= right; ++j) {
			auto index = i + j;
			if (index >= grid.cells.size() || index < 0) { continue; }
			auto& cell = grid.get_cell(static_cast<int>(index));
			if (!cell.is_collidable()) { continue; }
			if (cell.get_material() == world::TileMaterial::ice && !map.is_frozen()) { continue; }
			// if (has_flag_set(ColliderFlags::on_ramp) && !cell.is_ramp()) { continue; }
			if (cell.ramp_adjacent() && cell.covered()) { continue; }
			cell.collision_check = true;
			handle_map_collision(cell);
		}
	}
	maximum_ramp_height = 0.f;
	flags.state.reset(State::on_flat_surface);
	reset_ground_flags();
}

void Collider::correct_x(sf::Vector2f mtv, bool has_velocity) {
	if (has_attribute(ColliderAttributes::custom_resolution)) { return; }
	auto xdist = predictive_horizontal.get_position().x + horizontal_detector_buffer - physics.position.x;
	auto correction = xdist + mtv.x;
	physics.position.x += correction;
	if (!has_velocity) { physics.zero_x(); }
}

void Collider::correct_y(sf::Vector2f mtv, bool ricochet) {
	if (has_attribute(ColliderAttributes::custom_resolution)) { return; }
	// for large mtv values, overcorrect to prevent clipping
	auto const limit = 20.f;
	if (std::abs(mtv.y) > limit) { set_flag(ColliderFlags::crushed); }
	auto ydist = predictive_vertical.get_position().y + vertical_detector_buffer - physics.position.y;
	auto correction = ydist + mtv.y;
	physics.position.y += correction;
	ricochet ? physics.ricochet_vertically() : physics.zero_y();
	if (ricochet) { m_ricochet.start(); }
}

void Collider::correct_x_y(sf::Vector2f mtv) {
	if (has_attribute(ColliderAttributes::custom_resolution)) { return; }
	auto xdist = predictive_combined.get_position().x - physics.position.x;
	auto correction = xdist + mtv.x;
	physics.position.x += correction;
	physics.zero_x();
	auto ydist = predictive_combined.get_position().y - physics.position.y;
	correction = ydist + mtv.y;
	physics.position.y += correction;
	physics.zero_y();
}

void Collider::correct_corner(sf::Vector2f mtv) {
	if (has_attribute(ColliderAttributes::custom_resolution)) { return; }
	if (std::abs(mtv.x) >= std::abs(mtv.y)) {
		physics.position.x = predictive_combined.get_position().x + mtv.x;
		physics.zero_x();
	} else {
		auto ydist = predictive_combined.get_position().y - physics.position.y;
		physics.position.y = predictive_combined.get_position().y + mtv.y;
		physics.zero_y();
	}
}

void Collider::resolve_depths() {
	if (!collision_depths) { return; }
	auto downward = collision_depths.value().top_depth() > collision_depths.value().bottom_depth();
	auto rightward = collision_depths.value().left_depth() > collision_depths.value().right_depth();
	sf::Vector2f depth_diff{};
	depth_diff.y = (collision_depths.value().top_depth() + collision_depths.value().bottom_depth()) * 0.5f;
	depth_diff.x = (collision_depths.value().left_depth() + collision_depths.value().right_depth()) * 0.5f;
	if (depth_diff.x < 8.f && depth_diff.y < 8.f) { return; }
	depth_diff.y *= downward ? 1.f : -1.f;
	depth_diff.x *= rightward ? 1.f : -1.f;
	physics.position.x += depth_diff.x;
	physics.position.y += depth_diff.y;
}

void Collider::handle_collision(ICollider& other) {
	if (has_attribute(ColliderAttributes::no_collision)) { return; }
	if (other.should_exclude(*this)) { return; }
	if (other.has_attribute(ColliderAttributes::sturdy) && should_exclude_resolution_with(other)) { return; }
	if (other.has_attribute(ColliderAttributes::fixed)) { return; }
	other.handle_collider_collision(*this);
}

void Collider::handle_collider_collision(CircleCollider& collider) { collider.handle_collider_collision(*this); }

void Collider::handle_collider_collision(Collider const& collider, bool momentum) {
	if (has_attribute(ColliderAttributes::no_collision)) { return; }
	if (!p_vicinity.overlaps(collider.bounding_box)) { return; }
	if (collider.has_attribute(ColliderAttributes::top_only)) {
		if (jumpbox.get_position().y > collider.physics.position.y + 4.f || physics.acceleration.y < 0.0f) { return; }
	}
	if (collider.grounded()) {
		if (momentum) {
			auto stuck_left = has_left_wallslide_collision() && collider.physics.velocity.x < 0.f;
			auto stuck_right = has_right_wallslide_collision() && collider.physics.velocity.x > 0.f;
			if (!(stuck_right || stuck_left)) { physics.forced_momentum = collider.physics.actual_velocity(); }
		}
	}
	if (jumpbox.overlaps(collider.bounding_box)) { flags.external_state.set(ExternalState::grounded); }
	if (is_complex()) {
		if (slidebox.overlaps(collider.bounding_box)) { flags.external_state.set(ExternalState::slide_grounded); }
	}

	auto const& other = collider.bounding_box;
	if (!p_vicinity.overlaps(other)) { return; }
	++debug::collision_resolutions;
	if (should_softly_collide_with(collider)) {
		mtvs.actual = bounding_box.get_MTV(bounding_box, other);
		if (bounding_box.SAT(other)) { physics.position += mtvs.actual * 0.01f; }
		sync_components();
		return;
	}
	if (collision_depths) {
		if (collision_depths.value().crushed()) {
			set_flag(ColliderFlags::crushed);
			return;
		}
	}

	flags.collision = {};

	mtvs.combined = predictive_combined.get_MTV(predictive_combined, other);
	mtvs.vertical = predictive_vertical.get_MTV(predictive_vertical, other);
	mtvs.horizontal = predictive_horizontal.get_MTV(predictive_horizontal, other);
	mtvs.actual = bounding_box.get_MTV(bounding_box, other);

	auto velocity = collider.physics.apparent_velocity() * 2.f;
	auto const crusher = collider.has_attribute(ColliderAttributes::crusher);

	if (!util::same_sign(velocity.y, mtvs.vertical.y)) { velocity.y = 0.f; }
	if (!util::same_sign(velocity.x, mtvs.horizontal.x)) { velocity.x = 0.f; }

	if (collision_depths && crusher) { collision_depths.value().calculate(*this, other); }
	if (headbox.overlaps(other) && is_complex()) {
		if (headbox.vertices[2].y + 4.f > other.vertices[2].y) {
			auto const overlap = sf::Vector2f{0.f, (other.vertices[2].y - headbox.vertices[0].y)};
			if (collider.has_trait(ColliderTrait::platform)) {
				physics.velocity.y = 10.f;
				physics.ricochet_vertically();
			} else if (physics.actual_velocity().y < 0.f) {
				correct_y(overlap);
			}
			if (grounded()) {
				correct_x({});
				flags.external_state.set(ExternalState::head_collision);
				if (!downhill()) { m_direction.left() ? flags.collision.set(Collision::has_left_collision) : flags.collision.set(Collision::has_right_collision); }
			}
		}
	}
	bool vert{};
	if (predictive_vertical.SAT(other)) {
		mtvs.vertical.y < 0.f ? flags.collision.set(Collision::has_bottom_collision) : flags.collision.set(Collision::has_top_collision);
		if (flags.collision.test(Collision::has_bottom_collision) && physics.apparent_velocity().y > vert_threshold) {
			flags.state.set(State::just_landed);
			flags.animation.set(Animation::just_landed);
			set_flag(shape::ColliderFlags::landed);
		}
		flags.dash.set(Dash::dash_cancel_collision);
		flags.external_state.set(ExternalState::collider_collision);
		flags.external_state.set(ExternalState::vert_collider_collision);
		vert = true;
	}
	if (predictive_horizontal.SAT(other) && !vert) {
		mtvs.horizontal.x > 0.f ? flags.collision.set(Collision::has_left_collision) : flags.collision.set(Collision::has_right_collision);
		flags.dash.set(Dash::dash_cancel_collision);
		flags.external_state.set(ExternalState::collider_collision);
		flags.external_state.set(ExternalState::horiz_collider_collision);
		correct_x(mtvs.horizontal, std::abs(velocity.x) > 0.f && (external_world_grounded() || flags.movement.test(Movement::walljumping) || flags.movement.test(Movement::dashing)));
		flags.movement.reset(shape::Movement::walljumping);
	}
	if (predictive_combined.SAT(other) && !flags.movement.test(Movement::jumping)) {
		flags.collision.set(Collision::any_collision);
		flags.dash.set(Dash::dash_cancel_collision);
		flags.external_state.set(ExternalState::collider_collision);
		correct_corner(mtvs.combined);
	}

	if (wallslider.overlaps(other)) {
		wallslider.vertices.at(0).x > other.vertices.at(0).x ? flags.state.set(State::left_wallslide_collision) : flags.state.set(State::right_wallslide_collision);
		if (collider.has_attribute(ColliderAttributes::no_wallslide)) { flags.state.set(State::no_wallslide); }
	}
	if (walljumper) {
		if (walljumper->left.overlaps(other)) { set_flag(ColliderFlags::left_walljump); }
		if (walljumper->right.overlaps(other)) { set_flag(ColliderFlags::right_walljump); }
	}

	if (jumpbox.SAT(other) && !flags.movement.test(Movement::jumping)) {
		flags.external_state.set(ExternalState::grounded);
		flags.state.set(State::grounded);
		flags.state.set(State::is_any_jump_collision);
		set_flag(ColliderFlags::on_ice, false);
	} else {
		flags.state.reset(State::grounded);
	}
	if (flags.general.test(General::complex)) {
		if (slidebox.SAT(other) && !flags.movement.test(Movement::jumping)) { flags.external_state.set(ExternalState::slide_grounded); }
	}

	flags.movement.reset(Movement::dashing);
	sync_components();
}

void Collider::handle_shape_collision(Shape const& collider, bool soft, float force) {
	if (has_attribute(ColliderAttributes::no_collision)) { return; }
	auto const& other = collider;
	if (!p_vicinity.overlaps(other)) { return; }
	++debug::collision_resolutions;
	if (soft) {
		mtvs.actual = bounding_box.get_MTV(bounding_box, other);
		if (bounding_box.SAT(other)) { physics.position += mtvs.actual * 0.01f; }
		sync_components();
		return;
	}
	if (collision_depths) {
		if (collision_depths.value().crushed()) {
			set_flag(ColliderFlags::crushed);
			return;
		}
	}

	flags.collision = {};

	mtvs.combined = predictive_combined.get_MTV(predictive_combined, other);
	mtvs.vertical = predictive_vertical.get_MTV(predictive_vertical, other);
	mtvs.horizontal = predictive_horizontal.get_MTV(predictive_horizontal, other);
	mtvs.actual = bounding_box.get_MTV(bounding_box, other);

	if (headbox.overlaps(other) && is_complex()) {
		if (headbox.vertices[2].y + 4.f > other.vertices[2].y) {
			physics.velocity.y = 0.f;
			auto const overlap = sf::Vector2f{0.f, (other.vertices[2].y - headbox.vertices[0].y)};
			physics.ricochet_vertically();
			physics.position.y += overlap.y;
		}
	}
	bool vert{};
	if (predictive_vertical.SAT(other)) {
		mtvs.vertical.y < 0.f ? flags.collision.set(Collision::has_bottom_collision) : flags.collision.set(Collision::has_top_collision);
		if (flags.collision.test(Collision::has_bottom_collision) && physics.apparent_velocity().y > vert_threshold) {
			flags.state.set(State::just_landed);
			flags.animation.set(Animation::just_landed);
			set_flag(shape::ColliderFlags::landed);
		}
		flags.dash.set(Dash::dash_cancel_collision);
		flags.external_state.set(ExternalState::collider_collision);
		flags.external_state.set(ExternalState::vert_collider_collision);
		vert = true;
	}
	if (predictive_horizontal.SAT(other) && !vert) {
		mtvs.horizontal.x > 0.f ? flags.collision.set(Collision::has_left_collision) : flags.collision.set(Collision::has_right_collision);
		flags.dash.set(Dash::dash_cancel_collision);
		flags.external_state.set(ExternalState::collider_collision);
		flags.external_state.set(ExternalState::horiz_collider_collision);
		correct_x(mtvs.horizontal, (external_world_grounded() || flags.movement.test(Movement::walljumping) || flags.movement.test(Movement::dashing)));
		flags.movement.reset(shape::Movement::walljumping);
	}
	if (predictive_combined.SAT(other) && !flags.movement.test(Movement::jumping)) {
		flags.collision.set(Collision::any_collision);
		flags.dash.set(Dash::dash_cancel_collision);
		flags.external_state.set(ExternalState::collider_collision);
		correct_corner(mtvs.combined);
	}

	if (wallslider.overlaps(other)) { wallslider.vertices.at(0).x > other.vertices.at(0).x ? flags.state.set(State::left_wallslide_collision) : flags.state.set(State::right_wallslide_collision); }
	if (walljumper) {
		if (walljumper->left.overlaps(other)) { set_flag(ColliderFlags::left_walljump); }
		if (walljumper->right.overlaps(other)) { set_flag(ColliderFlags::right_walljump); }
	}

	if (jumpbox.SAT(other) && !flags.movement.test(Movement::jumping)) {
		flags.external_state.set(ExternalState::grounded);
		flags.state.set(State::grounded);
		flags.state.set(State::is_any_jump_collision);
	} else {
		flags.state.reset(State::grounded);
	}
	if (flags.general.test(General::complex)) {
		if (slidebox.SAT(other) && !flags.movement.test(Movement::jumping)) { flags.external_state.set(ExternalState::slide_grounded); }
	}

	flags.movement.reset(Movement::dashing);
	sync_components();
}

void Collider::update(automa::ServiceProvider& svc) {
	ICollider::update(svc);
	m_ricochet.update();
	flags.state.test(State::grounded) ? physics.flags.set(components::State::grounded) : physics.flags.reset(components::State::grounded);
	reset();
	if (svc.ticker.every_x_ticks(2000)) { mtv_snapshot = {}; }
	if (has_flag_set(ColliderFlags::no_physics)) { return; }
	if (!on_ramp()) { acceleration_multiplier = 1.f; }
	flags.external_state = {};
	adjust_acceleration();
	if (!has_attribute(ColliderAttributes::fixed)) {
		if (!flags.general.test(General::no_move)) { has_flag_set(ColliderFlags::simple) ? physics.simple_update(has_flag_set(ColliderFlags::gravity)) : physics.update(svc); }
	}
	sync_components();
	physics.gravity = flags.external_state.test(ExternalState::grounded) ? 0.0f : stats.GRAV;
}

void Collider::render(sf::RenderWindow& win, sf::Vector2f cam) {
	if (debug::is_debug()) {
		ICollider::render(win, cam);
		// draw predictive vertical
		box.setSize(predictive_vertical.get_dimensions());
		box.setPosition(predictive_vertical.get_position() - cam);
		box.setOutlineColor(sf::Color{255, 0, 0, 220});
		box.setOutlineThickness(-1);
		box.setFillColor(sf::Color::Transparent);
		win.draw(box);

		// draw predictive horizontal
		box.setSize(predictive_horizontal.get_dimensions());
		box.setPosition(predictive_horizontal.get_position() - cam);
		box.setOutlineColor(sf::Color{80, 0, 255, 220});
		box.setOutlineThickness(-1);
		box.setFillColor(sf::Color::Transparent);
		win.draw(box);

		// draw predictive combined
		box.setSize(predictive_combined.get_dimensions());
		box.setPosition(predictive_combined.get_position() - cam);
		box.setOutlineColor(sf::Color{255, 255, 80, 180});
		box.setOutlineThickness(-1);
		box.setFillColor(sf::Color::Transparent);
		win.draw(box);
	}

	// draw bounding box
	box.setSize(dimensions);
	box.setPosition(bounding_box.get_position() - cam);
	grounded() ? box.setFillColor(sf::Color{0, 255, 60, 180}) : box.setFillColor(sf::Color{80, 255, 60, 20});
	auto scalar = grounded() ? 2 : 1;
	auto red = colors::red;
	auto green = colors::green;
	red.a = 90 * scalar;
	green.a = 90 * scalar;
	has_flag_set(ColliderFlags::registered) ? box.setOutlineColor(green) : box.setOutlineColor(red);
	red.a = 40 * scalar;
	green.a = 40 * scalar;
	has_flag_set(ColliderFlags::registered) ? box.setFillColor(green) : box.setFillColor(red);

	box.setOutlineThickness(-2);
	win.draw(box);

	if (debug::is_debug()) {
		// draw jump box
		box.setOutlineThickness(-1.f);
		box.setSize(jumpbox.get_dimensions());
		box.setPosition(jumpbox.get_position() - cam);
		box.setFillColor(sf::Color::Blue);
		box.setOutlineColor(sf::Color::Transparent);
		flags.external_state.test(ExternalState::grounded) ? box.setFillColor(sf::Color::Blue) : box.setFillColor(sf::Color::Yellow);
		win.draw(box);

		// draw headbox
		box.setOutlineThickness(-1.f);
		box.setSize(headbox.get_dimensions());
		box.setPosition(headbox.get_position() - cam);
		box.setFillColor(sf::Color::Transparent);
		box.setOutlineColor(sf::Color::Yellow);
		win.draw(box);

		// draw slidebox
		box.setOutlineThickness(-1.f);
		box.setSize(slidebox.get_dimensions());
		box.setPosition(slidebox.get_position() - cam);
		flags.external_state.test(ExternalState::slide_grounded) ? box.setFillColor(sf::Color{0, 255, 100, 80}) : box.setFillColor(sf::Color::Transparent);
		box.setOutlineColor(sf::Color::Blue);
		// win.draw(box);

		// draw vicinity
		box.setSize(sf::Vector2f{p_vicinity.get_dimensions()});
		box.setPosition(p_vicinity.get_position() - cam);
		box.setFillColor(sf::Color::Transparent);
		box.setOutlineColor(sf::Color{120, 60, 80, 180});
		box.setOutlineThickness(-1);
		// win.draw(box);

		// draw wallslider

		box.setSize(sf::Vector2f{wallslider.get_dimensions()});
		box.setPosition(wallslider.get_position() - cam);
		has_left_wallslide_collision() || has_right_wallslide_collision() ? box.setFillColor(sf::Color{255, 255, 0, 50}) : box.setFillColor(sf::Color::Transparent);
		box.setOutlineColor(sf::Color{60, 60, 180, 100});
		box.setOutlineThickness(-1.f);
		win.draw(box);
	}

	// draw physics position
	if (collision_depths) {
		box.setSize(vertical.get_dimensions());
		box.setPosition(vertical.get_position() - cam);
		collision_depths.value().vertical_squish() ? box.setFillColor(sf::Color::Green) : box.setFillColor(sf::Color::Red);
		box.setOutlineThickness(0);
		// win.draw(box); // draw physics position
		box.setSize(horizontal.get_dimensions());
		box.setPosition(horizontal.get_position() - cam);
		collision_depths.value().horizontal_squish() ? box.setFillColor(sf::Color::Green) : box.setFillColor(sf::Color::Red);
		box.setOutlineThickness(0);
		// win.draw(box);
	}

	// draw hurtbox
	draw_hurtbox.setSize(sf::Vector2f{hurtbox.get_dimensions()});
	draw_hurtbox.setPosition(hurtbox.get_position() - cam);
	draw_hurtbox.setOutlineColor(colors::ui_white);
	draw_hurtbox.setOutlineThickness(-1.f);
	win.draw(draw_hurtbox);

	if (debug::is_greyblock()) { return; }

	if (collision_depths) { collision_depths.value().render(bounding_box, win, cam); }
}

void Collider::set_position(sf::Vector2f const pos) {
	physics.position = pos;
	sync_components();
}

void Collider::set_dimensions(sf::Vector2f const to) {
	dimensions = to;
	p_vicinity.set_dimensions(to + sf::Vector2f{vicinity_pad_v * 2.f, vicinity_pad_v * 2.f});
	jumpbox.set_dimensions(sf::Vector2f(dimensions.x, default_jumpbox_height));
	slidebox.set_dimensions(sf::Vector2f(dimensions.x, slidebox_height_v));
	hurtbox.set_dimensions(sf::Vector2f(dimensions.x - 8.f, dimensions.y - 8.f));
	sync_components();
}

void Collider::reset() { flags.state = {}; }

void Collider::reset_ground_flags() {

	if (flags.state.test(State::is_any_jump_collision)) {
		flags.state.set(State::grounded);
	} else {
		flags.state.reset(State::grounded);
	}
}

void Collider::adjust_acceleration() {
	physics.multiply_acceleration(acceleration_multiplier, {1.f, 0.f});
	acceleration_multiplier = 1.f;
}

void Collider::add_walljumper(sf::Vector2f dimensions) { walljumper.emplace(dimensions); }

void Collider::fix() { flags.general.set(General::no_move); }

bool Collider::on_ramp() const { return flags.external_state.test(ExternalState::on_ramp); }

bool Collider::has_horizontal_collision() const { return flags.collision.test(Collision::has_left_collision) || flags.collision.test(Collision::has_right_collision); }

bool Collider::has_left_collision() const { return flags.collision.test(Collision::has_left_collision); }

bool Collider::has_right_collision() const { return flags.collision.test(Collision::has_right_collision); }

bool Collider::has_vertical_collision() const { return flags.collision.test(Collision::has_top_collision) || flags.collision.test(Collision::has_bottom_collision); }

bool Collider::has_left_wallslide_collision() const { return flags.state.test(State::left_wallslide_collision); }

bool Collider::has_right_wallslide_collision() const { return flags.state.test(State::right_wallslide_collision); }

bool Collider::has_jump_collision() const { return grounded(); }

bool Collider::horizontal_squish() const { return collision_depths ? collision_depths.value().horizontal_squish() : false; }

bool Collider::vertical_squish() const { return collision_depths ? collision_depths.value().vertical_squish() : false; }

bool Collider::pushes(Collider& other) const { return (physics.position.x < other.physics.position.x && physics.apparent_velocity().x > 0.f) || (physics.position.x > other.physics.position.x && physics.apparent_velocity().x < 0.f); }

sf::Vector2f Collider::snap_to_grid(float size, float scale, float factor) {
	return sf::Vector2f{std::round((physics.position.x * size / factor) / (size * (scale / factor))), std::round((physics.position.y * size / factor) / (size * (scale / factor)))} * scale;
}

DetectorPair::DetectorPair(sf::Vector2f dimensions) : left{{dimensions.x * 0.5f, dimensions.y}}, right{{dimensions.x * 0.5f, dimensions.y}} {}

void DetectorPair::set_position(sf::Vector2f position) {
	left.set_position(position);
	right.set_position(position + sf::Vector2f{left.get_dimensions().x, 0.f});
}

} // namespace fornani::shape
