#include <catch2/catch_test_macros.hpp>

#include "forge/core/Ecs.hpp"
#include "forge/core/Math.hpp"

namespace {
struct Velocity {
    forge::math::Vec3 v{0.0f};
};
} // namespace

TEST_CASE("ECS Registry CRUD and View iteration", "[core][ecs]") {
    forge::ecs::Registry reg;
    const auto e1 = reg.Create();
    const auto e2 = reg.Create();

    reg.Emplace<forge::math::Transform>(e1);
    reg.Emplace<Velocity>(e1, forge::math::Vec3{1.0f, 2.0f, 3.0f});
    reg.Emplace<forge::math::Transform>(e2);

    REQUIRE(reg.Valid(e1));
    REQUIRE(reg.Has<Velocity>(e1));
    REQUIRE_FALSE(reg.Has<Velocity>(e2));

    int count = 0;
    auto view = reg.View<forge::math::Transform, Velocity>();
    for (auto [entity, transform, vel] : view.each()) {
        transform.position += vel.v;
        ++count;
    }
    REQUIRE(count == 1);
    REQUIRE(reg.Get<forge::math::Transform>(e1).position.y == 2.0f);

    reg.Destroy(e1);
    REQUIRE_FALSE(reg.Valid(e1));
}
