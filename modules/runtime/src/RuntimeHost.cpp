#include "StratiumEngine/Runtime/RuntimeHost.hpp"

#include "StratiumEngine/Core/Transform.hpp"
#include "StratiumEngine/DSL/Compiler.hpp"
#include "StratiumEngine/Graphics/OrthographicCamera.hpp"
#include "StratiumEngine/Graphics/PerspectiveCamera.hpp"
#include "StratiumEngine/Graphics/SceneComponents.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <system_error>
#include <utility>

namespace Stratium::Runtime {
    namespace {

        constexpr std::uintmax_t MaximumDslSourceBytes = 1024u * 1024u;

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

        bool ReadDslSource(
            const std::filesystem::path& path, std::string& source,
            std::string& error)
        {
            std::error_code file_error;
            const auto file_size = std::filesystem::file_size(path, file_error);
            if (file_error) {
                error = "Could not determine DSL source size: " + path.string();
                return false;
            }
            if (file_size > MaximumDslSourceBytes) {
                error = "DSL source exceeds the 1 MiB Runtime limit: " +
                    path.string();
                return false;
            }

            std::ifstream input(path, std::ios::binary);
            if (!input) {
                error = "Could not open DSL source: " + path.string();
                return false;
            }
            source.assign(
                std::istreambuf_iterator<char>{input},
                std::istreambuf_iterator<char>{});
            if (input.bad()) {
                error = "Could not read DSL source: " + path.string();
                return false;
            }
            error.clear();
            return true;
        }

        std::string FormatDslDiagnostics(
            const std::vector<DSL::Diagnostic>& diagnostics)
        {
            std::ostringstream message;
            for (std::size_t index = 0; index < diagnostics.size(); ++index) {
                const auto& diagnostic = diagnostics[index];
                if (index > 0) {
                    message << '\n';
                }
                message << diagnostic.location.source << ':'
                        << diagnostic.location.line << ':'
                        << diagnostic.location.column << ": "
                        << diagnostic.code << ": " << diagnostic.message;
            }
            return message.str().empty()
                ? "DSL compilation failed without a diagnostic."
                : message.str();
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

    namespace Detail {
        class ApplicationBackend {
        public:
            virtual ~ApplicationBackend() = default;

            virtual bool Load(
                const std::filesystem::path& script_path,
                const std::string& generated_source) = 0;
            virtual bool Start() = 0;
            virtual bool Update(float delta_seconds) = 0;
            virtual bool Draw() = 0;
            virtual bool Stop() = 0;
            virtual const std::string& GetLastError() const noexcept = 0;
        };

        class LuaApplicationBackend final : public ApplicationBackend {
        public:
            explicit LuaApplicationBackend(Scripting::ScriptEngine& scripts)
                : m_scripts(scripts)
            {
            }

            bool Load(
                const std::filesystem::path& script_path,
                const std::string&) override
            {
                return m_scripts.LoadApplicationFile(script_path);
            }

            bool Start() override { return m_scripts.StartApplication(); }

            bool Update(float delta_seconds) override
            {
                return m_scripts.UpdateApplication(delta_seconds);
            }

            bool Draw() override { return m_scripts.DrawApplication(); }
            bool Stop() override { return m_scripts.StopApplication(); }

            const std::string& GetLastError() const noexcept override
            {
                return m_scripts.GetLastError();
            }

        private:
            Scripting::ScriptEngine& m_scripts;
        };

        class DslApplicationBackend final : public ApplicationBackend {
        public:
            explicit DslApplicationBackend(Scripting::DubsarRuntime& dubsar)
                : m_dubsar(dubsar)
            {
            }

            bool Load(
                const std::filesystem::path& script_path,
                const std::string& generated_source) override
            {
                return m_dubsar.LoadSource(
                    generated_source, script_path.string());
            }

            bool Start() override { return m_dubsar.Start(); }

            bool Update(float delta_seconds) override
            {
                return m_dubsar.Update(delta_seconds);
            }

            bool Draw() override { return m_dubsar.Draw(); }
            bool Stop() override { return m_dubsar.Stop(); }

            const std::string& GetLastError() const noexcept override
            {
                return m_dubsar.GetLastError();
            }

        private:
            Scripting::DubsarRuntime& m_dubsar;
        };
    } // namespace Detail

    Host::Host() = default;

    Host::~Host()
    {
        Shutdown();
    }

    bool Host::Initialize(const HostConfig& config)
    {
        if (m_initialized || m_engine.IsInitialized() ||
            m_scripts.IsInitialized() || m_dubsar.IsInitialized()) {
            return Fail("Runtime host is already initialized.");
        }
        m_last_error.clear();
        m_quit_requested = false;
        m_running = false;
        m_frame_limit = config.frame_limit;
        m_frames_completed = 0;
        m_dsl_source_path.clear();
        m_dsl_source_map.clear();
        m_application_backend.reset();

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

        const auto script_extension = main_script.extension();
        const bool is_dsl_script = script_extension == ".dbs";
        if (!is_dsl_script && script_extension != ".lua") {
            return Fail("Runtime main script must use the .lua or .dbs extension.");
        }
        if (config.scripting.dsl_runtime && !is_dsl_script) {
            return Fail(
                "Dubsar Runtime mode requires a .dbs main script; PUC Lua is not "
                "a Dubsar backend.");
        }
        if (is_dsl_script &&
            !Scripting::DubsarRuntime::SupportsDubsarRuntime()) {
            return Fail(
                "DSL projects require the LuaJIT 2.1 backend; this Runtime "
                "was built with PUC Lua, which is not supported for DSL.");
        }

        std::optional<DSL::GeneratedProgram> dsl_program;
        if (is_dsl_script) {
            std::string source;
            std::string source_error;
            if (!ReadDslSource(main_script, source, source_error)) {
                return Fail(source_error);
            }
            auto compilation = DSL::CompileSource(source, main_script.string());
            if (!compilation.Succeeded()) {
                return Fail(FormatDslDiagnostics(compilation.diagnostics));
            }
            dsl_program = std::move(compilation.generated);
            m_dsl_source_path = main_script;
            m_dsl_source_map.reserve(dsl_program->source_map.size());
            for (const auto& entry : dsl_program->source_map) {
                m_dsl_source_map.push_back({
                    entry.generated_line, entry.source.line,
                    entry.source.column});
            }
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

        if (is_dsl_script) {
            Scripting::DubsarServices dubsar_services;
            dubsar_services.input = &m_engine.GetInput();
            dubsar_services.request_quit = [this] { RequestQuit(); };
            Scripting::DubsarConfig dubsar_config;
            dubsar_config.disable_luajit_jit =
                config.scripting.disable_luajit_jit;
            if (!m_dubsar.Initialize(
                    m_engine.GetWorld(), dubsar_services, dubsar_config)) {
                const auto error = m_dubsar.GetLastError();
                m_dubsar.Shutdown();
                m_engine.Shutdown();
                return Fail(error);
            }
            m_application_backend =
                std::make_unique<Detail::DslApplicationBackend>(m_dubsar);
        } else {
            Scripting::ScriptServices services;
            services.input = &m_engine.GetInput();
            services.assets = &m_engine.GetAssets();
            services.audio = &m_engine.GetAudio();
            services.graphics = &m_engine.GetRenderer();
            services.physics = &m_engine.GetPhysics();
            services.physics_2d = &m_engine.GetPhysics2D();
            services.request_quit = [this] { RequestQuit(); };
            auto scripting_config = config.scripting;
            scripting_config.dsl_runtime = false;
            if (!m_scripts.Initialize(
                    m_engine.GetWorld(), services, scripting_config)) {
                const auto error = m_scripts.GetLastError();
                m_scripts.Shutdown();
                m_engine.Shutdown();
                return Fail(error);
            }
            m_application_backend =
                std::make_unique<Detail::LuaApplicationBackend>(m_scripts);
        }

        m_initialized = true;
        m_running = true;
        const std::string empty_generated_source;
        const auto& generated_source = dsl_program
            ? dsl_program->lua_source
            : empty_generated_source;
        const bool loaded = m_application_backend->Load(
            main_script, generated_source);
        if (!loaded) {
            const auto error = m_application_backend->GetLastError();
            Shutdown();
            return Fail(error);
        }
        if (!m_application_backend->Start()) {
            const auto error = m_application_backend->GetLastError();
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
            if (m_scripts.IsInitialized()) {
                m_scripts.FixedUpdate(delta_seconds);
            }
        };
        callbacks.update = [this, &callback_error](
                               World&, float delta_seconds) {
            if (m_scripts.IsInitialized()) {
                m_scripts.Update(delta_seconds);
            }
            if (!m_application_backend->Update(delta_seconds)) {
                callback_error = m_application_backend->GetLastError();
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
        if (!m_application_backend->Draw()) {
            return Fail(m_application_backend->GetLastError());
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
        if (m_dubsar.IsInitialized()) {
            if (m_application_backend && !m_application_backend->Stop()) {
                m_last_error = m_application_backend->GetLastError();
                succeeded = false;
            }
            m_dubsar.Shutdown();
        }
        if (m_scripts.IsInitialized()) {
            if (m_application_backend && !m_application_backend->Stop()) {
                m_last_error = m_application_backend->GetLastError();
                succeeded = false;
            }
            m_scripts.StopScripts();
            m_scripts.Shutdown();
        }
        m_application_backend.reset();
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
        m_last_error = MapDslError(std::move(m_last_error));
        return false;
    }

    std::string Host::MapDslError(std::string message) const
    {
        if (m_dsl_source_path.empty() || m_dsl_source_map.empty()) {
            return message;
        }
        const auto source_path = m_dsl_source_path.string();
        const auto source_position = message.find(source_path);
        if (source_position == std::string::npos) {
            return message;
        }
        const auto line_start = source_position + source_path.size() + 1;
        if (line_start >= message.size()) {
            return message;
        }
        const auto line_end = message.find(':', line_start);
        if (line_end == std::string::npos) {
            return message;
        }
        std::uint64_t generated_line = 0;
        const auto parsed_line = std::from_chars(
            message.data() + line_start, message.data() + line_end,
            generated_line);
        if (parsed_line.ec != std::errc{} ||
            parsed_line.ptr != message.data() + line_end) {
            return message;
        }
        const auto source_location = std::find_if(
            m_dsl_source_map.begin(), m_dsl_source_map.end(),
            [generated_line](const RuntimeSourceMapLocation& location) {
                return location.generated_line == generated_line;
            });
        if (source_location == m_dsl_source_map.end()) {
            return message;
        }
        const auto mapped_location = source_path + ":" +
            std::to_string(source_location->source_line) + ":" +
            std::to_string(source_location->source_column);
        message.replace(
            source_position, line_end - source_position, mapped_location);
        return message;
    }

} // namespace Stratium::Runtime