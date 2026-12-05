#include "StratiumEngine/Graphics/OrthographicCamera.hpp"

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

    void TestBuildsPixelAlignedProjection()
    {
        Stratium::Graphics::OrthographicCamera camera;
        camera.right = 800.0f;
        camera.bottom = 600.0f;
        glm::mat4 view_projection{0.0f};
        Check(camera.BuildViewProjection(800, 600, view_projection),
            "valid pixel bounds should build an orthographic matrix");
        const auto center = view_projection * glm::vec4{400.0f, 300.0f, 0.0f, 1.0f};
        Check(std::abs(center.x) < 0.0001f && std::abs(center.y) < 0.0001f,
            "camera center should map to the center of clip space");
        const auto top_left =
            view_projection * glm::vec4{0.0f, 0.0f, 0.0f, 1.0f};
        Check(std::abs(top_left.x + 1.0f) < 0.0001f &&
              std::abs(top_left.y - 1.0f) < 0.0001f,
            "top-left pixel should map to the upper-left clip-space corner");
    }

    void TestRejectsInvalidInputs()
    {
        Stratium::Graphics::OrthographicCamera camera;
        glm::mat4 view_projection{1.0f};
        Check(!camera.BuildViewProjection(0, 720, view_projection),
            "zero viewport width should fail");
        camera.right = camera.left;
        Check(!camera.BuildViewProjection(1280, 720, view_projection),
            "empty horizontal camera range should fail");
    }

} // namespace

int main()
{
    TestBuildsPixelAlignedProjection();
    TestRejectsInvalidInputs();
    std::cout << "Orthographic camera tests passed.\n";
    return EXIT_SUCCESS;
}
