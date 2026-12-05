#include "StratiumEngine/Graphics/PerspectiveCamera.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {

    void Check(bool condition, const char* message)
    {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    void TestBuildViewProjectionForViewport()
    {
        Stratium::Graphics::PerspectiveCamera camera;
        glm::mat4 wide{0.0f};
        glm::mat4 portrait{0.0f};
        Check(camera.BuildViewProjection(
                {0.0f, 0.0f, 5.0f}, glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
                1600, 900, wide),
            "camera should build a view-projection matrix for a valid viewport");
        Check(camera.BuildViewProjection(
                {0.0f, 0.0f, 5.0f}, glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
                900, 1600, portrait),
            "camera should support portrait viewport dimensions");
        Check(wide != portrait, "projection should reflect viewport aspect ratio");
        for (int column = 0; column < 4; ++column) {
            for (int row = 0; row < 4; ++row) {
                Check(std::isfinite(wide[column][row]) &&
                      std::isfinite(portrait[column][row]),
                    "valid camera matrices should contain only finite values");
            }
        }
    }

    void TestRejectInvalidCameraInputs()
    {
        Stratium::Graphics::PerspectiveCamera camera;
        glm::mat4 matrix{1.0f};
        Check(!camera.BuildViewProjection(
                {0.0f, 0.0f, 0.0f}, glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
                0, 720, matrix),
            "zero-width viewport should be rejected");
        camera.near_plane = 0.0f;
        Check(!camera.BuildViewProjection(
                {0.0f, 0.0f, 0.0f}, glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
                1280, 720, matrix),
            "near plane must be positive");
        camera.near_plane = 0.1f;
        camera.far_plane = 0.1f;
        Check(!camera.BuildViewProjection(
                {0.0f, 0.0f, 0.0f}, glm::quat{1.0f, 0.0f, 0.0f, 0.0f},
                1280, 720, matrix),
            "far plane must be greater than near plane");
        camera.far_plane = 100.0f;
        Check(!camera.BuildViewProjection(
                {0.0f, 0.0f, 0.0f}, glm::quat{0.0f, 0.0f, 0.0f, 0.0f},
                1280, 720, matrix),
            "zero camera rotation should be rejected");
    }

} // namespace

int main()
{
    TestBuildViewProjectionForViewport();
    TestRejectInvalidCameraInputs();
    std::cout << "Perspective camera tests passed.\n";
    return EXIT_SUCCESS;
}
