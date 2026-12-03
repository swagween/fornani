
#include <fornani/core/Debug.hpp>
#include <fornani/physics/CircleCollider.hpp>
#include <fornani/physics/Collider.hpp>
#include <fornani/service/ServiceProvider.hpp>
#include <fornani/utils/Math.hpp>
#include <fornani/world/Map.hpp>

namespace fornani::shape {

CircleCollider::CircleCollider(float radius) : ICollider{sf::Vector2f{radius * 2.f, radius * 2.f}}, sensor{radius} {
	sensor.bounds.setOrigin({radius, radius});
	p_type = ColliderType::circle;
	set_trait(ColliderTrait::circle);
}

void CircleCollider::update(automa::ServiceProvider& svc) {
	if (has_flag_set(ColliderFlags::no_update)) { return; }
	ICollider::update(svc);
	has_flag_set(ColliderFlags::simple) ? physics.simple_update() : physics.update(svc);
	sensor.set_position(physics.position);
	if (has_trait(ColliderTrait::particle)) { physics.acceleration = {}; }
}

void CircleCollider::handle_map_collision(world::Map& map) {
	m_flags.reset(CircleColliderFlags::collided);
	if (has_attribute(ColliderAttributes::no_collision)) { return; }
	for (int i = 0; i < 4; ++i) { map.handle_cell_collision(*this); }
}

void CircleCollider::handle_collision(ICollider& other) {
	if (other.should_exclude(*this)) { return; }
	if (other.has_attribute(ColliderAttributes::sturdy)) {
		if (other.should_exclude_resolution_with(*this)) { return; }
	}
	if (!other.has_attribute(ColliderAttributes::fixed)) { other.handle_collider_collision(*this); }
}

void CircleCollider::handle_collider_collision(Collider const& collider, bool momentum) { handle_collision(collider.bounding_box, collider.has_trait(ColliderTrait::block)); }

void CircleCollider::detect_map_collision(world::Map& map) {
	set_flag(ColliderFlags::on_ice, false);
	handle_map_collision(map);
}

void CircleCollider::handle_map_collision(world::Tile const& tile) {
	handle_collision(tile.bounding_box);
	if (tile.get_material() == world::TileMaterial::ice) {
		if (sensor.is_very_near(tile.bounding_box)) { set_flag(ColliderFlags::on_ice); }
	}
}

void CircleCollider::resolve_collision() {
	physics.position += m_correction;
	sensor.set_position(physics.position);

	if (m_collision_normal.lengthSquared() > constants::tiny_value) {
		auto const normal = m_collision_normal.normalized();
		auto const velocity_normal = physics.velocity.dot(normal);

		if (velocity_normal < 0.f) { physics.velocity -= (1.f + physics.elasticity) * velocity_normal * normal; }
	}

	m_correction = {};
	m_collision_normal = {};
}

void CircleCollider::handle_collision(shape::Shape const& shape, bool soft) {
	if (!sensor.within_bounds(shape)) { return; }
	++debug::collision_resolutions;
	auto circle_left_of = sensor.bounds.getPosition().x < shape.get_center().x;
	auto circle_right_of = !circle_left_of;
	auto circle_above = sensor.bounds.getPosition().y < shape.get_center().y;
	auto circle_below = !circle_above;
	auto mtv = sensor.get_MTV(shape);
	auto leeway = soft && !circle_above ? 0.f : 1.5f;
	auto nudge = soft && !circle_above ? 1.f : 0.f;
	auto vertical = abs(mtv.y) > abs(mtv.x);
	if (is_very_near(shape)) { m_flags.set(CircleColliderFlags::touching); }
	if (shape.non_square()) {
		auto const cmtv = shape.circle_SAT_MTV(sensor.bounds);
		physics.position += cmtv;
		auto const normal = cmtv.normalized();
		auto const velocity_normal = physics.velocity.dot(normal);
		if (velocity_normal < 0.f) {
			physics.velocity -= (1.f + physics.elasticity) * velocity_normal * normal;
			if (has_attribute(ColliderAttributes::sticky)) {
				physics.zero();
				set_flag(ColliderFlags::gravity, false);
			}
		}
		if (cmtv.lengthSquared() > constants::small_value) {
			m_flags.set(CircleColliderFlags::collided);
			if (has_attribute(ColliderAttributes::sticky)) {
				physics.zero();
				set_flag(ColliderFlags::gravity, false);
			}
		}
	} else {
		physics.position.x += circle_right_of ? abs(mtv.x) * leeway + nudge : abs(mtv.x) * -leeway - nudge;
		physics.position.y += circle_below ? abs(mtv.y) * leeway + nudge : abs(mtv.y) * -leeway - nudge;
		if (!(soft && !circle_above)) { vertical ? physics.collide({0, 1}) : physics.collide({1, 0}); }
		m_flags.set(CircleColliderFlags::collided);
		if (has_attribute(ColliderAttributes::sticky)) {
			physics.zero();
			set_flag(ColliderFlags::gravity, false);
		}
	}
	sensor.set_position(physics.position);
}

void CircleCollider::render(sf::RenderWindow& win, sf::Vector2f cam) {
	ICollider::render(win, cam);
	has_flag_set(ColliderFlags::registered) ? sensor.bounds.setOutlineColor(colors::green) : has_flag_set(ColliderFlags::no_update) ? sensor.bounds.setOutlineColor(colors::goldenrod) : sensor.bounds.setOutlineColor(colors::red);
	sensor.render(win, cam);
}

auto CircleCollider::get_collision_result(Shape& shape) const -> sf::Vector2i {
	if (!sensor.within_bounds(shape)) { return {}; }
	auto ret = sf::Vector2i{};
	ret.x = get_global_center().x < shape.get_center().x ? -1 : 1;
	ret.y = get_global_center().y < shape.get_center().y ? -1 : 1;
	auto side_collision = std::abs(get_global_center().x - shape.get_center().x) > std::abs(get_global_center().y - shape.get_center().y);
	if (side_collision) {
		ret.y = 0;
	} else {
		ret.x = 0;
	}
	return ret;
}

[[nodiscard]] auto CircleCollider::get_global_center() const -> sf::Vector2f { return physics.position; }

[[nodiscard]] auto CircleCollider::get_local_center() const -> sf::Vector2f { return sensor.get_local_center(); }

} // namespace fornani::shape
