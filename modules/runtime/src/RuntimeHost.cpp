#include "StratiumEngine/Runtime/RuntimeHost.hpp"

#include "StratiumEngine/Core/Transform.hpp"
#include "StratiumEngine/Graphics/OrthographicCamera.hpp"
#include "StratiumEngine/Graphics/PerspectiveCamera.hpp"
#include "StratiumEngine/Graphics/SceneComponents.hpp"

#include <cstdint>
#include <system_error>
#include <utility>

namespace Stratium::Runtime {
    namespace {

        bool IsWithinRoot(
            const std::filesystem::path& root,
            const std::filesystem::path& path)
        {
            const auto relative = path.lexically_relative(root);
            if (relative.empty() || relative.is_absolute()) {
                return false;
            }
            for (const auto& component : relative) {
                if (component == "..") {
                    return false;
                }
            }
            return true;
        }

        struct RuntimeCamera {
            Graphics::camera_component component;
            glm::vec3 position{0.0f};
            glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
            bool found = false;
        };

        RuntimeCamera FindPrimaryCamera(World& world)
        {
            RuntimeCamera camera;
            world.GetRegistry().Each<Graphics::camera_component>(
                [&world, &camera](
                    ECS::Entity entity,
                    Graphics::camera_component& component) {
                    if (camera.found || !component.primary) {
                        return;
                    }
                    camera.component = component;
                    if (const auto* transform = world.TryGetTransform(entity)) {
                        camera.position = transform->GetLocalPosition();
                        camera.rotation = transform->GetLocalRotation();
                    }
                    camera.found = true;
                });
            return camera;
        }

    } // namespace

    Host::~Host()
    {
        Shutdown();
    }

    bool Host::Initialize(const HostConfig& config)
    {
        if (m_initialized || m_engine.IsInitialized() || m_scripts.IsInitialized()) {
            return Fail("Runtime host is already initialized.");
        }
        m_last_error.clear();
        m_quit_requested = false;
        m_running = false;
        m_frame_limit = config.frame_limit;
        m_frames_completed = 0;

        std::error_code filesystem_error;
        const auto project_root = std::filesystem::weakly_canonical(
            config.project_root, filesystem_error);
        if (filesystem_error ||
            !std::filesystem::is_directory(project_root, filesystem_error) ||
            filesystem_error) {
            return Fail("Runtime project root is not an accessible directory.");
        }
        if (config.main_script.empty() || config.main_script.is_absolute() ||
            config.main_script.has_root_name()) {
            return Fail("Runtime main script must be a relative project path.");
        }

        const auto main_script = std::filesystem::weakly_canonical(
            project_root / config.main_script, filesystem_error);
        if (filesystem_error || !IsWithinRoot(project_root, main_script)) {
            return Fail("Runtime main script resolves outside the project root.");
        }
        if (!std::filesystem::is_regular_file(main_script, filesystem_error) ||
            filesystem_error) {
            return Fail("Runtime main script does not exist: " +
                main_script.string());
        }

        const auto asset_root = project_root / "assets";
        std::filesystem::create_directories(asset_root, filesystem_error);
        if (filesystem_error ||
            !std::filesystem::is_directory(asset_root, filesystem_error) ||
            filesystem_error) {
            return Fail("Runtime asset directory could not be prepared: " +
                asset_root.string());
        }
        const auto resolved_asset_root = std::filesystem::weakly_canonical(
            asset_root, filesystem_error);
        if (filesystem_error || !IsWithinRoot(project_root, resolved_asset_root)) {
            return Fail("Runtime asset directory resolves outside the project root.");
        }

        Assets::AssetManagerConfig assets_config;
        assets_config.root_directory = asset_root;
        if (!m_engine.Initialize(
                config.renderer, config.timing, assets_config)) {
            return Fail(m_engine.GetLastError());
        }

        Scripting::ScriptServices services;
        services.input = &m_engine.GetInput();
        services.assets = &m_engine.GetAssets();
        services.audio = &m_engine.GetAudio();
        services.graphics = &m_engine.GetRenderer();
        services.physics = &m_engine.GetPhysics();
        services.physics_2d = &m_engine.GetPhysics2D();
        services.request_quit = [this] { RequestQuit(); };
        if (!m_scripts.Initialize(
                m_engine.GetWorld(), services, config.scripting)) {
            const auto error = m_scripts.GetLastError();
            m_scripts.Shutdown();
            m_engine.Shutdown();
            return Fail(error);
        }

        m_initialized = true;
        m_running = true;
        if (!m_scripts.LoadApplicationFile(main_script)) {
            const auto error = m_scripts.GetLastError();
            Shutdown();
            return Fail(error);
        }
        if (!m_scripts.StartApplication()) {
            const auto error = m_scripts.GetLastError();
            Shutdown();
            return Fail(error);
        }
        return true;
    }

    bool Host::Run()
    {
        if (!m_initialized) {
            return Fail("Runtime host must be initialized before running.");
        }
        while (m_running && !m_quit_requested) {
            if (!PumpFrame()) {
                m_running = false;
                return false;
            }
        }
        return true;
    }

    bool Host::PumpFrame()
    {
        if (!m_engine.PollEvents()) {
            return Fail(m_engine.GetLastError());
        }
        if (m_engine.IsQuitRequested()) {
            RequestQuit();
        }
        if (!m_running) {
            return true;
        }

        std::string callback_error;
        TickCallbacks callbacks;
        callbacks.fixed_update = [this](World&, float delta_seconds) {
            m_scripts.FixedUpdate(delta_seconds);
        };
        callbacks.update = [this, &callback_error](
                               World&, float delta_seconds) {
            m_scripts.Update(delta_seconds);
            if (!m_scripts.UpdateApplication(delta_seconds)) {
                callback_error = m_scripts.GetLastError();
            }
        };
        if (!m_engine.Tick(callbacks)) {
            return Fail(m_engine.GetLastError());
        }
        if (!callback_error.empty()) {
            return Fail(callback_error);
        }
        if (!m_running) {
            return true;
        }
        if (!m_scripts.DrawApplication()) {
            return Fail(m_scripts.GetLastError());
        }
        if (!m_running) {
            return true;
        }

        const auto frame_result = BeginRenderFrame();
        if (frame_result == Graphics::FrameResult::Error) {
            if (m_last_error.empty()) {
                return Fail(m_engine.GetLastError());
            }
            return false;
        }
        if (frame_result == Graphics::FrameResult::Skipped) {
            CompleteFrame();
            return true;
        }
        if (!m_engine.EndFrame()) {
            return Fail(m_engine.GetLastError());
        }
        CompleteFrame();
        return true;
    }

    void Host::CompleteFrame() noexcept
    {
        ++m_frames_completed;
        if (m_frame_limit > 0 && m_frames_completed >= m_frame_limit) {
            RequestQuit();
        }
    }

    Graphics::FrameResult Host::BeginRenderFrame()
    {
        auto& renderer = m_engine.GetRenderer();
        std::uint32_t width = 0;
        std::uint32_t height = 0;
        if (!renderer.GetDrawableSize(width, height)) {
            m_last_error = renderer.GetLastError();
            if (m_last_error.empty()) {
                m_last_error = "Could not query the renderer drawable size.";
            }
            return Graphics::FrameResult::Error;
        }
        if (width == 0 || height == 0) {
            return Graphics::FrameResult::Skipped;
        }

        const Graphics::Viewport viewport{
            0.0f, 0.0f, static_cast<float>(width),
            static_cast<float>(height)};
        auto& world = m_engine.GetWorld();
        const auto camera = FindPrimaryCamera(world);
        glm::mat4 view_projection{1.0f};
        if (world.get_scene_type() == World::scene_type::two_dimensional) {
            Graphics::OrthographicCamera projection;
            const float vertical_size = camera.found
                ? camera.component.orthographic_height
                : 720.0f;
            projection.left = -vertical_size * 0.5f;
            projection.right = vertical_size * 0.5f;
            projection.top = -vertical_size * 0.5f;
            projection.bottom = vertical_size * 0.5f;
            projection.position = camera.position;
            if (!projection.BuildViewProjection(width, height, view_projection)) {
                m_last_error = "Runtime 2D camera configuration is invalid.";
                return Graphics::FrameResult::Error;
            }
            return m_engine.BeginFrame2D(view_projection, viewport);
        }

        Graphics::PerspectiveCamera projection;
        if (camera.found) {
            projection.vertical_fov_radians =
                camera.component.vertical_fov_radians;
            projection.near_plane = camera.component.near_plane;
            projection.far_plane = camera.component.far_plane;
        }
        const glm::vec3 camera_position = camera.found
            ? camera.position
            : glm::vec3{0.0f, 0.0f, 3.0f};
        if (!projection.BuildViewProjection(
                camera_position, camera.rotation, width, height,
                view_projection)) {
            m_last_error = "Runtime 3D camera configuration is invalid.";
            return Graphics::FrameResult::Error;
        }
        return m_engine.BeginFrame(
            view_projection, viewport, {}, camera_position);
    }

    bool Host::Shutdown()
    {
        m_running = false;
        m_quit_requested = false;
        bool succeeded = true;
        if (m_scripts.IsInitialized()) {
            if (!m_scripts.StopApplication()) {
                m_last_error = m_scripts.GetLastError();
                succeeded = false;
            }
            m_scripts.StopScripts();
            m_scripts.Shutdown();
        }
        if (m_engine.IsInitialized()) {
            m_engine.Shutdown();
        }
        m_initialized = false;
        return succeeded;
    }

    void Host::RequestQuit() noexcept
    {
        m_quit_requested = true;
        m_running = false;
    }

    bool Host::IsInitialized() const noexcept
    {
        return m_initialized;
    }

    bool Host::IsRunning() const noexcept
    {
        return m_running;
    }

    Engine& Host::GetEngine() noexcept
    {
        return m_engine;
    }

    Scripting::ScriptEngine& Host::GetScriptEngine() noexcept
    {
        return m_scripts;
    }

    const std::string& Host::GetLastError() const noexcept
    {
        return m_last_error;
    }

    bool Host::Fail(std::string message)
    {
        m_last_error = message.empty()
            ? "Runtime host operation failed without an error message."
            : std::move(message);
        return false;
    }

} // namespace Stratium::Runtime