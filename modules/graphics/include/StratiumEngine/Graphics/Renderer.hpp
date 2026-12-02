#pragma once

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace Stratium::Graphics {

    struct RendererConfig {
        std::string window_title = "Stratium Engine";
        int window_width = 1280;
        int window_height = 720;
        bool enable_debug = false;
        glm::vec4 clear_color{0.08f, 0.10f, 0.14f, 1.0f};
        std::string vertex_shader_path;
        std::string fragment_shader_path;
    };

    struct Vertex3D {
        glm::vec3 position;
        glm::vec3 color;
    };

    struct Vertex2D {
        glm::vec2 position;
        glm::vec4 color;
    };

    struct MeshHandle {
        std::uint32_t index = 0xFFFFFFFFu;

        explicit operator bool() const
        {
            return index != 0xFFFFFFFFu;
        }
    };

    enum class FrameResult {
        Ready,
        Skipped,
        Error
    };

    class Renderer {
    public:
        Renderer();
        ~Renderer();

        Renderer(const Renderer&) = delete;
        Renderer& operator=(const Renderer&) = delete;
        Renderer(Renderer&&) = delete;
        Renderer& operator=(Renderer&&) = delete;

        bool Initialize(const RendererConfig& config = {});
        FrameResult BeginFrame();
        MeshHandle CreateMesh(std::span<const Vertex3D> vertices);
        MeshHandle CreateMesh2D(std::span<const Vertex2D> vertices);
        bool DestroyMesh(MeshHandle mesh);
        bool DrawMesh(MeshHandle mesh, const glm::mat4& model_view_projection);
        bool DrawMesh2D(MeshHandle mesh, const glm::mat4& projection);
        bool EndFrame();
        void Shutdown();

        bool IsInitialized() const;
        std::uint32_t GetWindowID() const;
        const std::string& GetLastError() const;
        const std::string& GetGPUDriverName() const;
        void SetClearColor(const glm::vec4& color);

    private:
        struct Impl;
        std::unique_ptr<Impl> m_impl;
    };

} // namespace Stratium::Graphics
