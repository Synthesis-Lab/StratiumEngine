#pragma once

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_video.h>

#include <cstddef>
#include <cstdint>
#include <functional>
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
        glm::vec2 uv{0.0f};
        float alpha = 1.0f;
        float alpha_cutoff = 0.0f;
        glm::vec3 normal{0.0f, 0.0f, 1.0f};
        float metallic = 0.0f;
        float roughness = 1.0f;
        float lighting_enabled = 0.0f;
    };

    struct MeshDraw3DParameters {
        glm::mat4 model_view_projection{1.0f};
        glm::mat4 model{1.0f};
        glm::vec3 camera_position{0.0f, 0.0f, 3.0f};
        glm::vec3 light_direction{-0.45f, 0.75f, 0.48f};
        glm::vec3 light_position{0.0f};
        glm::vec3 light_color{1.0f};
        float light_intensity = 2.4f;
        std::uint32_t light_type = 0;
        bool alpha_blended = false;
    };

    struct Vertex2D {
        glm::vec2 position;
        glm::vec4 color;
        glm::vec2 uv{0.0f};
    };

    struct MeshHandle {
        static constexpr std::uint32_t InvalidIndex = 0xFFFFFFFFu;

        std::uint32_t index = InvalidIndex;
        std::uint32_t generation = 0;

        explicit operator bool() const
        {
            return index != 0xFFFFFFFFu;
        }
    };

    struct MeshBounds {
        glm::vec3 minimum{0.0f};
        glm::vec3 maximum{0.0f};
    };

    struct TextureHandle {
        static constexpr std::uint32_t InvalidIndex = 0xFFFFFFFFu;

        std::uint32_t index = InvalidIndex;
        std::uint32_t generation = 0;

        explicit operator bool() const noexcept
        {
            return index != InvalidIndex;
        }

        friend bool operator==(const TextureHandle&, const TextureHandle&) = default;
    };

    enum class FrameResult {
        Ready,
        Skipped,
        Error
    };

    struct Viewport {
        float x = 0.0f;
        float y = 0.0f;
        float width = 0.0f;
        float height = 0.0f;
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
        bool SupportsMSAASampleCount(SDL_GPUSampleCount sample_count) const noexcept;
        bool SetMSAASampleCount(SDL_GPUSampleCount sample_count);
        SDL_GPUSampleCount GetMSAASampleCount() const noexcept;
        FrameResult BeginFrame();
        FrameResult BeginFrame(
            const std::function<bool(SDL_GPUCommandBuffer*)>& pre_render_callback);
        bool SetViewport(const Viewport& viewport);
        bool ResetViewport();
        bool RenderOverlay(
            const std::function<bool(SDL_GPUCommandBuffer*, SDL_GPURenderPass*)>& render_callback);
        MeshHandle CreateMesh(std::span<const Vertex3D> vertices);
        MeshHandle CreateMesh2D(std::span<const Vertex2D> vertices);
        TextureHandle CreateTextureRGBA8(
            std::uint32_t width, std::uint32_t height,
            std::span<const std::byte> pixels);
        TextureHandle CreateTextureFromPNG(
            std::span<const std::byte> png_data,
            bool generate_mipmaps = false);
        TextureHandle CreateTextureFromJPEG(std::span<const std::byte> jpeg_data);
        TextureHandle CreateTextureFromKTX2(std::span<const std::byte> ktx2_data);
        bool DestroyMesh(MeshHandle mesh);
        bool DestroyTexture(TextureHandle texture);
        bool IsMeshValid(MeshHandle mesh) const noexcept;
        bool GetMeshBounds(MeshHandle mesh, MeshBounds& bounds) const noexcept;
        bool IsTextureValid(TextureHandle texture) const noexcept;
        SDL_GPUTexture* GetNativeTexture(TextureHandle texture) const noexcept;
        bool GetTextureDimensions(
            TextureHandle texture,
            std::uint32_t& width, std::uint32_t& height) const noexcept;
        bool DrawMesh(MeshHandle mesh, const glm::mat4& model_view_projection);
        bool DrawMesh(
            MeshHandle mesh, TextureHandle texture,
            const glm::mat4& model_view_projection,
            bool alpha_blended = false);
        bool DrawMesh(
            MeshHandle mesh, const glm::mat4& model_view_projection,
            bool alpha_blended);
        bool DrawMesh(
            MeshHandle mesh, const MeshDraw3DParameters& parameters);
        bool DrawMesh(
            MeshHandle mesh, TextureHandle texture,
            const MeshDraw3DParameters& parameters);
        bool DrawMesh2D(MeshHandle mesh, const glm::mat4& projection);
        bool DrawMesh2D(
            MeshHandle mesh, TextureHandle texture, const glm::vec4& tint,
            const glm::mat4& projection);
        bool DrawMesh2D(
            MeshHandle mesh, TextureHandle texture, const glm::vec4& tint,
            const glm::vec4& texture_region,
            const glm::mat4& projection);
        bool EndFrame();
        void Shutdown();

        bool IsInitialized() const;
        std::uint32_t GetWindowID() const;
        SDL_Window* GetNativeWindow() const noexcept;
        SDL_GPUDevice* GetNativeDevice() const noexcept;
        SDL_GPUTextureFormat GetSwapchainFormat() const noexcept;
        bool GetDrawableSize(std::uint32_t& width, std::uint32_t& height) const noexcept;
        const std::string& GetLastError() const;
        const std::string& GetGPUDriverName() const;
        void SetClearColor(const glm::vec4& color);

    private:
        struct Impl;
        std::unique_ptr<Impl> m_impl;
    };

} // namespace Stratium::Graphics
