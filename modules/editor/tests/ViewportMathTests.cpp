#include "ViewportMath.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {

    using namespace Stratium::Editor::Detail;

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    bool Near(float left, float right, float tolerance = 0.001f)
    {
        return std::abs(left - right) <= tolerance;
    }

    ViewportPickTarget Target(
        const glm::mat4& world_transform, std::int32_t layer = 0,
        bool visible = true)
    {
        return {
            world_transform,
            {{-1.0f, -1.0f, -1.0f}, {1.0f, 1.0f, 1.0f}},
            layer,
            visible};
    }

    void TestUnprojectAndPlanePlacement()
    {
        const glm::mat4 view = glm::lookAtRH(
            glm::vec3{0.0f, 0.0f, 5.0f}, glm::vec3{0.0f}, glm::vec3{0.0f, 1.0f, 0.0f});
        const glm::mat4 projection = glm::perspectiveRH_ZO(
            glm::radians(60.0f), 4.0f / 3.0f, 0.1f, 100.0f);
        const glm::mat4 view_projection = projection * view;
        ViewportRay ray;
        Check(ViewportMath::MakeRay(
                  {500.0f, 350.0f}, {100.0f, 50.0f}, {800.0f, 600.0f},
                  view_projection, ray),
            "viewport center should unproject to a ray");
        Check(std::abs(ray.direction.x) < 0.001f &&
                  std::abs(ray.direction.y) < 0.001f && ray.direction.z < -0.99f,
            "viewport center ray should point down camera forward");

        glm::vec3 placement;
        Check(ViewportMath::IntersectPlane(
                  ray, glm::vec3{0.0f}, {0.0f, 0.0f, 1.0f}, placement),
            "center ray should intersect the 2D world plane");
        Check(Near(placement.x, 0.0f) && Near(placement.y, 0.0f) &&
                  Near(placement.z, 0.0f),
            "center ray should place at the plane origin");
        ViewportRay resized_ray;
        Check(ViewportMath::MakeRay(
                  {700.0f, 200.0f}, {100.0f, 50.0f}, {800.0f, 600.0f},
                  view_projection, ray) &&
                  ViewportMath::MakeRay(
                      {1400.0f, 400.0f}, {200.0f, 100.0f},
                      {1600.0f, 1200.0f}, view_projection, resized_ray),
            "viewport rays should remain valid at a scaled viewport size");
        glm::vec3 original_placement;
        glm::vec3 resized_placement;
        Check(ViewportMath::IntersectPlane(
                  ray, glm::vec3{0.0f}, {0.0f, 0.0f, 1.0f},
                  original_placement) &&
                  ViewportMath::IntersectPlane(
                      resized_ray, glm::vec3{0.0f}, {0.0f, 0.0f, 1.0f},
                      resized_placement),
            "resized viewport rays should intersect the placement plane");
        Check(glm::length(original_placement - resized_placement) < 0.001f,
            "DPI-scaled viewport coordinates should preserve world placement");
        Check(!ViewportMath::MakeRay(
                  {99.0f, 350.0f}, {100.0f, 50.0f}, {800.0f, 600.0f},
                  view_projection, ray),
            "mouse positions outside the viewport should be rejected");
        Check(!ViewportMath::MakeRay(
                  {100.0f, 50.0f}, {100.0f, 50.0f}, {0.0f, 600.0f},
                  view_projection, ray),
            "zero-sized viewports should be rejected");
    }

    void TestNearest3DHitUsesMeshBounds()
    {
        const ViewportRay ray{{0.0f, 0.0f, 5.0f}, {0.0f, 0.0f, -1.0f}};
        const std::vector<ViewportPickTarget> targets{
            Target(glm::translate(glm::mat4{1.0f}, {0.0f, 0.0f, -3.0f})),
            Target(glm::mat4{1.0f}),
            Target(glm::translate(glm::mat4{1.0f}, {4.0f, 0.0f, 0.0f}))};
        const auto selected =
            ViewportMath::PickNearest3D(ray, targets);
        Check(selected && *selected == 1,
            "3D picking should select the nearest intersected mesh bounds");

        const ViewportRay miss{{0.0f, 3.0f, 5.0f}, {0.0f, 0.0f, -1.0f}};
        Check(!ViewportMath::PickNearest3D(miss, targets),
            "3D picking should ignore entities whose mesh bounds miss the ray");
    }

    void Test2DLayerAndOverlapOrder()
    {
        const ViewportRay ray{{0.0f, 0.0f, 2.0f}, {0.0f, 0.0f, -1.0f}};
        auto lower = Target(glm::mat4{1.0f}, 1);
        auto top = Target(glm::mat4{1.0f}, 5);
        auto hidden = Target(glm::mat4{1.0f}, 9, false);
        const std::vector<ViewportPickTarget> targets{lower, top, hidden};
        const auto selected = ViewportMath::PickTopmost2D(ray, targets);
        Check(selected && *selected == 1,
            "2D picking should prefer the visible sprite on the highest layer");

        const std::vector<ViewportPickTarget> same_layer{
            Target(glm::mat4{1.0f}, 2), Target(glm::mat4{1.0f}, 2)};
        const auto tie_selected =
            ViewportMath::PickTopmost2D(ray, same_layer);
        Check(tie_selected && *tie_selected == 1,
            "2D picking should match draw order for overlapping equal-layer sprites");

        const glm::mat4 rotated =
            glm::rotate(glm::mat4{1.0f}, glm::radians(45.0f), {0.0f, 0.0f, 1.0f});
        const auto rotated_target = Target(rotated);
        Check(static_cast<bool>(ViewportMath::PickTopmost2D(
                  ray, std::span<const ViewportPickTarget>{&rotated_target, 1})),
            "2D picking should account for transformed sprite bounds");
        const ViewportRay outside_rotated_bounds{
            {1.3f, 1.3f, 2.0f}, {0.0f, 0.0f, -1.0f}};
        Check(!ViewportMath::PickTopmost2D(
                  outside_rotated_bounds,
                  std::span<const ViewportPickTarget>{&rotated_target, 1}),
            "2D picking should transform the ray into sprite-local bounds");
    }

    void TestPlaneFailureAndSnap()
    {
        glm::vec3 hit;
        Check(!ViewportMath::IntersectPlane(
                  {{0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}},
                  glm::vec3{0.0f}, {0.0f, 1.0f, 0.0f}, hit),
            "parallel placement rays should be rejected");
        Check(!ViewportMath::IntersectPlane(
                  {{0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
                  glm::vec3{0.0f}, {0.0f, 1.0f, 0.0f}, hit),
            "plane intersections behind the camera should be rejected");
        float distance = 0.0f;
        Check(!ViewportMath::IntersectBounds(
                  {{0.0f, 0.0f, 0.0f}, glm::vec3{0.0f}},
                  glm::mat4{1.0f},
                  ViewportBounds{glm::vec3{-1.0f}, glm::vec3{1.0f}},
                  distance),
            "zero-direction rays should not produce a mesh hit");

        const auto snapped_2d =
            ViewportMath::SnapPosition({1.2f, -2.6f, 4.0f}, 1.0f, true);
        Check(snapped_2d == glm::vec3{1.0f, -3.0f, 4.0f},
            "2D placement snapping should preserve depth");
        const auto snapped_3d =
            ViewportMath::SnapPosition({1.2f, -2.6f, 4.4f}, 0.5f, false);
        Check(snapped_3d == glm::vec3{1.0f, -2.5f, 4.5f},
            "3D placement snapping should apply consistently to all axes");
    }

} // namespace

int main()
{
    TestUnprojectAndPlanePlacement();
    TestNearest3DHitUsesMeshBounds();
    Test2DLayerAndOverlapOrder();
    TestPlaneFailureAndSnap();
    std::cout << "Editor viewport math tests passed.\n";
    return EXIT_SUCCESS;
}
