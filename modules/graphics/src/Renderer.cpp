#include "StratiumEngine/Graphics/Renderer.hpp"
#include "StratiumEngine/Graphics/ImageDecoder.hpp"

#include <SDL3/SDL.h>

#include <glm/gtc/matrix_inverse.hpp>

#include <array>
#include <cstddef>
#include <cstring>
#include <cmath>
#include <fstream>
#include <limits>
#include <vector>

#ifndef STRATIUM_3D_VERTEX_SHADER_PATH
#define STRATIUM_3D_VERTEX_SHADER_PATH "shaders/mesh3d.vert.spv"
#endif

#ifndef STRATIUM_3D_FRAGMENT_SHADER_PATH
#define STRATIUM_3D_FRAGMENT_SHADER_PATH "shaders/mesh3d.frag.spv"
#endif

#ifndef STRATIUM_2D_VERTEX_SHADER_PATH
#define STRATIUM_2D_VERTEX_SHADER_PATH "shaders/mesh2d.vert.spv"
#endif

#ifndef STRATIUM_2D_FRAGMENT_SHADER_PATH
#define STRATIUM_2D_FRAGMENT_SHADER_PATH "shaders/mesh2d.frag.spv"
#endif

namespace Stratium::Graphics {
    namespace {

        struct SceneUniforms {
            glm::mat4 model_view_projection{1.0f};
            glm::mat4 model{1.0f};
            glm::mat4 normal_matrix{1.0f};
            glm::vec4 camera_position{0.0f, 0.0f, 3.0f, 1.0f};
        };

        static_assert(sizeof(SceneUniforms) == 208);

        struct LightUniforms {
            glm::vec4 direction_and_type{0.0f, 1.0f, 0.0f, 0.0f};
            glm::vec4 position{0.0f};
            glm::vec4 color_and_intensity{1.0f, 1.0f, 1.0f, 1.0f};
        };

        static_assert(sizeof(LightUniforms) == 48);

        struct SpriteUniforms {
            glm::vec4 tint{1.0f};
            glm::vec4 texture_region{0.0f, 0.0f, 1.0f, 1.0f};
        };

        static_assert(sizeof(SpriteUniforms) == 32);

        bool IsValidSampleCount(SDL_GPUSampleCount sample_count) noexcept
        {
            switch (sample_count) {
            case SDL_GPU_SAMPLECOUNT_1:
            case SDL_GPU_SAMPLECOUNT_2:
            case SDL_GPU_SAMPLECOUNT_4:
            case SDL_GPU_SAMPLECOUNT_8:
                return true;
            }
            return false;
        }

    } // namespace

    struct Renderer::Impl {
        struct Mesh {
            SDL_GPUBuffer* vertex_buffer = nullptr;
            Uint32 vertex_count = 0;
            bool is_2d = false;
            std::uint32_t generation = 1;
            MeshBounds bounds;
        };

        struct Texture {
            SDL_GPUTexture* texture = nullptr;
            std::uint32_t width = 0;
            std::uint32_t height = 0;
            std::uint32_t generation = 1;
        };

        SDL_Window* window = nullptr;
        SDL_GPUDevice* device = nullptr;
        SDL_GPUCommandBuffer* command_buffer = nullptr;
        SDL_GPURenderPass* render_pass = nullptr;
        SDL_GPUTexture* swapchain_texture = nullptr;
        SDL_GPUTexture* multisample_color_texture = nullptr;
        SDL_GPUTexture* depth_texture = nullptr;
        SDL_GPUSampler* sprite_sampler = nullptr;
        SDL_GPUSampler* mesh_sampler = nullptr;
        SDL_GPUGraphicsPipeline* pipeline_3d = nullptr;
        SDL_GPUGraphicsPipeline* pipeline_3d_alpha_blended = nullptr;
        SDL_GPUGraphicsPipeline* pipeline_2d = nullptr;
        SDL_GPUSampleCount msaa_sample_count = SDL_GPU_SAMPLECOUNT_1;
        std::string vertex_shader_path;
        std::string fragment_shader_path;
        std::vector<Mesh> meshes;
        std::vector<std::uint32_t> free_mesh_indices;
        std::vector<Texture> textures;
        std::vector<std::uint32_t> free_texture_indices;
        TextureHandle white_texture;
        std::string last_error;
        std::string gpu_driver_name;
        glm::vec4 clear_color{0.08f, 0.10f, 0.14f, 1.0f};
        Uint32 depth_width = 0;
        Uint32 depth_height = 0;
        SDL_GPUSampleCount render_target_sample_count = SDL_GPU_SAMPLECOUNT_1;
        Uint32 frame_width = 0;
        Uint32 frame_height = 0;
        Viewport current_viewport;
        bool sdl_video_initialized = false;
        bool window_claimed = false;

        bool ReadShader(const std::string& path, std::vector<Uint8>& code)
        {
            std::ifstream file(path, std::ios::binary | std::ios::ate);
            if (!file) {
                last_error = "Could not open shader file: " + path;
                return false;
            }

            const std::streamsize size = file.tellg();
            if (size <= 0) {
                last_error = "Shader file is empty or unreadable: " + path;
                return false;
            }

            code.resize(static_cast<size_t>(size));
            file.seekg(0, std::ios::beg);
            if (!file.read(reinterpret_cast<char*>(code.data()), size)) {
                last_error = "Could not read shader file: " + path;
                code.clear();
                return false;
            }
            return true;
        }

        bool Create3DPipeline(
            SDL_GPUSampleCount sample_count,
            bool alpha_blended,
            SDL_GPUGraphicsPipeline*& output)
        {
            const std::string vertex_path = vertex_shader_path.empty()
                ? STRATIUM_3D_VERTEX_SHADER_PATH
                : vertex_shader_path;
            const std::string fragment_path = fragment_shader_path.empty()
                ? STRATIUM_3D_FRAGMENT_SHADER_PATH
                : fragment_shader_path;

            std::vector<Uint8> vertex_code;
            std::vector<Uint8> fragment_code;
            if (!ReadShader(vertex_path, vertex_code) ||
                !ReadShader(fragment_path, fragment_code)) {
                return false;
            }

            SDL_GPUShaderCreateInfo vertex_shader_info{};
            vertex_shader_info.code_size = vertex_code.size();
            vertex_shader_info.code = vertex_code.data();
            vertex_shader_info.entrypoint = "main";
            vertex_shader_info.format = SDL_GPU_SHADERFORMAT_SPIRV;
            vertex_shader_info.stage = SDL_GPU_SHADERSTAGE_VERTEX;
            vertex_shader_info.num_uniform_buffers = 1;

            SDL_GPUShader* vertex_shader = SDL_CreateGPUShader(device, &vertex_shader_info);
            if (!vertex_shader) {
                last_error = "Could not create 3D vertex shader: ";
                last_error += SDL_GetError();
                return false;
            }

            SDL_GPUShaderCreateInfo fragment_shader_info{};
            fragment_shader_info.code_size = fragment_code.size();
            fragment_shader_info.code = fragment_code.data();
            fragment_shader_info.entrypoint = "main";
            fragment_shader_info.format = SDL_GPU_SHADERFORMAT_SPIRV;
            fragment_shader_info.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
            fragment_shader_info.num_samplers = 1;
            fragment_shader_info.num_uniform_buffers = 1;

            SDL_GPUShader* fragment_shader = SDL_CreateGPUShader(device, &fragment_shader_info);
            if (!fragment_shader) {
                last_error = "Could not create 3D fragment shader: ";
                last_error += SDL_GetError();
                SDL_ReleaseGPUShader(device, vertex_shader);
                return false;
            }

            const SDL_GPUVertexBufferDescription vertex_buffer_description{
                0,
                static_cast<Uint32>(sizeof(Vertex3D)),
                SDL_GPU_VERTEXINPUTRATE_VERTEX,
                0
            };
            const SDL_GPUVertexAttribute vertex_attributes[] = {
                {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, static_cast<Uint32>(offsetof(Vertex3D, position))},
                {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, static_cast<Uint32>(offsetof(Vertex3D, color))},
                {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, static_cast<Uint32>(offsetof(Vertex3D, uv))},
                {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT, static_cast<Uint32>(offsetof(Vertex3D, alpha))},
                {4, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT, static_cast<Uint32>(offsetof(Vertex3D, alpha_cutoff))},
                {5, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, static_cast<Uint32>(offsetof(Vertex3D, normal))},
                {6, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT, static_cast<Uint32>(offsetof(Vertex3D, metallic))},
                {7, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT, static_cast<Uint32>(offsetof(Vertex3D, roughness))},
                {8, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT, static_cast<Uint32>(offsetof(Vertex3D, lighting_enabled))}
            };

            SDL_GPUColorTargetDescription color_target_description{};
            color_target_description.format =
                SDL_GetGPUSwapchainTextureFormat(device, window);
            if (alpha_blended) {
                color_target_description.blend_state.enable_blend = true;
                color_target_description.blend_state.src_color_blendfactor =
                    SDL_GPU_BLENDFACTOR_SRC_ALPHA;
                color_target_description.blend_state.dst_color_blendfactor =
                    SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
                color_target_description.blend_state.color_blend_op =
                    SDL_GPU_BLENDOP_ADD;
                color_target_description.blend_state.src_alpha_blendfactor =
                    SDL_GPU_BLENDFACTOR_ONE;
                color_target_description.blend_state.dst_alpha_blendfactor =
                    SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
                color_target_description.blend_state.alpha_blend_op =
                    SDL_GPU_BLENDOP_ADD;
            }

            SDL_GPUGraphicsPipelineCreateInfo pipeline_info{};
            pipeline_info.vertex_shader = vertex_shader;
            pipeline_info.fragment_shader = fragment_shader;
            pipeline_info.vertex_input_state = {
                &vertex_buffer_description,
                1,
                vertex_attributes,
                9
            };
            pipeline_info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pipeline_info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
            pipeline_info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            pipeline_info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
            pipeline_info.rasterizer_state.enable_depth_clip = true;
            pipeline_info.multisample_state.sample_count = sample_count;
            pipeline_info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
            pipeline_info.depth_stencil_state.enable_depth_test = true;
            pipeline_info.depth_stencil_state.enable_depth_write =
                !alpha_blended;
            pipeline_info.target_info.color_target_descriptions = &color_target_description;
            pipeline_info.target_info.num_color_targets = 1;
            pipeline_info.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
            pipeline_info.target_info.has_depth_stencil_target = true;

            output = SDL_CreateGPUGraphicsPipeline(device, &pipeline_info);
            SDL_ReleaseGPUShader(device, fragment_shader);
            SDL_ReleaseGPUShader(device, vertex_shader);
            if (!output) {
                last_error = "Could not create the SDL_GPU 3D pipeline: ";
                last_error += SDL_GetError();
                return false;
            }
            return true;
        }

        bool Create2DPipeline(
            SDL_GPUSampleCount sample_count,
            SDL_GPUGraphicsPipeline*& output)
        {
            std::vector<Uint8> vertex_code;
            std::vector<Uint8> fragment_code;
            if (!ReadShader(STRATIUM_2D_VERTEX_SHADER_PATH, vertex_code) ||
                !ReadShader(STRATIUM_2D_FRAGMENT_SHADER_PATH, fragment_code)) {
                return false;
            }

            SDL_GPUShaderCreateInfo vertex_shader_info{};
            vertex_shader_info.code_size = vertex_code.size();
            vertex_shader_info.code = vertex_code.data();
            vertex_shader_info.entrypoint = "main";
            vertex_shader_info.format = SDL_GPU_SHADERFORMAT_SPIRV;
            vertex_shader_info.stage = SDL_GPU_SHADERSTAGE_VERTEX;
            vertex_shader_info.num_uniform_buffers = 1;
            SDL_GPUShader* vertex_shader = SDL_CreateGPUShader(device, &vertex_shader_info);
            if (!vertex_shader) {
                last_error = "Could not create 2D vertex shader: ";
                last_error += SDL_GetError();
                return false;
            }

            SDL_GPUShaderCreateInfo fragment_shader_info{};
            fragment_shader_info.code_size = fragment_code.size();
            fragment_shader_info.code = fragment_code.data();
            fragment_shader_info.entrypoint = "main";
            fragment_shader_info.format = SDL_GPU_SHADERFORMAT_SPIRV;
            fragment_shader_info.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
            fragment_shader_info.num_samplers = 1;
            fragment_shader_info.num_uniform_buffers = 1;
            SDL_GPUShader* fragment_shader = SDL_CreateGPUShader(device, &fragment_shader_info);
            if (!fragment_shader) {
                last_error = "Could not create 2D fragment shader: ";
                last_error += SDL_GetError();
                SDL_ReleaseGPUShader(device, vertex_shader);
                return false;
            }

            const SDL_GPUVertexBufferDescription vertex_buffer_description{
                0,
                static_cast<Uint32>(sizeof(Vertex2D)),
                SDL_GPU_VERTEXINPUTRATE_VERTEX,
                0
            };
            const SDL_GPUVertexAttribute vertex_attributes[] = {
                {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, static_cast<Uint32>(offsetof(Vertex2D, position))},
                {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, static_cast<Uint32>(offsetof(Vertex2D, color))},
                {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, static_cast<Uint32>(offsetof(Vertex2D, uv))}
            };

            SDL_GPUColorTargetDescription color_target_description{};
            color_target_description.format =
                SDL_GetGPUSwapchainTextureFormat(device, window);
            color_target_description.blend_state.enable_blend = true;
            color_target_description.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
            color_target_description.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            color_target_description.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
            color_target_description.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            color_target_description.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            color_target_description.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

            SDL_GPUGraphicsPipelineCreateInfo pipeline_info{};
            pipeline_info.vertex_shader = vertex_shader;
            pipeline_info.fragment_shader = fragment_shader;
            pipeline_info.vertex_input_state = {
                &vertex_buffer_description,
                1,
                vertex_attributes,
                3
            };
            pipeline_info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            pipeline_info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
            pipeline_info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            pipeline_info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
            pipeline_info.rasterizer_state.enable_depth_clip = true;
            pipeline_info.multisample_state.sample_count = sample_count;
            pipeline_info.depth_stencil_state.enable_depth_test = false;
            pipeline_info.depth_stencil_state.enable_depth_write = false;
            pipeline_info.target_info.color_target_descriptions = &color_target_description;
            pipeline_info.target_info.num_color_targets = 1;
            pipeline_info.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
            pipeline_info.target_info.has_depth_stencil_target = true;

            output = SDL_CreateGPUGraphicsPipeline(device, &pipeline_info);
            SDL_ReleaseGPUShader(device, fragment_shader);
            SDL_ReleaseGPUShader(device, vertex_shader);
            if (!output) {
                last_error = "Could not create the SDL_GPU 2D pipeline: ";
                last_error += SDL_GetError();
                return false;
            }
            return true;
        }

        MeshHandle CreateMesh(
            std::span<const std::byte> vertex_data,
            Uint32 vertex_count,
            bool is_2d)
        {
            if (!window || !device || command_buffer) {
                last_error = "Meshes can only be created outside a frame on an initialized renderer.";
                return {};
            }
            if (vertex_data.empty() ||
                vertex_data.size() > std::numeric_limits<Uint32>::max() ||
                meshes.size() >= 0xFFFFFFFFu) {
                last_error = "Mesh data exceeds SDL_GPU's supported buffer size.";
                return {};
            }

            const Uint32 byte_size = static_cast<Uint32>(vertex_data.size());
            SDL_GPUBufferCreateInfo buffer_info{};
            buffer_info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
            buffer_info.size = byte_size;
            SDL_GPUBuffer* vertex_buffer = SDL_CreateGPUBuffer(device, &buffer_info);
            if (!vertex_buffer) {
                last_error = "Could not create mesh vertex buffer: ";
                last_error += SDL_GetError();
                return {};
            }

            SDL_GPUTransferBufferCreateInfo transfer_info{};
            transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            transfer_info.size = byte_size;
            SDL_GPUTransferBuffer* transfer_buffer =
                SDL_CreateGPUTransferBuffer(device, &transfer_info);
            if (!transfer_buffer) {
                last_error = "Could not create mesh upload buffer: ";
                last_error += SDL_GetError();
                SDL_ReleaseGPUBuffer(device, vertex_buffer);
                return {};
            }

            void* mapped_data = SDL_MapGPUTransferBuffer(device, transfer_buffer, false);
            if (!mapped_data) {
                last_error = "Could not map mesh upload buffer: ";
                last_error += SDL_GetError();
                SDL_ReleaseGPUTransferBuffer(device, transfer_buffer);
                SDL_ReleaseGPUBuffer(device, vertex_buffer);
                return {};
            }
            std::memcpy(mapped_data, vertex_data.data(), byte_size);
            SDL_UnmapGPUTransferBuffer(device, transfer_buffer);

            SDL_GPUCommandBuffer* upload_command_buffer = SDL_AcquireGPUCommandBuffer(device);
            if (!upload_command_buffer) {
                last_error = "Could not acquire command buffer for mesh upload: ";
                last_error += SDL_GetError();
                SDL_ReleaseGPUTransferBuffer(device, transfer_buffer);
                SDL_ReleaseGPUBuffer(device, vertex_buffer);
                return {};
            }

            SDL_GPUCopyPass* copy_pass = SDL_BeginGPUCopyPass(upload_command_buffer);
            if (!copy_pass) {
                last_error = "Could not begin mesh upload copy pass: ";
                last_error += SDL_GetError();
                SDL_CancelGPUCommandBuffer(upload_command_buffer);
                SDL_ReleaseGPUTransferBuffer(device, transfer_buffer);
                SDL_ReleaseGPUBuffer(device, vertex_buffer);
                return {};
            }

            const SDL_GPUTransferBufferLocation source{transfer_buffer, 0};
            const SDL_GPUBufferRegion destination{vertex_buffer, 0, byte_size};
            SDL_UploadToGPUBuffer(copy_pass, &source, &destination, false);
            SDL_EndGPUCopyPass(copy_pass);
            if (!SDL_SubmitGPUCommandBuffer(upload_command_buffer)) {
                last_error = "Could not submit mesh upload: ";
                last_error += SDL_GetError();
                SDL_ReleaseGPUTransferBuffer(device, transfer_buffer);
                SDL_ReleaseGPUBuffer(device, vertex_buffer);
                return {};
            }
            SDL_ReleaseGPUTransferBuffer(device, transfer_buffer);

            std::uint32_t mesh_index;
            if (free_mesh_indices.empty()) {
                if (meshes.size() >= MeshHandle::InvalidIndex) {
                    last_error = "Renderer mesh handle capacity has been exhausted.";
                    SDL_ReleaseGPUBuffer(device, vertex_buffer);
                    return {};
                }
                mesh_index = static_cast<std::uint32_t>(meshes.size());
                meshes.emplace_back();
            } else {
                mesh_index = free_mesh_indices.back();
                free_mesh_indices.pop_back();
            }
            auto& mesh = meshes[mesh_index];
            mesh.vertex_buffer = vertex_buffer;
            mesh.vertex_count = vertex_count;
            mesh.is_2d = is_2d;
            last_error.clear();
            return {mesh_index, mesh.generation};
        }

        TextureHandle CreateTexture(
            std::uint32_t width, std::uint32_t height,
            std::span<const std::byte> pixels,
            SDL_GPUTextureFormat format =
                SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
            bool generate_mipmaps = false)
        {
            constexpr std::uint64_t BytesPerPixel = 4;
            const std::uint64_t texel_count =
                static_cast<std::uint64_t>(width) * height;
            if (texel_count >
                std::numeric_limits<Uint32>::max() / BytesPerPixel) {
                last_error = "Texture data exceeds SDL_GPU's supported upload size.";
                return {};
            }
            const std::uint64_t expected_size = texel_count * BytesPerPixel;
            if (!window || !device || command_buffer || width == 0 || height == 0 ||
                expected_size > std::numeric_limits<Uint32>::max() ||
                pixels.size() != expected_size) {
                last_error =
                    "Texture dimensions/data are invalid or texture creation was "
                    "requested during a frame.";
                return {};
            }

            SDL_GPUTextureCreateInfo texture_info{};
            texture_info.type = SDL_GPU_TEXTURETYPE_2D;
            texture_info.format = format;
            texture_info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
            texture_info.width = width;
            texture_info.height = height;
            texture_info.layer_count_or_depth = 1;
            std::uint32_t num_levels = 1;
            if (generate_mipmaps) {
                auto largest_dimension = std::max(width, height);
                while (largest_dimension > 1 && num_levels < 16) {
                    largest_dimension =
                        std::max(1u, largest_dimension / 2);
                    ++num_levels;
                }
            }
            texture_info.num_levels = num_levels;
            texture_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
            SDL_GPUTexture* gpu_texture =
                SDL_CreateGPUTexture(device, &texture_info);
            if (!gpu_texture) {
                last_error = "Could not create GPU texture: ";
                last_error += SDL_GetError();
                return {};
            }

            const Uint32 byte_size = static_cast<Uint32>(expected_size);
            SDL_GPUTransferBufferCreateInfo transfer_info{};
            transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            transfer_info.size = byte_size;
            SDL_GPUTransferBuffer* transfer_buffer =
                SDL_CreateGPUTransferBuffer(device, &transfer_info);
            if (!transfer_buffer) {
                last_error = "Could not create texture upload buffer: ";
                last_error += SDL_GetError();
                SDL_ReleaseGPUTexture(device, gpu_texture);
                return {};
            }
            void* mapped_data =
                SDL_MapGPUTransferBuffer(device, transfer_buffer, false);
            if (!mapped_data) {
                last_error = "Could not map texture upload buffer: ";
                last_error += SDL_GetError();
                SDL_ReleaseGPUTransferBuffer(device, transfer_buffer);
                SDL_ReleaseGPUTexture(device, gpu_texture);
                return {};
            }
            std::memcpy(mapped_data, pixels.data(), pixels.size());
            SDL_UnmapGPUTransferBuffer(device, transfer_buffer);

            SDL_GPUCommandBuffer* upload_command_buffer =
                SDL_AcquireGPUCommandBuffer(device);
            if (!upload_command_buffer) {
                last_error = "Could not acquire command buffer for texture upload: ";
                last_error += SDL_GetError();
                SDL_ReleaseGPUTransferBuffer(device, transfer_buffer);
                SDL_ReleaseGPUTexture(device, gpu_texture);
                return {};
            }
            SDL_GPUCopyPass* copy_pass =
                SDL_BeginGPUCopyPass(upload_command_buffer);
            if (!copy_pass) {
                last_error = "Could not begin texture upload copy pass: ";
                last_error += SDL_GetError();
                SDL_CancelGPUCommandBuffer(upload_command_buffer);
                SDL_ReleaseGPUTransferBuffer(device, transfer_buffer);
                SDL_ReleaseGPUTexture(device, gpu_texture);
                return {};
            }
            const SDL_GPUTextureTransferInfo source{
                transfer_buffer, 0, width, height};
            const SDL_GPUTextureRegion destination{
                gpu_texture, 0, 0, 0, 0, 0, width, height, 1};
            SDL_UploadToGPUTexture(copy_pass, &source, &destination, false);
            SDL_EndGPUCopyPass(copy_pass);
            if (generate_mipmaps) {
                SDL_GenerateMipmapsForGPUTexture(
                    upload_command_buffer, gpu_texture);
            }
            if (!SDL_SubmitGPUCommandBuffer(upload_command_buffer)) {
                last_error = "Could not submit texture upload: ";
                last_error += SDL_GetError();
                SDL_ReleaseGPUTransferBuffer(device, transfer_buffer);
                SDL_ReleaseGPUTexture(device, gpu_texture);
                return {};
            }
            SDL_ReleaseGPUTransferBuffer(device, transfer_buffer);

            std::uint32_t texture_index;
            if (free_texture_indices.empty()) {
                if (textures.size() >= TextureHandle::InvalidIndex) {
                    last_error = "Renderer texture handle capacity has been exhausted.";
                    SDL_ReleaseGPUTexture(device, gpu_texture);
                    return {};
                }
                texture_index = static_cast<std::uint32_t>(textures.size());
                textures.emplace_back();
            } else {
                texture_index = free_texture_indices.back();
                free_texture_indices.pop_back();
            }
            auto& slot = textures[texture_index];
            slot.texture = gpu_texture;
            slot.width = width;
            slot.height = height;
            last_error.clear();
            return {texture_index, slot.generation};
        }

        bool EnsureRenderTargets(Uint32 width, Uint32 height)
        {
            if (depth_texture && depth_width == width && depth_height == height &&
                render_target_sample_count == msaa_sample_count &&
                (msaa_sample_count == SDL_GPU_SAMPLECOUNT_1 ||
                 multisample_color_texture)) {
                return true;
            }

            SDL_GPUTextureCreateInfo depth_info{};
            depth_info.type = SDL_GPU_TEXTURETYPE_2D;
            depth_info.format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
            depth_info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
            depth_info.width = width;
            depth_info.height = height;
            depth_info.layer_count_or_depth = 1;
            depth_info.num_levels = 1;
            depth_info.sample_count = msaa_sample_count;
            SDL_GPUTexture* new_depth_texture =
                SDL_CreateGPUTexture(device, &depth_info);
            if (!new_depth_texture) {
                last_error = "Could not create the 3D depth texture: ";
                last_error += SDL_GetError();
                return false;
            }

            SDL_GPUTexture* new_color_texture = nullptr;
            if (msaa_sample_count != SDL_GPU_SAMPLECOUNT_1) {
                SDL_GPUTextureCreateInfo color_info{};
                color_info.type = SDL_GPU_TEXTURETYPE_2D;
                color_info.format =
                    SDL_GetGPUSwapchainTextureFormat(device, window);
                color_info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
                color_info.width = width;
                color_info.height = height;
                color_info.layer_count_or_depth = 1;
                color_info.num_levels = 1;
                color_info.sample_count = msaa_sample_count;
                new_color_texture = SDL_CreateGPUTexture(device, &color_info);
                if (!new_color_texture) {
                    last_error = "Could not create the multisample color target: ";
                    last_error += SDL_GetError();
                    SDL_ReleaseGPUTexture(device, new_depth_texture);
                    return false;
                }
            }

            if (multisample_color_texture) {
                SDL_ReleaseGPUTexture(device, multisample_color_texture);
            }
            if (depth_texture) {
                SDL_ReleaseGPUTexture(device, depth_texture);
            }
            multisample_color_texture = new_color_texture;
            depth_texture = new_depth_texture;
            depth_width = width;
            depth_height = height;
            render_target_sample_count = msaa_sample_count;
            return true;
        }

        void ReleaseMeshes()
        {
            free_mesh_indices.clear();
            for (std::uint32_t index = 0; index < meshes.size(); ++index) {
                Mesh& mesh = meshes[index];
                if (mesh.vertex_buffer) {
                    SDL_ReleaseGPUBuffer(device, mesh.vertex_buffer);
                    mesh.vertex_buffer = nullptr;
                }
                mesh.vertex_count = 0;
                mesh.is_2d = false;
                ++mesh.generation;
                if (mesh.generation == 0) {
                    ++mesh.generation;
                }
                free_mesh_indices.push_back(index);
            }
        }

        void ReleaseTextures()
        {
            free_texture_indices.clear();
            for (std::uint32_t index = 0; index < textures.size(); ++index) {
                auto& texture = textures[index];
                if (texture.texture) {
                    SDL_ReleaseGPUTexture(device, texture.texture);
                    texture.texture = nullptr;
                }
                texture.width = 0;
                texture.height = 0;
                ++texture.generation;
                if (texture.generation == 0) {
                    ++texture.generation;
                }
                free_texture_indices.push_back(index);
            }
            white_texture = {};
        }

        void Cleanup()
        {
            if (render_pass) {
                SDL_EndGPURenderPass(render_pass);
                render_pass = nullptr;
            }

            if (command_buffer) {
                if (swapchain_texture) {
                    SDL_SubmitGPUCommandBuffer(command_buffer);
                } else {
                    SDL_CancelGPUCommandBuffer(command_buffer);
                }
                command_buffer = nullptr;
            }

            if (device && window && window_claimed) {
                SDL_ReleaseWindowFromGPUDevice(device, window);
                window_claimed = false;
            }

            if (device) {
                ReleaseMeshes();
                ReleaseTextures();
                if (sprite_sampler) {
                    SDL_ReleaseGPUSampler(device, sprite_sampler);
                    sprite_sampler = nullptr;
                }
                if (mesh_sampler) {
                    SDL_ReleaseGPUSampler(device, mesh_sampler);
                    mesh_sampler = nullptr;
                }
                if (pipeline_3d) {
                    SDL_ReleaseGPUGraphicsPipeline(device, pipeline_3d);
                    pipeline_3d = nullptr;
                }
                if (pipeline_3d_alpha_blended) {
                    SDL_ReleaseGPUGraphicsPipeline(
                        device, pipeline_3d_alpha_blended);
                    pipeline_3d_alpha_blended = nullptr;
                }
                if (pipeline_2d) {
                    SDL_ReleaseGPUGraphicsPipeline(device, pipeline_2d);
                    pipeline_2d = nullptr;
                }
                if (multisample_color_texture) {
                    SDL_ReleaseGPUTexture(device, multisample_color_texture);
                    multisample_color_texture = nullptr;
                }
                if (depth_texture) {
                    SDL_ReleaseGPUTexture(device, depth_texture);
                    depth_texture = nullptr;
                }
                SDL_DestroyGPUDevice(device);
                device = nullptr;
            }

            if (window) {
                SDL_DestroyWindow(window);
                window = nullptr;
            }

            if (sdl_video_initialized) {
                SDL_QuitSubSystem(SDL_INIT_VIDEO);
                sdl_video_initialized = false;
            }

            swapchain_texture = nullptr;
            depth_width = 0;
            depth_height = 0;
            render_target_sample_count = SDL_GPU_SAMPLECOUNT_1;
            msaa_sample_count = SDL_GPU_SAMPLECOUNT_1;
            frame_width = 0;
            frame_height = 0;
            vertex_shader_path.clear();
            fragment_shader_path.clear();
            gpu_driver_name.clear();
        }

        bool Fail(const char* operation)
        {
            last_error = operation;
            const char* sdl_error = SDL_GetError();
            if (sdl_error && *sdl_error) {
                last_error += ": ";
                last_error += sdl_error;
            }
            Cleanup();
            return false;
        }
    };

    Renderer::Renderer()
        : m_impl(std::make_unique<Impl>())
    {
    }

    Renderer::~Renderer()
    {
        Shutdown();
    }

    bool Renderer::Initialize(const RendererConfig& config)
    {
        Shutdown();

        if (config.window_width <= 0 || config.window_height <= 0) {
            m_impl->last_error = "Window dimensions must be greater than zero.";
            return false;
        }

        m_impl->clear_color = config.clear_color;
        m_impl->vertex_shader_path = config.vertex_shader_path;
        m_impl->fragment_shader_path = config.fragment_shader_path;

        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            return m_impl->Fail("SDL video initialization failed");
        }
        m_impl->sdl_video_initialized = true;

        m_impl->window = SDL_CreateWindow(
            config.window_title.c_str(),
            config.window_width,
            config.window_height,
            SDL_WINDOW_RESIZABLE
        );
        if (!m_impl->window) {
            return m_impl->Fail("SDL window creation failed");
        }

        m_impl->device = SDL_CreateGPUDevice(
            SDL_GPU_SHADERFORMAT_SPIRV,
            config.enable_debug,
            "vulkan"
        );
        if (!m_impl->device) {
            return m_impl->Fail("SDL_GPU Vulkan device creation failed");
        }

        const char* driver_name = SDL_GetGPUDeviceDriver(m_impl->device);
        if (!driver_name || std::string{driver_name} != "vulkan") {
            m_impl->last_error = "SDL_GPU did not create the requested Vulkan device.";
            m_impl->Cleanup();
            return false;
        }
        m_impl->gpu_driver_name = driver_name;

        if (!SDL_ClaimWindowForGPUDevice(m_impl->device, m_impl->window)) {
            return m_impl->Fail("SDL_GPU could not claim the window");
        }
        m_impl->window_claimed = true;

        if (!SDL_SetGPUSwapchainParameters(
                m_impl->device,
                m_impl->window,
                SDL_GPU_SWAPCHAINCOMPOSITION_SDR,
                SDL_GPU_PRESENTMODE_VSYNC)) {
            return m_impl->Fail("SDL_GPU swapchain configuration failed");
        }

        SDL_GPUSamplerCreateInfo sampler_info{};
        sampler_info.min_filter = SDL_GPU_FILTER_LINEAR;
        sampler_info.mag_filter = SDL_GPU_FILTER_LINEAR;
        sampler_info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        sampler_info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler_info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler_info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler_info.max_anisotropy = 1.0f;
        m_impl->sprite_sampler =
            SDL_CreateGPUSampler(m_impl->device, &sampler_info);
        if (!m_impl->sprite_sampler) {
            return m_impl->Fail("SDL_GPU sprite sampler creation failed");
        }
        sampler_info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        sampler_info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        m_impl->mesh_sampler =
            SDL_CreateGPUSampler(m_impl->device, &sampler_info);
        if (!m_impl->mesh_sampler) {
            return m_impl->Fail("SDL_GPU mesh sampler creation failed");
        }
        constexpr std::array<std::byte, 4> white_pixel{
            std::byte{0xFF}, std::byte{0xFF},
            std::byte{0xFF}, std::byte{0xFF}};
        m_impl->white_texture =
            m_impl->CreateTexture(1, 1, white_pixel);
        if (!m_impl->white_texture) {
            const std::string error = m_impl->last_error;
            m_impl->Cleanup();
            m_impl->last_error = error;
            return false;
        }

        if (!m_impl->Create3DPipeline(
                SDL_GPU_SAMPLECOUNT_1, false, m_impl->pipeline_3d) ||
            !m_impl->Create3DPipeline(
                SDL_GPU_SAMPLECOUNT_1, true,
                m_impl->pipeline_3d_alpha_blended) ||
            !m_impl->Create2DPipeline(
                SDL_GPU_SAMPLECOUNT_1, m_impl->pipeline_2d)) {
            const std::string error = m_impl->last_error;
            m_impl->Cleanup();
            m_impl->last_error = error;
            return false;
        }

        m_impl->last_error.clear();
        return true;
    }

    bool Renderer::SupportsMSAASampleCount(
        SDL_GPUSampleCount sample_count) const noexcept
    {
        if (!m_impl || !m_impl->device || !m_impl->window ||
            !IsValidSampleCount(sample_count)) {
            return false;
        }
        const auto color_format =
            SDL_GetGPUSwapchainTextureFormat(m_impl->device, m_impl->window);
        return color_format != SDL_GPU_TEXTUREFORMAT_INVALID &&
               SDL_GPUTextureSupportsSampleCount(
                   m_impl->device, color_format, sample_count) &&
               SDL_GPUTextureSupportsSampleCount(
                   m_impl->device, SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
                   sample_count);
    }

    bool Renderer::SetMSAASampleCount(SDL_GPUSampleCount sample_count)
    {
        if (!m_impl || !m_impl->device || !m_impl->pipeline_3d ||
            !m_impl->pipeline_3d_alpha_blended || !m_impl->pipeline_2d) {
            if (m_impl) {
                m_impl->last_error =
                    "MSAA settings require an initialized renderer.";
            }
            return false;
        }
        if (m_impl->command_buffer) {
            m_impl->last_error =
                "MSAA settings cannot change during an active frame.";
            return false;
        }
        if (!IsValidSampleCount(sample_count) ||
            !SupportsMSAASampleCount(sample_count)) {
            m_impl->last_error =
                "The requested MSAA sample count is unsupported by the "
                "swapchain color or depth format.";
            return false;
        }
        if (m_impl->msaa_sample_count == sample_count) {
            m_impl->last_error.clear();
            return true;
        }

        SDL_GPUGraphicsPipeline* new_pipeline_3d = nullptr;
        SDL_GPUGraphicsPipeline* new_pipeline_3d_alpha_blended = nullptr;
        SDL_GPUGraphicsPipeline* new_pipeline_2d = nullptr;
        if (!m_impl->Create3DPipeline(
                sample_count, false, new_pipeline_3d)) {
            return false;
        }
        if (!m_impl->Create3DPipeline(
                sample_count, true, new_pipeline_3d_alpha_blended)) {
            SDL_ReleaseGPUGraphicsPipeline(
                m_impl->device, new_pipeline_3d);
            return false;
        }
        if (!m_impl->Create2DPipeline(sample_count, new_pipeline_2d)) {
            SDL_ReleaseGPUGraphicsPipeline(
                m_impl->device, new_pipeline_3d_alpha_blended);
            SDL_ReleaseGPUGraphicsPipeline(m_impl->device, new_pipeline_3d);
            return false;
        }

        int drawable_width = 0;
        int drawable_height = 0;
        if (!SDL_GetWindowSizeInPixels(
                m_impl->window, &drawable_width, &drawable_height)) {
            m_impl->last_error = "Could not query drawable size for MSAA targets: ";
            m_impl->last_error += SDL_GetError();
            SDL_ReleaseGPUGraphicsPipeline(m_impl->device, new_pipeline_2d);
            SDL_ReleaseGPUGraphicsPipeline(
                m_impl->device, new_pipeline_3d_alpha_blended);
            SDL_ReleaseGPUGraphicsPipeline(m_impl->device, new_pipeline_3d);
            return false;
        }
        const auto previous_sample_count = m_impl->msaa_sample_count;
        m_impl->msaa_sample_count = sample_count;
        if (drawable_width > 0 && drawable_height > 0 &&
            !m_impl->EnsureRenderTargets(
                static_cast<Uint32>(drawable_width),
                static_cast<Uint32>(drawable_height))) {
            m_impl->msaa_sample_count = previous_sample_count;
            SDL_ReleaseGPUGraphicsPipeline(m_impl->device, new_pipeline_2d);
            SDL_ReleaseGPUGraphicsPipeline(
                m_impl->device, new_pipeline_3d_alpha_blended);
            SDL_ReleaseGPUGraphicsPipeline(m_impl->device, new_pipeline_3d);
            return false;
        }

        auto* old_pipeline_3d = m_impl->pipeline_3d;
        auto* old_pipeline_3d_alpha_blended =
            m_impl->pipeline_3d_alpha_blended;
        auto* old_pipeline_2d = m_impl->pipeline_2d;
        m_impl->pipeline_3d = new_pipeline_3d;
        m_impl->pipeline_3d_alpha_blended =
            new_pipeline_3d_alpha_blended;
        m_impl->pipeline_2d = new_pipeline_2d;
        SDL_ReleaseGPUGraphicsPipeline(m_impl->device, old_pipeline_3d);
        SDL_ReleaseGPUGraphicsPipeline(
            m_impl->device, old_pipeline_3d_alpha_blended);
        SDL_ReleaseGPUGraphicsPipeline(m_impl->device, old_pipeline_2d);
        m_impl->last_error.clear();
        return true;
    }

    SDL_GPUSampleCount Renderer::GetMSAASampleCount() const noexcept
    {
        return m_impl ? m_impl->msaa_sample_count : SDL_GPU_SAMPLECOUNT_1;
    }

    FrameResult Renderer::BeginFrame()
    {
        return BeginFrame({});
    }

    FrameResult Renderer::BeginFrame(
        const std::function<bool(SDL_GPUCommandBuffer*)>& pre_render_callback)
    {
        if (!IsInitialized()) {
            m_impl->last_error = "Renderer is not initialized.";
            return FrameResult::Error;
        }
        if (m_impl->command_buffer) {
            m_impl->last_error = "A frame is already in progress.";
            return FrameResult::Error;
        }

        m_impl->last_error.clear();
        m_impl->command_buffer = SDL_AcquireGPUCommandBuffer(m_impl->device);
        if (!m_impl->command_buffer) {
            m_impl->last_error = "GPU command buffer acquisition failed: ";
            m_impl->last_error += SDL_GetError();
            return FrameResult::Error;
        }

        Uint32 width = 0;
        Uint32 height = 0;
        if (!SDL_AcquireGPUSwapchainTexture(
                m_impl->command_buffer,
                m_impl->window,
                &m_impl->swapchain_texture,
                &width,
                &height)) {
            m_impl->last_error = "Swapchain texture acquisition failed: ";
            m_impl->last_error += SDL_GetError();
            SDL_CancelGPUCommandBuffer(m_impl->command_buffer);
            m_impl->command_buffer = nullptr;
            m_impl->swapchain_texture = nullptr;
            return FrameResult::Error;
        }

        if (!m_impl->swapchain_texture) {
            SDL_CancelGPUCommandBuffer(m_impl->command_buffer);
            m_impl->command_buffer = nullptr;
            m_impl->swapchain_texture = nullptr;
            return FrameResult::Skipped;
        }
        if (width == 0 || height == 0) {
            m_impl->last_error = "SDL_GPU acquired a swapchain texture with invalid dimensions.";
            SDL_SubmitGPUCommandBuffer(m_impl->command_buffer);
            m_impl->command_buffer = nullptr;
            m_impl->swapchain_texture = nullptr;
            return FrameResult::Error;
        }
        m_impl->frame_width = width;
        m_impl->frame_height = height;
        if (!m_impl->EnsureRenderTargets(width, height)) {
            SDL_SubmitGPUCommandBuffer(m_impl->command_buffer);
            m_impl->command_buffer = nullptr;
            m_impl->swapchain_texture = nullptr;
            return FrameResult::Error;
        }
        if (pre_render_callback &&
            !pre_render_callback(m_impl->command_buffer)) {
            m_impl->last_error = "The pre-render callback reported a failure.";
            SDL_CancelGPUCommandBuffer(m_impl->command_buffer);
            m_impl->command_buffer = nullptr;
            m_impl->swapchain_texture = nullptr;
            return FrameResult::Error;
        }

        SDL_GPUColorTargetInfo color_target{};
        const bool multisampled =
            m_impl->msaa_sample_count != SDL_GPU_SAMPLECOUNT_1;
        color_target.texture = multisampled
            ? m_impl->multisample_color_texture
            : m_impl->swapchain_texture;
        color_target.clear_color = {
            m_impl->clear_color.r,
            m_impl->clear_color.g,
            m_impl->clear_color.b,
            m_impl->clear_color.a
        };
        color_target.load_op = SDL_GPU_LOADOP_CLEAR;
        color_target.store_op = multisampled
            ? SDL_GPU_STOREOP_RESOLVE
            : SDL_GPU_STOREOP_STORE;
        color_target.resolve_texture =
            multisampled ? m_impl->swapchain_texture : nullptr;

        SDL_GPUDepthStencilTargetInfo depth_target{};
        depth_target.texture = m_impl->depth_texture;
        depth_target.clear_depth = 1.0f;
        depth_target.load_op = SDL_GPU_LOADOP_CLEAR;
        depth_target.store_op = SDL_GPU_STOREOP_DONT_CARE;
        depth_target.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        depth_target.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        depth_target.cycle = true;
        color_target.cycle = multisampled;

        m_impl->render_pass = SDL_BeginGPURenderPass(
            m_impl->command_buffer,
            &color_target,
            1,
            &depth_target
        );
        if (!m_impl->render_pass) {
            m_impl->last_error = "GPU render pass creation failed: ";
            m_impl->last_error += SDL_GetError();
            SDL_SubmitGPUCommandBuffer(m_impl->command_buffer);
            m_impl->command_buffer = nullptr;
            m_impl->swapchain_texture = nullptr;
            return FrameResult::Error;
        }

        m_impl->last_error.clear();
        m_impl->current_viewport = {
            0.0f,
            0.0f,
            static_cast<float>(width),
            static_cast<float>(height)};
        return FrameResult::Ready;
    }

    bool Renderer::SetViewport(const Viewport& viewport)
    {
        if (!m_impl->render_pass || !m_impl->command_buffer ||
            !std::isfinite(viewport.x) || !std::isfinite(viewport.y) ||
            !std::isfinite(viewport.width) || !std::isfinite(viewport.height) ||
            viewport.x < 0.0f || viewport.y < 0.0f ||
            viewport.width <= 0.0f || viewport.height <= 0.0f ||
            viewport.x + viewport.width > static_cast<float>(m_impl->frame_width) ||
            viewport.y + viewport.height > static_cast<float>(m_impl->frame_height)) {
            m_impl->last_error = "Viewport must be finite, positive, and inside the active frame.";
            return false;
        }
        const SDL_GPUViewport gpu_viewport{
            viewport.x,
            viewport.y,
            viewport.width,
            viewport.height,
            0.0f,
            1.0f
        };
        SDL_SetGPUViewport(m_impl->render_pass, &gpu_viewport);
        m_impl->current_viewport = viewport;
        m_impl->last_error.clear();
        return true;
    }

    bool Renderer::ResetViewport()
    {
        if (!m_impl || !m_impl->render_pass) {
            if (m_impl) {
                m_impl->last_error = "Viewport reset requires an active frame.";
            }
            return false;
        }
        return SetViewport({
            0.0f,
            0.0f,
            static_cast<float>(m_impl->frame_width),
            static_cast<float>(m_impl->frame_height)});
    }

    bool Renderer::RenderOverlay(
        const std::function<bool(SDL_GPUCommandBuffer*, SDL_GPURenderPass*)>& render_callback)
    {
        if (!m_impl || !m_impl->command_buffer || !m_impl->render_pass) {
            if (m_impl) {
                m_impl->last_error = "Overlay rendering requires an active frame.";
            }
            return false;
        }
        if (!render_callback) {
            m_impl->last_error = "Overlay rendering requires a valid callback.";
            return false;
        }
        if (m_impl->msaa_sample_count != SDL_GPU_SAMPLECOUNT_1) {
            SDL_EndGPURenderPass(m_impl->render_pass);
            m_impl->render_pass = nullptr;

            SDL_GPUColorTargetInfo overlay_target{};
            overlay_target.texture = m_impl->swapchain_texture;
            overlay_target.load_op = SDL_GPU_LOADOP_LOAD;
            overlay_target.store_op = SDL_GPU_STOREOP_STORE;
            m_impl->render_pass = SDL_BeginGPURenderPass(
                m_impl->command_buffer, &overlay_target, 1, nullptr);
            if (!m_impl->render_pass) {
                m_impl->last_error =
                    "Could not begin the post-resolve UI render pass: ";
                m_impl->last_error += SDL_GetError();
                return false;
            }
        }
        if (!render_callback(m_impl->command_buffer, m_impl->render_pass)) {
            m_impl->last_error = "The overlay render callback reported a failure.";
            return false;
        }
        m_impl->last_error.clear();
        return true;
    }

    MeshHandle Renderer::CreateMesh(std::span<const Vertex3D> vertices)
    {
        if (vertices.size() < 3 || vertices.size() % 3 != 0) {
            m_impl->last_error = "Triangle-list meshes require a multiple of three vertices.";
            return {};
        }
        if (vertices.size() > std::numeric_limits<Uint32>::max() / sizeof(Vertex3D)) {
            m_impl->last_error = "Mesh data exceeds SDL_GPU's supported buffer size.";
            return {};
        }
        glm::vec3 minimum{std::numeric_limits<float>::max()};
        glm::vec3 maximum{std::numeric_limits<float>::lowest()};
        for (const auto& vertex : vertices) {
            minimum = glm::min(minimum, vertex.position);
            maximum = glm::max(maximum, vertex.position);
        }
        const auto handle = m_impl->CreateMesh(
            std::as_bytes(vertices),
            static_cast<Uint32>(vertices.size()),
            false);
        if (handle) {
            m_impl->meshes[handle.index].bounds = {minimum, maximum};
        }
        return handle;
    }

    MeshHandle Renderer::CreateMesh2D(std::span<const Vertex2D> vertices)
    {
        if (vertices.size() < 3 || vertices.size() % 3 != 0) {
            m_impl->last_error = "2D triangle-list meshes require a multiple of three vertices.";
            return {};
        }
        if (vertices.size() > std::numeric_limits<Uint32>::max() / sizeof(Vertex2D)) {
            m_impl->last_error = "2D mesh data exceeds SDL_GPU's supported buffer size.";
            return {};
        }
        glm::vec2 minimum{std::numeric_limits<float>::max()};
        glm::vec2 maximum{std::numeric_limits<float>::lowest()};
        for (const auto& vertex : vertices) {
            minimum = glm::min(minimum, vertex.position);
            maximum = glm::max(maximum, vertex.position);
        }
        const auto handle = m_impl->CreateMesh(
            std::as_bytes(vertices),
            static_cast<Uint32>(vertices.size()),
            true);
        if (handle) {
            m_impl->meshes[handle.index].bounds = {
                {minimum, 0.0f}, {maximum, 0.0f}};
        }
        return handle;
    }

    TextureHandle Renderer::CreateTextureRGBA8(
        std::uint32_t width, std::uint32_t height,
        std::span<const std::byte> pixels)
    {
        return m_impl
            ? m_impl->CreateTexture(width, height, pixels)
            : TextureHandle{};
    }

    TextureHandle Renderer::CreateTextureFromPNG(
        std::span<const std::byte> png_data, bool generate_mipmaps)
    {
        if (!m_impl) {
            return {};
        }
        DecodedImage image;
        if (!DecodeImageAsset(
                ImageAssetFormat::PNG, png_data, image, m_impl->last_error)) {
            return {};
        }
        return m_impl->CreateTexture(
            image.width, image.height, image.rgba8,
            SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
            generate_mipmaps);
    }

    TextureHandle Renderer::CreateTextureFromJPEG(
        std::span<const std::byte> jpeg_data)
    {
        if (!m_impl) {
            return {};
        }
        DecodedImage image;
        if (!DecodeImageAsset(
                ImageAssetFormat::JPEG, jpeg_data, image, m_impl->last_error)) {
            return {};
        }
        return m_impl->CreateTexture(
            image.width, image.height, image.rgba8);
    }

    TextureHandle Renderer::CreateTextureFromKTX2(
        std::span<const std::byte> ktx2_data)
    {
        if (!m_impl) {
            return {};
        }
        DecodedImage image;
        if (!DecodeImageAsset(
                ImageAssetFormat::KTX2, ktx2_data, image, m_impl->last_error)) {
            return {};
        }
        return m_impl->CreateTexture(
            image.width, image.height, image.rgba8,
            image.srgb
                ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB
                : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM);
    }

    bool Renderer::DestroyMesh(MeshHandle mesh)
    {
        if (!m_impl || m_impl->command_buffer || !mesh ||
            mesh.index >= m_impl->meshes.size() ||
            !m_impl->meshes[mesh.index].vertex_buffer ||
            m_impl->meshes[mesh.index].generation != mesh.generation) {
            if (m_impl) {
                m_impl->last_error = "Invalid mesh handle or mesh destruction during a frame.";
            }
            return false;
        }

        auto& mesh_slot = m_impl->meshes[mesh.index];
        SDL_ReleaseGPUBuffer(m_impl->device, mesh_slot.vertex_buffer);
        mesh_slot.vertex_buffer = nullptr;
        mesh_slot.vertex_count = 0;
        mesh_slot.is_2d = false;
        mesh_slot.bounds = {};
        ++mesh_slot.generation;
        if (mesh_slot.generation == 0) {
            ++mesh_slot.generation;
        }
        m_impl->free_mesh_indices.push_back(mesh.index);
        m_impl->last_error.clear();
        return true;
    }

    bool Renderer::DestroyTexture(TextureHandle texture)
    {
        if (!m_impl || m_impl->command_buffer || !texture ||
            texture == m_impl->white_texture ||
            texture.index >= m_impl->textures.size() ||
            !m_impl->textures[texture.index].texture ||
            m_impl->textures[texture.index].generation != texture.generation) {
            if (m_impl) {
                m_impl->last_error =
                    "Invalid texture handle or texture destruction during a frame.";
            }
            return false;
        }
        auto& slot = m_impl->textures[texture.index];
        SDL_ReleaseGPUTexture(m_impl->device, slot.texture);
        slot.texture = nullptr;
        slot.width = 0;
        slot.height = 0;
        ++slot.generation;
        if (slot.generation == 0) {
            ++slot.generation;
        }
        m_impl->free_texture_indices.push_back(texture.index);
        m_impl->last_error.clear();
        return true;
    }

    bool Renderer::IsMeshValid(MeshHandle mesh) const noexcept
    {
        return m_impl && mesh && mesh.index < m_impl->meshes.size() &&
               m_impl->meshes[mesh.index].vertex_buffer &&
               m_impl->meshes[mesh.index].generation == mesh.generation;
    }

    bool Renderer::GetMeshBounds(
        MeshHandle mesh, MeshBounds& bounds) const noexcept
    {
        if (!IsMeshValid(mesh)) {
            return false;
        }
        bounds = m_impl->meshes[mesh.index].bounds;
        return true;
    }

    bool Renderer::IsTextureValid(TextureHandle texture) const noexcept
    {
        return m_impl && texture && texture.index < m_impl->textures.size() &&
               m_impl->textures[texture.index].texture &&
               m_impl->textures[texture.index].generation == texture.generation;
    }

    SDL_GPUTexture* Renderer::GetNativeTexture(
        TextureHandle texture) const noexcept
    {
        if (!IsTextureValid(texture)) {
            return nullptr;
        }
        return m_impl->textures[texture.index].texture;
    }

    bool Renderer::GetTextureDimensions(
        TextureHandle texture,
        std::uint32_t& width, std::uint32_t& height) const noexcept
    {
        if (!IsTextureValid(texture)) {
            return false;
        }
        const auto& texture_slot = m_impl->textures[texture.index];
        width = texture_slot.width;
        height = texture_slot.height;
        return true;
    }

    bool Renderer::DrawMesh(
        MeshHandle mesh,
        const glm::mat4& model_view_projection)
    {
        return DrawMesh(
            mesh, m_impl->white_texture, model_view_projection, false);
    }

    bool Renderer::DrawMesh(
        MeshHandle mesh,
        const glm::mat4& model_view_projection,
        bool alpha_blended)
    {
        return DrawMesh(
            mesh, m_impl->white_texture, model_view_projection,
            alpha_blended);
    }

    bool Renderer::DrawMesh(
        MeshHandle mesh, TextureHandle texture,
        const glm::mat4& model_view_projection,
        bool alpha_blended)
    {
        MeshDraw3DParameters parameters;
        parameters.model_view_projection = model_view_projection;
        parameters.alpha_blended = alpha_blended;
        return DrawMesh(mesh, texture, parameters);
    }

    bool Renderer::DrawMesh(
        MeshHandle mesh, const MeshDraw3DParameters& parameters)
    {
        return DrawMesh(mesh, m_impl->white_texture, parameters);
    }

    bool Renderer::DrawMesh(
        MeshHandle mesh, TextureHandle texture,
        const MeshDraw3DParameters& parameters)
    {
        if (!m_impl->render_pass || !m_impl->command_buffer) {
            m_impl->last_error = "DrawMesh must be called between BeginFrame and EndFrame.";
            return false;
        }
        if (!mesh || mesh.index >= m_impl->meshes.size() ||
            !m_impl->meshes[mesh.index].vertex_buffer ||
            m_impl->meshes[mesh.index].generation != mesh.generation ||
            m_impl->meshes[mesh.index].is_2d) {
            m_impl->last_error = "DrawMesh received an invalid mesh handle.";
            return false;
        }
        if (!IsTextureValid(texture)) {
            m_impl->last_error = "DrawMesh received an invalid texture handle.";
            return false;
        }

        const Impl::Mesh& mesh_data = m_impl->meshes[mesh.index];
        const SDL_GPUBufferBinding vertex_binding{mesh_data.vertex_buffer, 0};
        const SDL_GPUTextureSamplerBinding texture_binding{
            m_impl->textures[texture.index].texture, m_impl->mesh_sampler};
        SDL_BindGPUGraphicsPipeline(
            m_impl->render_pass,
            parameters.alpha_blended
                ? m_impl->pipeline_3d_alpha_blended
                : m_impl->pipeline_3d);
        SDL_BindGPUFragmentSamplers(
            m_impl->render_pass, 0, &texture_binding, 1);
        SceneUniforms scene_uniforms;
        scene_uniforms.model_view_projection =
            parameters.model_view_projection;
        scene_uniforms.model = parameters.model;
        const float model_determinant =
            glm::determinant(glm::mat3{parameters.model});
        if (std::isfinite(model_determinant) &&
            std::abs(model_determinant) > 1.0e-8f) {
            scene_uniforms.normal_matrix =
                glm::transpose(glm::inverse(parameters.model));
        }
        scene_uniforms.camera_position = glm::vec4{
            parameters.camera_position, 1.0f};
        SDL_PushGPUVertexUniformData(
            m_impl->command_buffer,
            0,
            &scene_uniforms,
            static_cast<Uint32>(sizeof(scene_uniforms))
        );
        LightUniforms light_uniforms;
        light_uniforms.direction_and_type = glm::vec4{
            parameters.light_direction,
            static_cast<float>(parameters.light_type)};
        light_uniforms.position = glm::vec4{
            parameters.light_position, 1.0f};
        light_uniforms.color_and_intensity = glm::vec4{
            parameters.light_color, parameters.light_intensity};
        SDL_PushGPUFragmentUniformData(
            m_impl->command_buffer,
            0,
            &light_uniforms,
            static_cast<Uint32>(sizeof(light_uniforms)));
        const SDL_GPUViewport viewport{
            m_impl->current_viewport.x,
            m_impl->current_viewport.y,
            m_impl->current_viewport.width,
            m_impl->current_viewport.height,
            0.0f,
            1.0f
        };
        SDL_SetGPUViewport(m_impl->render_pass, &viewport);
        SDL_BindGPUVertexBuffers(m_impl->render_pass, 0, &vertex_binding, 1);
        SDL_DrawGPUPrimitives(m_impl->render_pass, mesh_data.vertex_count, 1, 0, 0);
        return true;
    }

    bool Renderer::DrawMesh2D(MeshHandle mesh, const glm::mat4& projection)
    {
        return DrawMesh2D(
            mesh, m_impl->white_texture, glm::vec4{1.0f},
            glm::vec4{0.0f, 0.0f, 1.0f, 1.0f}, projection);
    }

    bool Renderer::DrawMesh2D(
        MeshHandle mesh, TextureHandle texture, const glm::vec4& tint,
        const glm::mat4& projection)
    {
        return DrawMesh2D(
            mesh, texture, tint, glm::vec4{0.0f, 0.0f, 1.0f, 1.0f},
            projection);
    }

    bool Renderer::DrawMesh2D(
        MeshHandle mesh, TextureHandle texture, const glm::vec4& tint,
        const glm::vec4& texture_region, const glm::mat4& projection)
    {
        if (!m_impl->render_pass || !m_impl->command_buffer) {
            m_impl->last_error = "DrawMesh2D must be called between BeginFrame and EndFrame.";
            return false;
        }
        if (!mesh || mesh.index >= m_impl->meshes.size() ||
            !m_impl->meshes[mesh.index].vertex_buffer ||
            m_impl->meshes[mesh.index].generation != mesh.generation ||
            !m_impl->meshes[mesh.index].is_2d) {
            m_impl->last_error = "DrawMesh2D received an invalid 2D mesh handle.";
            return false;
        }
        if (!IsTextureValid(texture)) {
            m_impl->last_error = "DrawMesh2D received an invalid texture handle.";
            return false;
        }
        if (!std::isfinite(tint.r) || !std::isfinite(tint.g) ||
            !std::isfinite(tint.b) || !std::isfinite(tint.a)) {
            m_impl->last_error = "DrawMesh2D tint must contain finite values.";
            return false;
        }
        if (!std::isfinite(texture_region.x) ||
            !std::isfinite(texture_region.y) ||
            !std::isfinite(texture_region.z) ||
            !std::isfinite(texture_region.w) ||
            texture_region.z <= 0.0f || texture_region.w <= 0.0f) {
            m_impl->last_error =
                "DrawMesh2D texture region must be finite and positive.";
            return false;
        }

        const Impl::Mesh& mesh_data = m_impl->meshes[mesh.index];
        const SDL_GPUBufferBinding vertex_binding{mesh_data.vertex_buffer, 0};
        const SDL_GPUTextureSamplerBinding texture_binding{
            m_impl->textures[texture.index].texture, m_impl->sprite_sampler};
        SDL_BindGPUGraphicsPipeline(m_impl->render_pass, m_impl->pipeline_2d);
        SDL_BindGPUFragmentSamplers(m_impl->render_pass, 0, &texture_binding, 1);
        const SpriteUniforms sprite_uniforms{
            tint, texture_region};
        SDL_PushGPUFragmentUniformData(
            m_impl->command_buffer, 0, &sprite_uniforms,
            static_cast<Uint32>(sizeof(sprite_uniforms)));
        SDL_PushGPUVertexUniformData(
            m_impl->command_buffer,
            0,
            &projection,
            static_cast<Uint32>(sizeof(projection))
        );
        const SDL_GPUViewport viewport{
            m_impl->current_viewport.x,
            m_impl->current_viewport.y,
            m_impl->current_viewport.width,
            m_impl->current_viewport.height,
            0.0f,
            1.0f
        };
        SDL_SetGPUViewport(m_impl->render_pass, &viewport);
        SDL_BindGPUVertexBuffers(m_impl->render_pass, 0, &vertex_binding, 1);
        SDL_DrawGPUPrimitives(m_impl->render_pass, mesh_data.vertex_count, 1, 0, 0);
        return true;
    }

    bool Renderer::EndFrame()
    {
        if (!m_impl->command_buffer || !m_impl->render_pass) {
            m_impl->last_error = "No frame is currently in progress.";
            return false;
        }

        SDL_EndGPURenderPass(m_impl->render_pass);
        m_impl->render_pass = nullptr;

        SDL_GPUCommandBuffer* command_buffer = m_impl->command_buffer;
        m_impl->command_buffer = nullptr;
        m_impl->swapchain_texture = nullptr;

        if (!SDL_SubmitGPUCommandBuffer(command_buffer)) {
            m_impl->last_error = "GPU command buffer submission failed: ";
            m_impl->last_error += SDL_GetError();
            return false;
        }

        m_impl->last_error.clear();
        return true;
    }

    void Renderer::Shutdown()
    {
        if (m_impl) {
            m_impl->Cleanup();
            m_impl->last_error.clear();
        }
    }

    bool Renderer::IsInitialized() const
    {
        return m_impl && m_impl->window && m_impl->device;
    }

    std::uint32_t Renderer::GetWindowID() const
    {
        return IsInitialized() ? SDL_GetWindowID(m_impl->window) : 0;
    }

    SDL_Window* Renderer::GetNativeWindow() const noexcept
    {
        return m_impl ? m_impl->window : nullptr;
    }

    SDL_GPUDevice* Renderer::GetNativeDevice() const noexcept
    {
        return m_impl ? m_impl->device : nullptr;
    }

    SDL_GPUTextureFormat Renderer::GetSwapchainFormat() const noexcept
    {
        if (!m_impl || !m_impl->device || !m_impl->window) {
            return SDL_GPU_TEXTUREFORMAT_INVALID;
        }
        return SDL_GetGPUSwapchainTextureFormat(m_impl->device, m_impl->window);
    }

    bool Renderer::GetDrawableSize(std::uint32_t& width, std::uint32_t& height) const noexcept
    {
        if (!m_impl || !m_impl->window) {
            width = 0;
            height = 0;
            return false;
        }
        int drawable_width = 0;
        int drawable_height = 0;
        if (!SDL_GetWindowSizeInPixels(m_impl->window, &drawable_width, &drawable_height) ||
            drawable_width <= 0 || drawable_height <= 0) {
            width = 0;
            height = 0;
            return false;
        }
        width = static_cast<std::uint32_t>(drawable_width);
        height = static_cast<std::uint32_t>(drawable_height);
        return true;
    }

    const std::string& Renderer::GetLastError() const
    {
        return m_impl->last_error;
    }

    const std::string& Renderer::GetGPUDriverName() const
    {
        return m_impl->gpu_driver_name;
    }

    void Renderer::SetClearColor(const glm::vec4& color)
    {
        m_impl->clear_color = color;
    }

} // namespace Stratium::Graphics
