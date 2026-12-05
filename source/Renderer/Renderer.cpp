// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Renderer.h"
#include "Shaders.h"
#include "Core/Logger.h"
#include "Engine/Assets.h"

#include <filesystem>
#include <algorithm>

namespace Sandbox3D::Renderer
{
    void Renderer::Initialise(
        IDXGIFactory6* factory,
        ID3D12Device* device,
        ID3D12CommandQueue* commandQueue,
        HWND hwnd,
        uint32_t width,
        uint32_t height,
        const std::wstring& gpuDescription
    )
    {
        InitialiseInternal(factory, device, commandQueue, hwnd, width, height, gpuDescription, /* offscreen = */ false);
    }

    void Renderer::InitialiseOffscreen(
        IDXGIFactory6* factory,
        ID3D12Device* device,
        ID3D12CommandQueue* commandQueue,
        uint32_t width,
        uint32_t height,
        const std::wstring& gpuDescription
    )
    {
        InitialiseInternal(factory, device, commandQueue, nullptr, width, height, gpuDescription, /* offscreen = */ true);
    }

    void Renderer::InitialiseInternal(
        IDXGIFactory6* factory,
        ID3D12Device* device,
        ID3D12CommandQueue* commandQueue,
        HWND hwnd,
        uint32_t width,
        uint32_t height,
        const std::wstring& gpuDescription,
        bool offscreen
    )
    {
        m_width         = width;
        m_height        = height;
        m_hwnd          = hwnd;
        m_offscreenMode = offscreen;
        m_offscreenFrameIndex = 0;
        m_lastCompletedOffscreenIndex = 0;

        if (!gpuDescription.empty())
        {
            const int sizeNeeded = WideCharToMultiByte(
                CP_UTF8,
                0,
                gpuDescription.data(),
                static_cast<int>(gpuDescription.size()),
                nullptr,
                0,
                nullptr,
                nullptr
            );
            if (sizeNeeded > 0)
            {
                m_gpuName.resize(sizeNeeded);
                WideCharToMultiByte(
                    CP_UTF8,
                    0,
                    gpuDescription.data(),
                    static_cast<int>(gpuDescription.size()),
                    m_gpuName.data(),
                    sizeNeeded,
                    nullptr,
                    nullptr
                );
            }
        }

        if (device && factory)
        {
            const LUID adapterLuid = device->GetAdapterLuid();
            ComPtr<IDXGIAdapter1> adapter1;
            for (UINT i = 0; SUCCEEDED(factory->EnumAdapterByLuid(adapterLuid, IID_PPV_ARGS(&adapter1))); ++i)
            {
                adapter1.As(&m_dxgiAdapter);
                break;
            }
        }

        // Initialise SwapChain (or offscreen render target) & CommandContext
        if (m_offscreenMode)
        {
            CreateOffscreenTarget(device);
        }
        else
        {
            m_swapChain.Initialise(factory, device, commandQueue, hwnd, m_width, m_height);
        }
        m_commandContext.Initialise(device);

        // Initialise off-screen multisampled linear HDR frame buffer
        constexpr DXGI_FORMAT hdrFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
        m_frameBuffer.Initialise(
            device,
            m_width,
            m_height,
            hdrFormat,
            DXGI_FORMAT_D32_FLOAT,
            4,
            m_clearColor
        );

        if (!m_offscreenMode && Engine::Assets::IsInitialised())
        {
            (void)Engine::Assets::RefreshShadersFromCache();
        }

        BuildShaderPipelines(device);
        m_observedShaderGeneration = Engine::Assets::IsInitialised() ? Engine::Assets::GetShaderGeneration() : 0ull;

        // Initialise Dynamic Constant Buffer Ring Allocator, Orientation Gizmo, and Diagnostic Text Overlay
        m_dynamicConstantBuffer.Initialise(device, DynamicUploadBuffer::DefaultPageSize, SwapChain::BufferCount);
        m_gizmoMesh = Mesh::CreateCoordinateAxes(device);

        m_debugOverlay = std::make_unique<Engine::DebugOverlay>();
        m_debugOverlay->Initialise(device);

        // Initialise Cascaded Directional Shadows (CSM) resources and pipeline state
        m_cascadedShadowMap.Initialise(device, m_pipelineState.GetRootSignature());

        // Initialise terrain PBR textures and GPU descriptor tables
        InitialiseTextureResources(device, commandQueue);

        m_lastFrameTime = std::chrono::high_resolution_clock::now();
        m_smoothedFps   = 120.0f;
        m_smoothedFrameTimeMs = 8.33f;
        m_fpsTimeAccumulator  = 0.0f;
        m_fpsFrameCount       = 0;

        m_camera->UpdateAspectRatio(static_cast<float>(m_width) / static_cast<float>(m_height));

        m_isInitialised = true;
    }

    void Renderer::BuildShaderPipelines(ID3D12Device* device)
    {
        if (!device)
        {
            return;
        }

        constexpr DXGI_FORMAT hdrFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;

        // Resolves shader bytecode via Engine::Assets (shared across renderers and .3da archives), falling back to loose compilation when uninitialised
        const auto tryLoadShaderStage = [](std::string_view shaderPath, const char* entryPoint, ShaderStage stage, Shader& outShader) -> bool
        {
            if (Engine::Assets::IsInitialised())
            {
                const auto handle = Engine::Assets::LoadShader(shaderPath, entryPoint, stage);
                if (const Shader* cached = Engine::Assets::TryGet(handle))
                {
                    outShader.LoadFromBytecode(cached->GetBlob());
                    return outShader.GetBufferSize() > 0;
                }
                if (Engine::Assets::GetOperatingMode() == Engine::AssetOperatingMode::Exported)
                {
                    return false;
                }
            }

            const std::filesystem::path diskPath(shaderPath);
            if (std::filesystem::exists(diskPath))
            {
                outShader.CompileFromFile(diskPath, entryPoint, stage);
                return outShader.GetBufferSize() > 0;
            }
            return false;
        };

        // Initialise combined shader pipelines (1 file per material containing VSMain and PSMain)
        // StandardPBR mesh shader (source/Shaders/StandardPBR.hlsl)
        Shader standardVs;
        Shader standardPs;
        constexpr std::string_view standardPath = "source/Shaders/StandardPBR.hlsl";
        if (!tryLoadShaderStage(standardPath, "VSMain", ShaderStage::Vertex, standardVs) ||
            !tryLoadShaderStage(standardPath, "PSMain", ShaderStage::Pixel, standardPs))
        {
            const std::string standardSource = std::string(s_embeddedSceneBuffers) + s_embeddedVertexShaderStage + s_embeddedStandardPixelStage;
            standardVs.CompileFromSource(standardSource, "EmbeddedStandardPBR.hlsl", "VSMain", ShaderStage::Vertex);
            standardPs.CompileFromSource(standardSource, "EmbeddedStandardPBR.hlsl", "PSMain", ShaderStage::Pixel);
        }

        // Initialise primary root signature and StandardPBR PipelineState
        m_pipelineState.Initialise(
            device,
            standardVs,
            standardPs,
            hdrFormat,
            DXGI_FORMAT_D32_FLOAT,
            m_frameBuffer.GetSampleCount(),
            0,
            /* depthWrite = */ true,
            D3D12_COMPARISON_FUNC_GREATER_EQUAL
        );

        // Depth-only pre-pass vertex shader (source/Shaders/DepthOnlyPass.hlsl)
        Shader depthOnlyVs;
        constexpr std::string_view depthOnlyPath = "source/Shaders/DepthOnlyPass.hlsl";
        if (!tryLoadShaderStage(depthOnlyPath, "VSMain", ShaderStage::Vertex, depthOnlyVs))
        {
            const std::string depthOnlySource = std::string(s_embeddedSceneBuffers) + s_embeddedDepthOnlyPassVertexStage;
            depthOnlyVs.CompileFromSource(depthOnlySource, "EmbeddedDepthOnlyPass.hlsl", "VSMain", ShaderStage::Vertex);
        }

        m_depthPipelineState.InitialiseDepthOnly(
            device,
            m_pipelineState.GetRootSignature(),
            depthOnlyVs,
            DXGI_FORMAT_D32_FLOAT,
            m_frameBuffer.GetSampleCount(),
            0,
            D3D12_COMPARISON_FUNC_GREATER_EQUAL
        );

        // Secondary Terrain shader (source/Shaders/Terrain.hlsl) retained until deprecated
        Shader terrainVs;
        Shader terrainPs;
        constexpr std::string_view terrainPath = "source/Shaders/Terrain.hlsl";
        if (!tryLoadShaderStage(terrainPath, "VSMain", ShaderStage::Vertex, terrainVs) ||
            !tryLoadShaderStage(terrainPath, "PSMain", ShaderStage::Pixel, terrainPs))
        {
            const std::string terrainSource = std::string(s_embeddedSceneBuffers) + s_embeddedVertexShaderStage + s_embeddedTerrainPixelStage;
            terrainVs.CompileFromSource(terrainSource, "EmbeddedTerrain.hlsl", "VSMain", ShaderStage::Vertex);
            terrainPs.CompileFromSource(terrainSource, "EmbeddedTerrain.hlsl", "PSMain", ShaderStage::Pixel);
        }

        PipelineState terrainPso;
        terrainPso.Initialise(
            device,
            m_pipelineState.GetRootSignature(),
            terrainVs,
            terrainPs,
            hdrFormat,
            DXGI_FORMAT_D32_FLOAT,
            m_frameBuffer.GetSampleCount(),
            0,
            /* depthWrite = */ true,
            D3D12_COMPARISON_FUNC_GREATER_EQUAL
        );
        m_pipelineStates.insert_or_assign("Terrain", std::move(terrainPso));

        // Unlit mesh shader (source/Shaders/Unlit.hlsl)
        Shader unlitVs;
        Shader unlitPs;
        constexpr std::string_view unlitPath = "source/Shaders/Unlit.hlsl";
        if (!tryLoadShaderStage(unlitPath, "VSMain", ShaderStage::Vertex, unlitVs) ||
            !tryLoadShaderStage(unlitPath, "PSMain", ShaderStage::Pixel, unlitPs))
        {
            const std::string unlitSource = std::string(s_embeddedSceneBuffers) + s_embeddedVertexShaderStage + s_embeddedUnlitPixelStage;
            unlitVs.CompileFromSource(unlitSource, "EmbeddedUnlit.hlsl", "VSMain", ShaderStage::Vertex);
            unlitPs.CompileFromSource(unlitSource, "EmbeddedUnlit.hlsl", "PSMain", ShaderStage::Pixel);
        }

        // Post-tonemap unlit overlay mesh shader (source/Shaders/Unlit.hlsl): always-on-top wireframe and translucent boundary planes
        m_unlitPipelineState.Initialise(
            device,
            m_pipelineState.GetRootSignature(),
            unlitVs,
            unlitPs,
            SwapChain::BackBufferFormat,
            DXGI_FORMAT_UNKNOWN,
            1,
            0,
            /* depthWrite = */ false,
            D3D12_COMPARISON_FUNC_ALWAYS,
            D3D12_CULL_MODE_NONE
        );

        // Post-tonemap orientation gizmo shader (source/Shaders/Unlit.hlsl): self-occluding with Reverse-Z depth testing
        m_gizmoPipelineState.Initialise(
            device,
            m_pipelineState.GetRootSignature(),
            unlitVs,
            unlitPs,
            SwapChain::BackBufferFormat,
            DXGI_FORMAT_D32_FLOAT,
            1,
            0,
            /* depthWrite = */ true,
            D3D12_COMPARISON_FUNC_GREATER_EQUAL,
            D3D12_CULL_MODE_NONE
        );

        // Post-tonemap 2D diagnostic overlay pipeline targeting the single-sampled swap chain back buffer
        m_overlayPipelineState.Initialise(
            device,
            m_pipelineState.GetRootSignature(),
            unlitVs,
            unlitPs,
            SwapChain::BackBufferFormat,
            DXGI_FORMAT_UNKNOWN,
            1,
            0,
            /* depthWrite = */ false,
            D3D12_COMPARISON_FUNC_ALWAYS,
            D3D12_CULL_MODE_NONE
        );

        // Sky dome / celestial raymarching shader (source/Shaders/Sky.hlsl)
        Shader skyVs;
        Shader skyPs;
        constexpr std::string_view skyPath = "source/Shaders/Sky.hlsl";
        (void)tryLoadShaderStage(skyPath, "VSMain", ShaderStage::Vertex, skyVs);
        (void)tryLoadShaderStage(skyPath, "PSMain", ShaderStage::Pixel, skyPs);

        if (skyVs.GetBufferSize() > 0 && skyPs.GetBufferSize() > 0)
        {
            // Reverse-Z sky pass: tests for depth >= 0.0 (un-occluded background pixels) with zero depth writing
            m_skyPipelineState.Initialise(
                device,
                m_pipelineState.GetRootSignature(),
                skyVs,
                skyPs,
                hdrFormat,
                DXGI_FORMAT_D32_FLOAT,
                m_frameBuffer.GetSampleCount(),
                0,
                /* depthWrite = */ false,
                D3D12_COMPARISON_FUNC_GREATER_EQUAL,
                D3D12_CULL_MODE_NONE
            );
        }

        // Centralised HDR post-processing and tone reproduction shader (source/Shaders/PostProcess.hlsl)
        Shader postProcessVs;
        Shader postProcessPs;
        Shader bloomPrefilterPs;
        Shader bloomDownsamplePs;
        Shader bloomUpsamplePs;
        Shader luminanceMeterPs;
        Shader exposureAdaptPs;
        constexpr std::string_view postProcessPath = "source/Shaders/PostProcess.hlsl";
        if (tryLoadShaderStage(postProcessPath, "VSMain", ShaderStage::Vertex, postProcessVs) &&
            tryLoadShaderStage(postProcessPath, "PSMain", ShaderStage::Pixel, postProcessPs))
        {
            (void)tryLoadShaderStage(postProcessPath, "BloomPrefilterPS", ShaderStage::Pixel, bloomPrefilterPs);
            (void)tryLoadShaderStage(postProcessPath, "BloomDownsamplePS", ShaderStage::Pixel, bloomDownsamplePs);
            (void)tryLoadShaderStage(postProcessPath, "BloomUpsamplePS", ShaderStage::Pixel, bloomUpsamplePs);
            (void)tryLoadShaderStage(postProcessPath, "LuminanceMeterPS", ShaderStage::Pixel, luminanceMeterPs);
            (void)tryLoadShaderStage(postProcessPath, "ExposureAdaptPS", ShaderStage::Pixel, exposureAdaptPs);
        }
        else
        {
            const std::string postProcessSource = std::string(s_embeddedSceneBuffers) + s_embeddedPostProcessVertexStage + s_embeddedPostProcessPixelStage;
            postProcessVs.CompileFromSource(postProcessSource, "EmbeddedPostProcess.hlsl", "VSMain", ShaderStage::Vertex);
            postProcessPs.CompileFromSource(postProcessSource, "EmbeddedPostProcess.hlsl", "PSMain", ShaderStage::Pixel);
        }

        m_postProcessPipelineState.Initialise(
            device,
            m_pipelineState.GetRootSignature(),
            postProcessVs,
            postProcessPs,
            SwapChain::BackBufferFormat,
            DXGI_FORMAT_UNKNOWN,
            1,
            0,
            /* depthWrite = */ false,
            D3D12_COMPARISON_FUNC_ALWAYS,
            D3D12_CULL_MODE_NONE
        );

        if (bloomPrefilterPs.GetBufferSize() > 0 && bloomDownsamplePs.GetBufferSize() > 0 && bloomUpsamplePs.GetBufferSize() > 0)
        {
            m_bloomPrefilterPipelineState.Initialise(
                device,
                m_pipelineState.GetRootSignature(),
                postProcessVs,
                bloomPrefilterPs,
                hdrFormat,
                DXGI_FORMAT_UNKNOWN,
                1,
                0,
                /* depthWrite = */ false,
                D3D12_COMPARISON_FUNC_ALWAYS,
                D3D12_CULL_MODE_NONE,
                /* additiveBlend = */ false
            );

            m_bloomDownsamplePipelineState.Initialise(
                device,
                m_pipelineState.GetRootSignature(),
                postProcessVs,
                bloomDownsamplePs,
                hdrFormat,
                DXGI_FORMAT_UNKNOWN,
                1,
                0,
                /* depthWrite = */ false,
                D3D12_COMPARISON_FUNC_ALWAYS,
                D3D12_CULL_MODE_NONE,
                /* additiveBlend = */ false
            );

            m_bloomUpsamplePipelineState.Initialise(
                device,
                m_pipelineState.GetRootSignature(),
                postProcessVs,
                bloomUpsamplePs,
                hdrFormat,
                DXGI_FORMAT_UNKNOWN,
                1,
                0,
                /* depthWrite = */ false,
                D3D12_COMPARISON_FUNC_ALWAYS,
                D3D12_CULL_MODE_NONE,
                /* additiveBlend = */ true
            );
        }

        if (luminanceMeterPs.GetBufferSize() > 0 && exposureAdaptPs.GetBufferSize() > 0)
        {
            m_luminanceMeterPipelineState.Initialise(
                device,
                m_pipelineState.GetRootSignature(),
                postProcessVs,
                luminanceMeterPs,
                DXGI_FORMAT_R16G16_FLOAT,
                DXGI_FORMAT_UNKNOWN,
                1,
                0,
                /* depthWrite = */ false,
                D3D12_COMPARISON_FUNC_ALWAYS,
                D3D12_CULL_MODE_NONE,
                /* additiveBlend = */ false
            );

            m_exposureAdaptPipelineState.Initialise(
                device,
                m_pipelineState.GetRootSignature(),
                postProcessVs,
                exposureAdaptPs,
                DXGI_FORMAT_R32_FLOAT,
                DXGI_FORMAT_UNKNOWN,
                1,
                0,
                /* depthWrite = */ false,
                D3D12_COMPARISON_FUNC_ALWAYS,
                D3D12_CULL_MODE_NONE,
                /* additiveBlend = */ false
            );
        }

        constexpr std::string_view selectionOutlinePath = "source/Shaders/EditorSelectionOutline.hlsl";
        if (m_offscreenMode)
        {
            Shader selectionOutlineVs;
            Shader selectionMaskPs;
            Shader selectionOutlinePs;
            const bool loadedSelectionShaders =
                tryLoadShaderStage(selectionOutlinePath, "VSMain", ShaderStage::Vertex, selectionOutlineVs) &&
                tryLoadShaderStage(selectionOutlinePath, "SelectionMaskPS", ShaderStage::Pixel, selectionMaskPs) &&
                tryLoadShaderStage(selectionOutlinePath, "SelectionOutlinePS", ShaderStage::Pixel, selectionOutlinePs);

            if (loadedSelectionShaders)
            {
                m_selectionMaskPipelineState.Initialise(
                    device,
                    m_pipelineState.GetRootSignature(),
                    standardVs,
                    selectionMaskPs,
                    DXGI_FORMAT_R8_UNORM,
                    DXGI_FORMAT_UNKNOWN,
                    m_frameBuffer.GetSampleCount(),
                    0,
                    /* depthWrite = */ false,
                    D3D12_COMPARISON_FUNC_ALWAYS,
                    D3D12_CULL_MODE_NONE,
                    /* additiveBlend = */ false
                );

                m_selectionOutlinePipelineState.Initialise(
                    device,
                    m_pipelineState.GetRootSignature(),
                    selectionOutlineVs,
                    selectionOutlinePs,
                    SwapChain::BackBufferFormat,
                    DXGI_FORMAT_UNKNOWN,
                    1,
                    0,
                    /* depthWrite = */ false,
                    D3D12_COMPARISON_FUNC_ALWAYS,
                    D3D12_CULL_MODE_NONE,
                    /* additiveBlend = */ false
                );
            }
        }
    }

    void Renderer::Shutdown(ID3D12CommandQueue* commandQueue) noexcept
    {
        if (!m_isInitialised)
        {
            return;
        }

        // Wait for all in-flight GPU work referencing this renderer's resources before releasing them
        m_commandContext.Shutdown(commandQueue);

        s_initialised = false;

        if (m_debugOverlay)
        {
            m_debugOverlay->Shutdown();
            m_debugOverlay.reset();
        }

        m_cascadedShadowMap.Shutdown();
        m_skyboxTextureHandle = Engine::AssetHandle<Texture>::Invalid();
        m_skyboxTexture.reset();
        for (auto& mip : m_bloomMips)
        {
            mip.texture.Reset();
            mip.width = 0;
            mip.height = 0;
        }
        m_luminanceMeterTexture.Reset();
        m_exposureTarget.Reset();
        m_exposureHistory.Reset();
        m_selectionMaskMsaaTexture.Reset();
        m_selectionMaskTexture.Reset();
        m_selectionMeshHandle = Engine::AssetHandle<Mesh>::Invalid();
        m_selectionMesh.reset();
        m_gizmoDepthBuffer.Reset();
        m_gizmoDsvHeap.Reset();
        m_bloomRtvHeap.Reset();
        m_materialTextureBindings.clear();
        m_nextMaterialSrvSlot = 51;
        m_defaultWhiteTexture.reset();
        m_defaultFlatNormalTexture.reset();
        m_srvHeap.Reset();
        m_dynamicConstantBuffer.Shutdown();
        m_gizmoMesh.reset();
        m_frameBuffer.Shutdown();
        for (auto& target : m_offscreenTargets)
        {
            target.Reset();
        }
        m_offscreenRtvHeap.Reset();
        if (!m_offscreenMode)
        {
            m_swapChain.Shutdown();
        }
        m_renderQueue.Clear();
        m_camera = &m_fallbackCamera;
        m_pipelineState = {};
        m_depthPipelineState = {};
        m_skyPipelineState = {};
        m_postProcessPipelineState = {};
        m_bloomPrefilterPipelineState = {};
        m_bloomDownsamplePipelineState = {};
        m_bloomUpsamplePipelineState = {};
        m_luminanceMeterPipelineState = {};
        m_exposureAdaptPipelineState = {};
        m_selectionMaskPipelineState = {};
        m_selectionOutlinePipelineState = {};
        m_overlayPipelineState = {};
        m_unlitPipelineState = {};
        m_gizmoPipelineState = {};
        m_pipelineStates.clear();
        m_dxgiAdapter.Reset();
        m_isInitialised = false;
    }

    PipelineState* Renderer::GetPipelineState(const std::string& shaderName) noexcept
    {
        if (shaderName == "StandardPBR")
        {
            return &m_pipelineState;
        }
        if (shaderName == "Unlit")
        {
            return &m_unlitPipelineState;
        }
        if (shaderName == "Gizmo")
        {
            return &m_gizmoPipelineState;
        }

        auto it = m_pipelineStates.find(shaderName);
        if (it != m_pipelineStates.end())
        {
            return &it->second;
        }
        return &m_pipelineState;
    }

    const PipelineState* Renderer::GetPipelineState(const std::string& shaderName) const noexcept
    {
        if (shaderName == "StandardPBR")
        {
            return &m_pipelineState;
        }
        if (shaderName == "Unlit")
        {
            return &m_unlitPipelineState;
        }
        if (shaderName == "Gizmo")
        {
            return &m_gizmoPipelineState;
        }

        auto it = m_pipelineStates.find(shaderName);
        if (it != m_pipelineStates.end())
        {
            return &it->second;
        }
        return &m_pipelineState;
    }

    void Renderer::OnResize(
        ID3D12Device* device,
        ID3D12CommandQueue* commandQueue,
        uint32_t width,
        uint32_t height
    )
    {
        if (!m_isInitialised || width == 0 || height == 0)
        {
            return;
        }

        m_width  = width;
        m_height = height;

        // Flush GPU before resizing swap chain back buffers and off-screen frame buffer
        m_commandContext.Flush(commandQueue);

        if (m_offscreenMode)
        {
            CreateOffscreenTarget(device);
        }
        else
        {
            m_swapChain.Resize(device, m_width, m_height);
        }
        m_frameBuffer.Resize(device, m_width, m_height);
        UpdatePostProcessSrv(device);
        CreateBloomResources(device);
        CreateSelectionOutlineResources(device);
        CreateGizmoDepthBuffer(device);
        m_camera->UpdateAspectRatio(static_cast<float>(width) / static_cast<float>(height));
    }

    void Renderer::BeginFrame(
        ID3D12GraphicsCommandList* commandList,
        std::span<const GpuLight> lights,
        SceneConstantBuffer& commonCbData
    )
    {
        if (!m_enableCascadedShadows || !m_cascadedShadowMap.IsInitialised() || !m_camera)
        {
            return;
        }

        // Identify primary directional solar illumination vector
        Maths::Vec3 sunDir = m_stellarPhotometry.hasActiveStar
            ? (-m_stellarPhotometry.directionToStar)
            : Maths::Vec3(m_defaultLight.direction.x, m_defaultLight.direction.y, m_defaultLight.direction.z);
        for (uint32_t i = 0; i < commonCbData.lightCount; ++i)
        {
            const uint32_t packed = *reinterpret_cast<const uint32_t*>(&commonCbData.lights[i].direction.w);
            const uint32_t lightType = packed & 0xFu;
            if (lightType == 0u) // Directional light
            {
                sunDir = Maths::Vec3(
                    commonCbData.lights[i].direction.x,
                    commonCbData.lights[i].direction.y,
                    commonCbData.lights[i].direction.z
                );
                break;
            }
        }

        // Partition spectator view frustum into logarithmic depth splits and snap projection boundaries to discrete shadow texels
        m_cascadedShadowMap.UpdateCascades(*m_camera, sunDir);

        // Clear cascade depth slices and render terrain and active entities using light view-projection matrices
        m_cascadedShadowMap.ExecuteShadowPass(
            commandList,
            m_renderQueue.GetOpaqueBatches(),
            m_camera,
            m_dynamicConstantBuffer,
            commonCbData
        );

        // Restore primary framebuffer viewport and scissor rect
        commandList->RSSetViewports(1, &m_frameBuffer.GetViewport());
        commandList->RSSetScissorRects(1, &m_frameBuffer.GetScissorRect());

        // Populate common scene constant buffer with cascade transformation matrices and split depths
        for (uint32_t c = 0; c < CascadedShadowMap::CascadeCount; ++c)
        {
            commonCbData.shadowViewProj[c] = m_cascadedShadowMap.GetLightViewProj(c);
        }
        commonCbData.cascadeSplits = m_cascadedShadowMap.GetCascadeSplits();
        commonCbData.shadowParams  = m_cascadedShadowMap.GetShadowParams();
    }

    void Renderer::Render(
        ID3D12CommandQueue* commandQueue,
        std::span<const RenderItem> renderItems,
        std::span<const GpuLight> lights,
        bool vSync,
        size_t totalSceneItems,
        float updatesPerSecond,
        float targetUps
    )
    {
        // Rebuild pipeline state objects safely after any live HLSL shader hot-reload
        if (Engine::Assets::IsInitialised() && m_observedShaderGeneration != Engine::Assets::GetShaderGeneration())
        {
            if (ID3D12Device* device = Engine::Assets::GetDevice())
            {
                m_commandContext.Flush(commandQueue);
                BuildShaderPipelines(device);
                if (m_cascadedShadowMap.IsInitialised())
                {
                    m_cascadedShadowMap.RebuildShaderPipeline(device, m_pipelineState.GetRootSignature());
                }
            }
            m_observedShaderGeneration = Engine::Assets::GetShaderGeneration();
        }

        // Synchronise CPU frame submission with display presentation cadence via DXGI waitable object
        if (!m_offscreenMode)
        {
            m_swapChain.WaitForFrameLatency();
        }

        // Compute instantaneous and periodically averaged frame rate synchronized to display cadence
        const auto currentTime = std::chrono::high_resolution_clock::now();
        const float dt = std::chrono::duration<float>(currentTime - m_lastFrameTime).count();
        m_lastFrameTime = currentTime;

        if (dt > 0.0f && dt < 1.0f)
        {
            m_fpsTimeAccumulator += dt;
            m_fpsFrameCount++;

            // Periodically update diagnostic FPS and hardware telemetry metrics (every 250 ms) to eliminate scheduling jitter and CPU overhead
            if (m_fpsTimeAccumulator >= 0.25f || m_forceTelemetryUpdate)
            {
                if (m_fpsTimeAccumulator > 0.0f && m_fpsFrameCount > 0)
                {
                    m_smoothedFps = static_cast<float>(m_fpsFrameCount) / m_fpsTimeAccumulator;
                    m_smoothedFrameTimeMs = (m_fpsTimeAccumulator / static_cast<float>(m_fpsFrameCount)) * 1000.0f;
                }

                m_fpsTimeAccumulator = 0.0f;
                m_fpsFrameCount = 0;

                // Query video memory info and window presentation mode only during the periodic refresh window
                if (m_showOverlay)
                {
                    if (m_dxgiAdapter)
                    {
                        DXGI_QUERY_VIDEO_MEMORY_INFO localMemInfo{};
                        if (SUCCEEDED(m_dxgiAdapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &localMemInfo)))
                        {
                            m_cachedVramLocalUsedBytes   = localMemInfo.CurrentUsage;
                            m_cachedVramLocalBudgetBytes = localMemInfo.Budget;
                        }
                    }

                    if (!m_offscreenMode && m_swapChain.IsFullscreen())
                    {
                        m_cachedWindowMode = "Fullscreen";
                    }
                    else if (m_hwnd)
                    {
                        const LONG_PTR style = GetWindowLongPtrW(m_hwnd, GWL_STYLE);
                        if ((style & WS_POPUP) != 0 && (style & WS_CAPTION) == 0)
                        {
                            m_cachedWindowMode = "Borderless";
                        }
                        else
                        {
                            m_cachedWindowMode = "Windowed";
                        }
                    }
                    else
                    {
                        m_cachedWindowMode = "Windowed";
                    }

                    // Sum up total triangles and vertices across visible render items
                    m_cachedVisibleMeshCount = 0;
                    m_cachedTotalTriangles   = 0;
                    m_cachedTotalVertices    = 0;
                    for (const auto& item : renderItems)
                    {
                        const Mesh* resolvedMesh = item.ResolveMesh();
                        if (item.isVisible && resolvedMesh)
                        {
                            ++m_cachedVisibleMeshCount;
                            m_cachedTotalTriangles += resolvedMesh->GetTriangleCount();
                            m_cachedTotalVertices  += resolvedMesh->GetVertexCount();
                        }
                    }

                    m_forceTelemetryUpdate = false;
                }
            }
        }
        else if (dt >= 1.0f)
        {
            m_fpsTimeAccumulator = 0.0f;
            m_fpsFrameCount = 0;
        }

        const UINT frameIndex = m_offscreenMode
            ? m_offscreenFrameIndex
            : m_swapChain.GetCurrentBackBufferIndex();
        m_commandContext.BeginFrame(frameIndex);
        m_dynamicConstantBuffer.BeginFrame(frameIndex);

        ID3D12GraphicsCommandList* const commandList = m_commandContext.GetCommandList();
        ID3D12Resource* const backBuffer = m_offscreenMode
            ? m_offscreenTargets[frameIndex].Get()
            : m_swapChain.GetCurrentRenderTarget();
        const D3D12_RESOURCE_STATES outputIdleState = m_offscreenMode
            ? D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE
            : D3D12_RESOURCE_STATE_PRESENT;

        // Set root signature
        commandList->SetGraphicsRootSignature(m_pipelineState.GetRootSignature());

        // Bind texture descriptor heap and tables across vertex and pixel stages
        if (m_srvHeap)
        {
            ID3D12DescriptorHeap* heaps[] = { m_srvHeap.Get() };
            commandList->SetDescriptorHeaps(1, heaps);
            const D3D12_GPU_DESCRIPTOR_HANDLE gpuHeapStart = m_srvHeap->GetGPUDescriptorHandleForHeapStart();
            commandList->SetGraphicsRootDescriptorTable(2, gpuHeapStart);
            commandList->SetGraphicsRootDescriptorTable(3, gpuHeapStart);

            constexpr uint32_t defaultMaterialSrvSlot = 48u;
            D3D12_GPU_DESCRIPTOR_HANDLE defaultMaterialTable = gpuHeapStart;
            defaultMaterialTable.ptr += static_cast<UINT64>(defaultMaterialSrvSlot) * m_srvDescriptorSize;
            commandList->SetGraphicsRootDescriptorTable(4, defaultMaterialTable);
        }

        const Maths::Vec3D cameraPosition = m_camera ? m_camera->GetPosition() : Maths::Vec3D::Zero();
        const Maths::BoundingFrustumD cullingFrustum = m_camera ? m_camera->GetFrustumD() : Maths::BoundingFrustumD();
        const Maths::BoundingFrustumD* pCullingFrustum = m_camera ? &cullingFrustum : nullptr;

        // Build, cull against active view frustum, and sort the render queue into state-minimised batches
        m_renderQueue.Build(renderItems, cameraPosition, m_pipelineStates, m_pipelineState, &m_unlitPipelineState, pCullingFrustum);

        // Pre-populate per-frame common scene lighting and atmospheric parameters
        SceneConstantBuffer commonCbData{};
        commonCbData.ambientColor     = m_ambientColor;
        commonCbData.fogColor         = m_fogColor;
        commonCbData.fogParams        = m_fogParams;
        commonCbData.fogParams.w      = static_cast<float>(cameraPosition.y);
        commonCbData.cameraPosition   = Maths::Vec4(
            static_cast<float>(cameraPosition.x),
            static_cast<float>(cameraPosition.y),
            static_cast<float>(cameraPosition.z),
            static_cast<float>(cameraPosition.y)
        );
        commonCbData.rayleighParams   = m_rayleighParams;
        commonCbData.mieParams        = m_mieParams;
        commonCbData.ozoneParams      = m_ozoneParams;
        commonCbData.atmosphereParams = m_atmosphereParams;

        constexpr float minSolarDistanceAu = 0.0001f;
        const float effectiveDistanceAu = std::max(m_stellarPhotometry.distanceAu, minSolarDistanceAu);
        commonCbData.adaptationParams.z = effectiveDistanceAu;
        commonCbData.stellarIrradianceParams = Maths::Vec4(
            std::max(m_stellarPhotometry.irradianceWm2, 0.0f),
            std::max(m_stellarPhotometry.normalizedIrradiance, 0.0f),
            std::max(m_stellarPhotometry.angularRadiusRad, 0.0f),
            effectiveDistanceAu
        );
        commonCbData.stellarDirectionAndFlags = Maths::Vec4(
            m_stellarPhotometry.directionToStar.x,
            m_stellarPhotometry.directionToStar.y,
            m_stellarPhotometry.directionToStar.z,
            m_stellarPhotometry.hasActiveStar ? 1.0f : 0.0f
        );
        commonCbData.stellarChromaticity = Maths::Vec4(
            m_stellarPhotometry.chromaticityRgb.x,
            m_stellarPhotometry.chromaticityRgb.y,
            m_stellarPhotometry.chromaticityRgb.z,
            m_stellarPhotometry.effectiveTemperatureK
        );

        const uint32_t count = std::min(static_cast<uint32_t>(lights.size()), MaxLights);
        commonCbData.lightCount = count;
        for (uint32_t i = 0; i < count; ++i)
        {
            commonCbData.lights[i] = lights[i];
        }

        // -------------------------------------------------------------
        // Cascaded Directional Shadows (CSM) Pass
        // -------------------------------------------------------------
        BeginFrame(commandList, lights, commonCbData);

        // -------------------------------------------------------------
        // Pass 1: Depth Pre-Pass (Early-Z population, zero pixel shading)
        // -------------------------------------------------------------
        uint32_t totalDrawCalls = 0;

        if (m_enableDepthPrePass && m_depthPipelineState.GetPipelineState())
        {
            // Bind depth-stencil buffer only (0 colour render targets) and clear depth
            m_frameBuffer.BindDepthOnly(commandList);
            m_frameBuffer.ClearDepth(commandList, 0.0f, 0);
            commandList->SetPipelineState(m_depthPipelineState.GetPipelineState());

            const Mesh* depthBoundMesh = nullptr;
            for (const auto& batch : m_renderQueue.GetOpaqueBatches())
            {
                if (batch.items.empty() || !batch.mesh)
                {
                    continue;
                }

                // Bypass continuous heightfield terrain and unlit materials from the depth pre-pass
                if (batch.material && (batch.material->IsTerrain() || batch.material->IsUnlit()))
                {
                    continue;
                }

                if (batch.mesh != depthBoundMesh)
                {
                    depthBoundMesh = batch.mesh;
                    depthBoundMesh->Bind(commandList);
                }

                const size_t instanceCount = batch.items.size();
                const bool isTerrain = batch.material && batch.material->IsTerrain();
                const bool canUseDirectPath = (instanceCount == 1 && isTerrain && batch.items[0]->colorTint == Maths::Vec4::One());

                if (canUseDirectPath)
                {
                    const auto* item = batch.items[0];
                    SceneConstantBuffer cbData = commonCbData;
                    cbData.mvp         = m_camera->CalculateCameraRelativeMVP(*item);
                    cbData.world       = m_camera ? m_camera->CalculateCameraRelativeWorld(*item) : Maths::Mat4x4(item->worldMatrix);
                    cbData.isInstanced = 0;

                    const DynamicAllocation cbAlloc = m_dynamicConstantBuffer.Allocate(cbData);
                    commandList->SetGraphicsRootConstantBufferView(0, cbAlloc.gpuAddress);

                    depthBoundMesh->DrawBound(commandList, 1, 0);
                    ++totalDrawCalls;
                }
                else
                {
                    SceneConstantBuffer cbData = commonCbData;
                    cbData.mvp         = Maths::Mat4x4::Identity();
                    cbData.world       = Maths::Mat4x4::Identity();
                    cbData.isInstanced = 1;

                    const DynamicAllocation cbAlloc = m_dynamicConstantBuffer.Allocate(cbData);
                    commandList->SetGraphicsRootConstantBufferView(0, cbAlloc.gpuAddress);

                    const size_t byteSize = instanceCount * sizeof(GpuInstanceData);
                    const DynamicAllocation instAlloc = m_dynamicConstantBuffer.Allocate(byteSize, 16);
                    auto* dest = static_cast<GpuInstanceData*>(instAlloc.cpuAddress);

                    for (size_t i = 0; i < instanceCount; ++i)
                    {
                        const auto* item = batch.items[i];
                        const Material* resolvedMaterial = batch.material ? batch.material : item->ResolveMaterial();
                        dest[i].cameraRelativeMVP   = m_camera->CalculateCameraRelativeMVP(*item);
                        dest[i].cameraRelativeWorld = m_camera ? m_camera->CalculateCameraRelativeWorld(*item) : Maths::Mat4x4(item->worldMatrix);
                        dest[i].colorTint           = item->colorTint;

                        if (resolvedMaterial && !resolvedMaterial->IsTerrain())
                        {
                            constexpr float defaultAmbientOcclusion = 1.0f;
                            dest[i].materialParams = Maths::Vec4(
                                resolvedMaterial->GetRoughness(),
                                resolvedMaterial->GetMetallic(),
                                resolvedMaterial->GetSpecular(),
                                defaultAmbientOcclusion
                            );
                            dest[i].colorTint = item->colorTint * resolvedMaterial->GetAlbedo();
                            dest[i].textureFlags = 0u;
                        }
                        else
                        {
                            dest[i].morphParams = item->morphParams;
                            dest[i].textureFlags = 0u;
                        }
                    }

                    commandList->SetGraphicsRootShaderResourceView(1, instAlloc.gpuAddress);
                    depthBoundMesh->DrawBound(commandList, static_cast<uint32_t>(instanceCount), 0);
                    ++totalDrawCalls;
                }
            }
        }

        // -------------------------------------------------------------
        // Pass 2: Main Scene Forward Shading Pass (with Early-Z depth test)
        // -------------------------------------------------------------
        m_frameBuffer.Bind(commandList);
        m_frameBuffer.ClearRenderTarget(commandList);
        if (!m_enableDepthPrePass || !m_depthPipelineState.GetPipelineState())
        {
            m_frameBuffer.ClearDepth(commandList, 0.0f, 0);
        }

        ID3D12PipelineState* currentPso = nullptr;
        const Mesh* currentBoundMesh    = nullptr;

        auto executeBatches = [&](std::span<const RenderBatch> batches)
        {
            ID3D12DescriptorHeap* activeHeap = m_srvHeap.Get();
            uint64_t activeMaterialSrvPtr = 0;
            if (m_srvHeap)
            {
                constexpr uint32_t defaultMaterialSrvSlot = 48u;
                activeMaterialSrvPtr = m_srvHeap->GetGPUDescriptorHandleForHeapStart().ptr +
                    static_cast<UINT64>(defaultMaterialSrvSlot) * m_srvDescriptorSize;
            }
            for (const auto& batch : batches)
            {
                if (batch.items.empty() || !batch.mesh)
                {
                    continue;
                }

                // Pipeline state transition: update only when pipeline state changes
                ID3D12PipelineState* const targetPso = (batch.pso && batch.pso->GetPipelineState())
                    ? batch.pso->GetPipelineState()
                    : m_pipelineState.GetPipelineState();

                if (currentPso != targetPso && targetPso)
                {
                    currentPso = targetPso;
                    commandList->SetPipelineState(currentPso);
                }

                // Material descriptor heap binding: switch when material provides a dedicated heap
                ID3D12DescriptorHeap* const targetHeap = (batch.material && batch.material->HasDescriptorHeap())
                    ? batch.material->GetDescriptorHeap()
                    : m_srvHeap.Get();

                if (targetHeap && targetHeap != activeHeap)
                {
                    activeHeap = targetHeap;
                    ID3D12DescriptorHeap* heaps[] = { activeHeap };
                    commandList->SetDescriptorHeaps(1, heaps);
                    const D3D12_GPU_DESCRIPTOR_HANDLE gpuHeapStart = activeHeap->GetGPUDescriptorHandleForHeapStart();
                    commandList->SetGraphicsRootDescriptorTable(2, gpuHeapStart);
                    commandList->SetGraphicsRootDescriptorTable(3, gpuHeapStart);
                    if (activeHeap == m_srvHeap.Get())
                    {
                        constexpr uint32_t defaultMaterialSrvSlot = 48u;
                        D3D12_GPU_DESCRIPTOR_HANDLE defaultMaterialTable = gpuHeapStart;
                        defaultMaterialTable.ptr += static_cast<UINT64>(defaultMaterialSrvSlot) * m_srvDescriptorSize;
                        commandList->SetGraphicsRootDescriptorTable(4, defaultMaterialTable);
                        activeMaterialSrvPtr = defaultMaterialTable.ptr;
                    }
                    else
                    {
                        activeMaterialSrvPtr = 0;
                    }
                }

                // Input Assembler binding: bind buffers only when mesh geometry changes
                if (batch.mesh != currentBoundMesh)
                {
                    currentBoundMesh = batch.mesh;
                    currentBoundMesh->Bind(commandList);
                }

                const size_t instanceCount = batch.items.size();
                const bool isTerrain = batch.material && batch.material->IsTerrain();
                uint32_t batchTextureFlags = 0u;
                if (!isTerrain && activeHeap == m_srvHeap.Get())
                {
                    ComPtr<ID3D12Device> batchDevice;
                    (void)commandList->GetDevice(IID_PPV_ARGS(&batchDevice));
                    const D3D12_GPU_DESCRIPTOR_HANDLE materialSrvTable =
                        ResolveMaterialTextureTable(batchDevice.Get(), batch.material, batchTextureFlags);
                    if (materialSrvTable.ptr != 0 && materialSrvTable.ptr != activeMaterialSrvPtr)
                    {
                        commandList->SetGraphicsRootDescriptorTable(4, materialSrvTable);
                        activeMaterialSrvPtr = materialSrvTable.ptr;
                    }
                }
                const bool canUseDirectPath = (instanceCount == 1 && isTerrain && batch.items[0]->colorTint == Maths::Vec4::One());

                if (canUseDirectPath)
                {
                    // Single untinted instance direct path (e.g. landscape terrain mesh)
                    const auto* item = batch.items[0];
                    SceneConstantBuffer cbData = commonCbData;
                    cbData.mvp                 = m_camera->CalculateCameraRelativeMVP(*item);
                    cbData.world               = m_camera ? m_camera->CalculateCameraRelativeWorld(*item) : Maths::Mat4x4(item->worldMatrix);
                    cbData.isInstanced         = 0;
                    cbData.objectLightChannels = item->lightChannels;

                    const DynamicAllocation cbAlloc = m_dynamicConstantBuffer.Allocate(cbData);
                    commandList->SetGraphicsRootConstantBufferView(0, cbAlloc.gpuAddress);

                    currentBoundMesh->DrawBound(commandList, 1, 0);
                    ++totalDrawCalls;
                }
                else
                {
                    // Hardware instanced multi-item dispatch: 1 draw call across all N instances
                    SceneConstantBuffer cbData = commonCbData;
                    cbData.mvp                 = Maths::Mat4x4::Identity();
                    cbData.world               = Maths::Mat4x4::Identity();
                    cbData.isInstanced         = 1;
                    cbData.objectLightChannels = batch.items[0]->lightChannels;

                    const DynamicAllocation cbAlloc = m_dynamicConstantBuffer.Allocate(cbData);
                    commandList->SetGraphicsRootConstantBufferView(0, cbAlloc.gpuAddress);

                    const size_t byteSize = instanceCount * sizeof(GpuInstanceData);
                    const DynamicAllocation instAlloc = m_dynamicConstantBuffer.Allocate(byteSize, 16);
                    auto* dest = static_cast<GpuInstanceData*>(instAlloc.cpuAddress);

                    for (size_t i = 0; i < instanceCount; ++i)
                    {
                        const auto* item = batch.items[i];
                        const Material* resolvedMaterial = batch.material ? batch.material : item->ResolveMaterial();
                        dest[i].cameraRelativeMVP   = m_camera->CalculateCameraRelativeMVP(*item);
                        dest[i].cameraRelativeWorld = m_camera ? m_camera->CalculateCameraRelativeWorld(*item) : Maths::Mat4x4(item->worldMatrix);
                        dest[i].colorTint           = item->colorTint;

                        if (resolvedMaterial && !resolvedMaterial->IsTerrain())
                        {
                            constexpr float defaultAmbientOcclusion = 1.0f;
                            dest[i].materialParams = Maths::Vec4(
                                resolvedMaterial->GetRoughness(),
                                resolvedMaterial->GetMetallic(),
                                resolvedMaterial->GetSpecular(),
                                defaultAmbientOcclusion
                            );
                            dest[i].colorTint = item->colorTint * resolvedMaterial->GetAlbedo();
                            dest[i].textureFlags = batchTextureFlags;
                        }
                        else
                        {
                            dest[i].morphParams = item->morphParams;
                            dest[i].textureFlags = 0u;
                        }
                    }

                    commandList->SetGraphicsRootShaderResourceView(1, instAlloc.gpuAddress);
                    currentBoundMesh->DrawBound(commandList, static_cast<uint32_t>(instanceCount), 0);
                    ++totalDrawCalls;
                }
            }

            if (activeHeap != m_srvHeap.Get() && m_srvHeap)
            {
                ID3D12DescriptorHeap* heaps[] = { m_srvHeap.Get() };
                commandList->SetDescriptorHeaps(1, heaps);
                const D3D12_GPU_DESCRIPTOR_HANDLE gpuHeapStart = m_srvHeap->GetGPUDescriptorHandleForHeapStart();
                commandList->SetGraphicsRootDescriptorTable(2, gpuHeapStart);
                commandList->SetGraphicsRootDescriptorTable(3, gpuHeapStart);
            }
        };

        // Execute opaque batches, followed by transparent batches
        executeBatches(m_renderQueue.GetOpaqueBatches());
        executeBatches(m_renderQueue.GetTransparentBatches());

        // Reverse-Z sky dome and solar disc pass
        if (m_skyPipelineState.GetPipelineState())
        {
            commandList->SetPipelineState(m_skyPipelineState.GetPipelineState());

            if (m_srvHeap)
            {
                ID3D12DescriptorHeap* heaps[] = { m_srvHeap.Get() };
                commandList->SetDescriptorHeaps(1, heaps);
                const D3D12_GPU_DESCRIPTOR_HANDLE gpuHeapStart = m_srvHeap->GetGPUDescriptorHandleForHeapStart();
                commandList->SetGraphicsRootDescriptorTable(2, gpuHeapStart);
            }

            // Prepare scene constant buffer for full-screen unprojection
            SceneConstantBuffer skyCb = commonCbData;
            skyCb.mvp         = m_camera ? m_camera->GetProjectionMatrix() : Maths::Mat4x4::Identity();
            skyCb.world       = m_camera ? Maths::Mat4x4(m_camera->GetViewMatrix().Inverted()) : Maths::Mat4x4::Identity();
            skyCb.isInstanced = 0;

            const DynamicAllocation skyAlloc = m_dynamicConstantBuffer.Allocate(skyCb);
            commandList->SetGraphicsRootConstantBufferView(0, skyAlloc.gpuAddress);

            // Draw full-screen triangle covering the screen at Reverse-Z depth 0.0 (infinite distance)
            commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            commandList->DrawInstanced(3, 1, 0, 0);
            ++totalDrawCalls;
        }

        // Resolve off-screen multisampled HDR frame buffer into single-sampled HDR target for post-processing
        m_frameBuffer.Resolve(commandList);

        // Execute multi-pass HDR optical bloom mip pyramid when bloom pipelines and targets are ready
        const bool bloomReady =
            m_bloomIntensity > 0.0f &&
            m_srvHeap &&
            m_bloomRtvHeap &&
            m_bloomMips[0].texture &&
            m_bloomPrefilterPipelineState.GetPipelineState() &&
            m_bloomDownsamplePipelineState.GetPipelineState() &&
            m_bloomUpsamplePipelineState.GetPipelineState();

        if (bloomReady)
        {
            ID3D12DescriptorHeap* heaps[] = { m_srvHeap.Get() };
            commandList->SetDescriptorHeaps(1, heaps);
            commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

            SceneConstantBuffer bloomCb = commonCbData;
            bloomCb.isInstanced = 0;
            const DynamicAllocation bloomCbAlloc = m_dynamicConstantBuffer.Allocate(bloomCb);
            commandList->SetGraphicsRootConstantBufferView(0, bloomCbAlloc.gpuAddress);

            const D3D12_GPU_DESCRIPTOR_HANDLE srvGpuStart = m_srvHeap->GetGPUDescriptorHandleForHeapStart();
            const D3D12_CPU_DESCRIPTOR_HANDLE rtvCpuStart = m_bloomRtvHeap->GetCPUDescriptorHandleForHeapStart();

            auto transitionBloomMip = [commandList](ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after)
            {
                D3D12_RESOURCE_BARRIER barrier{};
                barrier.Type                   = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                barrier.Flags                  = D3D12_RESOURCE_BARRIER_FLAG_NONE;
                barrier.Transition.pResource   = resource;
                barrier.Transition.StateBefore = before;
                barrier.Transition.StateAfter  = after;
                barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
                commandList->ResourceBarrier(1, &barrier);
            };

            auto drawBloomTarget = [&](uint32_t targetMipIndex, uint32_t srvTableOffset)
            {
                const BloomMip& targetMip = m_bloomMips[targetMipIndex];
                transitionBloomMip(targetMip.texture.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);

                D3D12_CPU_DESCRIPTOR_HANDLE targetRtv = rtvCpuStart;
                targetRtv.ptr += static_cast<SIZE_T>(targetMipIndex) * m_rtvDescriptorSize;
                commandList->OMSetRenderTargets(1, &targetRtv, FALSE, nullptr);

                D3D12_VIEWPORT mipViewport{};
                mipViewport.TopLeftX = 0.0f;
                mipViewport.TopLeftY = 0.0f;
                mipViewport.Width    = static_cast<float>(targetMip.width);
                mipViewport.Height   = static_cast<float>(targetMip.height);
                mipViewport.MinDepth = 0.0f;
                mipViewport.MaxDepth = 1.0f;

                D3D12_RECT mipScissor{};
                mipScissor.left   = 0;
                mipScissor.top    = 0;
                mipScissor.right  = static_cast<LONG>(targetMip.width);
                mipScissor.bottom = static_cast<LONG>(targetMip.height);

                commandList->RSSetViewports(1, &mipViewport);
                commandList->RSSetScissorRects(1, &mipScissor);

                D3D12_GPU_DESCRIPTOR_HANDLE tableHandle = srvGpuStart;
                tableHandle.ptr += static_cast<UINT64>(srvTableOffset) * m_srvDescriptorSize;
                commandList->SetGraphicsRootDescriptorTable(2, tableHandle);

                commandList->DrawInstanced(3, 1, 0, 0);
                ++totalDrawCalls;

                transitionBloomMip(targetMip.texture.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            };

            // Prefilter full-resolution HDR scene (slot 32 -> t33 at offset 0) into half-resolution bloom mip 0
            commandList->SetPipelineState(m_bloomPrefilterPipelineState.GetPipelineState());
            drawBloomTarget(0, 0);

            // Progressively downsample through the bloom mip chain (mip i at offset 1 + i -> mip i + 1)
            commandList->SetPipelineState(m_bloomDownsamplePipelineState.GetPipelineState());
            for (uint32_t mipIndex = 0; mipIndex + 1 < BloomMipCount; ++mipIndex)
            {
                drawBloomTarget(mipIndex + 1, 1u + mipIndex);
            }

            // Progressively upsample and additively accumulate back to mip 0 (mip i + 1 at offset 2 + i -> mip i)
            commandList->SetPipelineState(m_bloomUpsamplePipelineState.GetPipelineState());
            for (uint32_t mipIndex = BloomMipCount - 1; mipIndex > 0; --mipIndex)
            {
                const uint32_t targetMipIndex = mipIndex - 1;
                drawBloomTarget(targetMipIndex, 2u + targetMipIndex);
            }
        }

        // Execute centre-weighted log-luminance metering and temporal eye-adaptation passes
        const bool autoExposureReady =
            m_enableAutoExposure &&
            m_srvHeap &&
            m_bloomRtvHeap &&
            m_luminanceMeterTexture &&
            m_exposureTarget &&
            m_exposureHistory &&
            m_luminanceMeterPipelineState.GetPipelineState() &&
            m_exposureAdaptPipelineState.GetPipelineState();

        if (autoExposureReady)
        {
            auto transitionResource = [commandList](ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after)
            {
                D3D12_RESOURCE_BARRIER barrier{};
                barrier.Type                   = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                barrier.Flags                  = D3D12_RESOURCE_BARRIER_FLAG_NONE;
                barrier.Transition.pResource   = resource;
                barrier.Transition.StateBefore = before;
                barrier.Transition.StateAfter  = after;
                barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
                commandList->ResourceBarrier(1, &barrier);
            };

            ID3D12DescriptorHeap* heaps[] = { m_srvHeap.Get() };
            commandList->SetDescriptorHeaps(1, heaps);
            const D3D12_GPU_DESCRIPTOR_HANDLE srvGpuStart = m_srvHeap->GetGPUDescriptorHandleForHeapStart();
            commandList->SetGraphicsRootDescriptorTable(2, srvGpuStart);
            commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

            const float clampedDt = std::clamp(dt, 0.0001f, 0.25f);
            SceneConstantBuffer exposureCb = commonCbData;
            exposureCb.isInstanced        = 0;
            exposureCb.exposureParams     = Maths::Vec4(m_exposureCompensation, clampedDt, m_minAutoExposure, m_maxAutoExposure);
            exposureCb.adaptationParams.y = m_adaptationSpeed;
            const DynamicAllocation exposureCbAlloc = m_dynamicConstantBuffer.Allocate(exposureCb);
            commandList->SetGraphicsRootConstantBufferView(0, exposureCbAlloc.gpuAddress);

            const D3D12_CPU_DESCRIPTOR_HANDLE rtvCpuStart = m_bloomRtvHeap->GetCPUDescriptorHandleForHeapStart();

            // Render 16x16 centre-weighted log2 luminance meter from resolved HDR scene (t33)
            transitionResource(m_luminanceMeterTexture.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
            D3D12_CPU_DESCRIPTOR_HANDLE meterRtv = rtvCpuStart;
            meterRtv.ptr += static_cast<SIZE_T>(BloomMipCount) * m_rtvDescriptorSize;
            commandList->OMSetRenderTargets(1, &meterRtv, FALSE, nullptr);

            D3D12_VIEWPORT meterViewport{ 0.0f, 0.0f, static_cast<float>(LuminanceMeterSize), static_cast<float>(LuminanceMeterSize), 0.0f, 1.0f };
            D3D12_RECT meterScissor{ 0, 0, static_cast<LONG>(LuminanceMeterSize), static_cast<LONG>(LuminanceMeterSize) };
            commandList->RSSetViewports(1, &meterViewport);
            commandList->RSSetScissorRects(1, &meterScissor);
            commandList->SetPipelineState(m_luminanceMeterPipelineState.GetPipelineState());
            commandList->DrawInstanced(3, 1, 0, 0);
            ++totalDrawCalls;
            transitionResource(m_luminanceMeterTexture.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

            // Reduce 16x16 luminance meter (t39) and previous exposure history (t40) into 1x1 adapted exposure target
            D3D12_CPU_DESCRIPTOR_HANDLE exposureRtv = rtvCpuStart;
            exposureRtv.ptr += static_cast<SIZE_T>(BloomMipCount + 1u) * m_rtvDescriptorSize;
            commandList->OMSetRenderTargets(1, &exposureRtv, FALSE, nullptr);

            D3D12_VIEWPORT exposureViewport{ 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
            D3D12_RECT exposureScissor{ 0, 0, 1, 1 };
            commandList->RSSetViewports(1, &exposureViewport);
            commandList->RSSetScissorRects(1, &exposureScissor);
            commandList->SetPipelineState(m_exposureAdaptPipelineState.GetPipelineState());
            commandList->DrawInstanced(3, 1, 0, 0);
            ++totalDrawCalls;

            // Copy newly adapted 1x1 exposure scalar into the persistent SRV history resource (t40)
            D3D12_RESOURCE_BARRIER copyPreBarriers[2]{};
            copyPreBarriers[0].Type                   = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            copyPreBarriers[0].Transition.pResource   = m_exposureTarget.Get();
            copyPreBarriers[0].Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
            copyPreBarriers[0].Transition.StateAfter  = D3D12_RESOURCE_STATE_COPY_SOURCE;
            copyPreBarriers[0].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;

            copyPreBarriers[1].Type                   = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            copyPreBarriers[1].Transition.pResource   = m_exposureHistory.Get();
            copyPreBarriers[1].Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            copyPreBarriers[1].Transition.StateAfter  = D3D12_RESOURCE_STATE_COPY_DEST;
            copyPreBarriers[1].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            commandList->ResourceBarrier(2, copyPreBarriers);

            commandList->CopyResource(m_exposureHistory.Get(), m_exposureTarget.Get());

            D3D12_RESOURCE_BARRIER copyPostBarriers[2]{};
            copyPostBarriers[0].Type                   = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            copyPostBarriers[0].Transition.pResource   = m_exposureTarget.Get();
            copyPostBarriers[0].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
            copyPostBarriers[0].Transition.StateAfter  = D3D12_RESOURCE_STATE_RENDER_TARGET;
            copyPostBarriers[0].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;

            copyPostBarriers[1].Type                   = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            copyPostBarriers[1].Transition.pResource   = m_exposureHistory.Get();
            copyPostBarriers[1].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
            copyPostBarriers[1].Transition.StateAfter  = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            copyPostBarriers[1].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            commandList->ResourceBarrier(2, copyPostBarriers);
        }

        // Transition output target from idle state to RENDER_TARGET for post-processing and UI overlay
        D3D12_RESOURCE_BARRIER backBufferToRt{};
        backBufferToRt.Type                   = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        backBufferToRt.Flags                  = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        backBufferToRt.Transition.pResource   = backBuffer;
        backBufferToRt.Transition.StateBefore = outputIdleState;
        backBufferToRt.Transition.StateAfter  = D3D12_RESOURCE_STATE_RENDER_TARGET;
        backBufferToRt.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        commandList->ResourceBarrier(1, &backBufferToRt);

        D3D12_CPU_DESCRIPTOR_HANDLE backBufferRtv{};
        if (m_offscreenMode)
        {
            backBufferRtv = m_offscreenRtvHeap->GetCPUDescriptorHandleForHeapStart();
            backBufferRtv.ptr += static_cast<SIZE_T>(frameIndex) * m_rtvDescriptorSize;
        }
        else
        {
            backBufferRtv = m_swapChain.GetCurrentRtvHandle();
        }
        commandList->OMSetRenderTargets(1, &backBufferRtv, FALSE, nullptr);
        commandList->RSSetViewports(1, &m_frameBuffer.GetViewport());
        commandList->RSSetScissorRects(1, &m_frameBuffer.GetScissorRect());

        // Execute centralised post-processing pass (bloom, optical glare, auto-exposure, ACES tone mapping, and dithering)
        if (m_postProcessPipelineState.GetPipelineState())
        {
            commandList->SetPipelineState(m_postProcessPipelineState.GetPipelineState());

            if (m_srvHeap)
            {
                ID3D12DescriptorHeap* heaps[] = { m_srvHeap.Get() };
                commandList->SetDescriptorHeaps(1, heaps);
                const D3D12_GPU_DESCRIPTOR_HANDLE gpuHeapStart = m_srvHeap->GetGPUDescriptorHandleForHeapStart();
                commandList->SetGraphicsRootDescriptorTable(2, gpuHeapStart);
            }

            constexpr uint32_t postProcessFrameWrap = 4096u;
            const float postProcessFrameSeed = static_cast<float>(m_postProcessFrameIndex % postProcessFrameWrap);
            ++m_postProcessFrameIndex;

            SceneConstantBuffer postProcessCb = commonCbData;
            postProcessCb.mvp                = m_camera ? m_camera->GetProjectionMatrix() : Maths::Mat4x4::Identity();
            postProcessCb.world              = m_camera ? Maths::Mat4x4(m_camera->GetViewMatrix().Inverted()) : Maths::Mat4x4::Identity();
            postProcessCb.isInstanced        = 0;
            postProcessCb.exposureParams     = Maths::Vec4(
                m_exposureCompensation,
                postProcessFrameSeed,
                autoExposureReady ? m_minAutoExposure : 0.0f,
                m_maxAutoExposure
            );
            postProcessCb.adaptationParams.w = bloomReady ? m_bloomIntensity : 0.0f;
            postProcessCb.colorGradeParams   = m_colorGradeParams;
            postProcessCb.opticsParams       = m_opticsParams;
            const DynamicAllocation postProcessAlloc = m_dynamicConstantBuffer.Allocate(postProcessCb);
            commandList->SetGraphicsRootConstantBufferView(0, postProcessAlloc.gpuAddress);

            commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            commandList->DrawInstanced(3, 1, 0, 0);
            ++totalDrawCalls;
        }

        // Composite pixel-edge silhouette outline around the selected editor mesh
        const Mesh* selectionMesh = m_selectionMeshHandle.IsValid()
            ? Engine::Assets::TryGet(m_selectionMeshHandle)
            : m_selectionMesh.get();
        if (selectionMesh &&
            m_selectionMaskMsaaTexture &&
            m_selectionMaskTexture &&
            m_bloomRtvHeap &&
            m_srvHeap &&
            m_selectionMaskPipelineState.GetPipelineState() &&
            m_selectionOutlinePipelineState.GetPipelineState())
        {
            D3D12_CPU_DESCRIPTOR_HANDLE maskRtv = m_bloomRtvHeap->GetCPUDescriptorHandleForHeapStart();
            maskRtv.ptr += static_cast<SIZE_T>(BloomMipCount + 2) * m_rtvDescriptorSize;

            const float clearMask[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
            commandList->ClearRenderTargetView(maskRtv, clearMask, 0, nullptr);
            commandList->OMSetRenderTargets(1, &maskRtv, FALSE, nullptr);
            commandList->RSSetViewports(1, &m_frameBuffer.GetViewport());
            commandList->RSSetScissorRects(1, &m_frameBuffer.GetScissorRect());

            commandList->SetPipelineState(m_selectionMaskPipelineState.GetPipelineState());
            SceneConstantBuffer maskCb = commonCbData;
            maskCb.mvp         = m_camera ? m_camera->CalculateCameraRelativeMVP(m_selectionWorldMatrix) : Maths::Mat4x4(m_selectionWorldMatrix);
            maskCb.world       = m_camera ? m_camera->CalculateCameraRelativeWorld(m_selectionWorldMatrix) : Maths::Mat4x4(m_selectionWorldMatrix);
            maskCb.isInstanced = 0;
            const DynamicAllocation maskAlloc = m_dynamicConstantBuffer.Allocate(maskCb);
            commandList->SetGraphicsRootConstantBufferView(0, maskAlloc.gpuAddress);

            selectionMesh->Bind(commandList);
            selectionMesh->DrawBound(commandList, 1, 0);
            ++totalDrawCalls;

            D3D12_RESOURCE_BARRIER preResolve[2]{};
            preResolve[0].Type                   = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            preResolve[0].Transition.pResource   = m_selectionMaskMsaaTexture.Get();
            preResolve[0].Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
            preResolve[0].Transition.StateAfter  = D3D12_RESOURCE_STATE_RESOLVE_SOURCE;
            preResolve[0].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;

            preResolve[1].Type                   = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            preResolve[1].Transition.pResource   = m_selectionMaskTexture.Get();
            preResolve[1].Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            preResolve[1].Transition.StateAfter  = D3D12_RESOURCE_STATE_RESOLVE_DEST;
            preResolve[1].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            commandList->ResourceBarrier(2, preResolve);

            commandList->ResolveSubresource(
                m_selectionMaskTexture.Get(),
                0,
                m_selectionMaskMsaaTexture.Get(),
                0,
                DXGI_FORMAT_R8_UNORM
            );

            D3D12_RESOURCE_BARRIER postResolve[2]{};
            postResolve[0].Type                   = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            postResolve[0].Transition.pResource   = m_selectionMaskMsaaTexture.Get();
            postResolve[0].Transition.StateBefore = D3D12_RESOURCE_STATE_RESOLVE_SOURCE;
            postResolve[0].Transition.StateAfter  = D3D12_RESOURCE_STATE_RENDER_TARGET;
            postResolve[0].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;

            postResolve[1].Type                   = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            postResolve[1].Transition.pResource   = m_selectionMaskTexture.Get();
            postResolve[1].Transition.StateBefore = D3D12_RESOURCE_STATE_RESOLVE_DEST;
            postResolve[1].Transition.StateAfter  = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            postResolve[1].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            commandList->ResourceBarrier(2, postResolve);

            // Restore back buffer RTV and composite the outline
            commandList->OMSetRenderTargets(1, &backBufferRtv, FALSE, nullptr);
            commandList->RSSetViewports(1, &m_frameBuffer.GetViewport());
            commandList->RSSetScissorRects(1, &m_frameBuffer.GetScissorRect());
            commandList->SetPipelineState(m_selectionOutlinePipelineState.GetPipelineState());

            ID3D12DescriptorHeap* heaps[] = { m_srvHeap.Get() };
            commandList->SetDescriptorHeaps(1, heaps);
            commandList->SetGraphicsRootDescriptorTable(2, m_srvHeap->GetGPUDescriptorHandleForHeapStart());
            commandList->SetGraphicsRootConstantBufferView(0, maskAlloc.gpuAddress);

            commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            commandList->DrawInstanced(3, 1, 0, 0);
            ++totalDrawCalls;
        }

        // Release HDR render target back to RENDER_TARGET state when single-sampled
        m_frameBuffer.PostProcessFinished(commandList);

        // Execute post-tonemap unlit overlay batches (wireframe edges and boundary planes) unaffected by post-processing
        currentPso       = nullptr;
        currentBoundMesh = nullptr;
        executeBatches(m_renderQueue.GetUnlitBatches());

        // Render post-tonemap World-Space Orientation Gizmo in the top-left corner unaffected by bloom, exposure, or lens optics
        if (m_showGizmo && m_gizmoMesh && m_gizmoMesh->IsInitialised() && m_gizmoDsvHeap && m_gizmoDepthBuffer)
        {
            const float marginX = m_gizmoMarginX;
            const float marginY = m_gizmoMarginY;
            const float size    = m_gizmoSize;

            D3D12_VIEWPORT gizmoViewport{};
            gizmoViewport.TopLeftX = marginX;
            gizmoViewport.TopLeftY = marginY;
            gizmoViewport.Width    = size;
            gizmoViewport.Height   = size;
            gizmoViewport.MinDepth = 0.0f;
            gizmoViewport.MaxDepth = 1.0f;

            D3D12_RECT gizmoScissor{};
            gizmoScissor.left   = static_cast<LONG>(marginX);
            gizmoScissor.top    = static_cast<LONG>(marginY);
            gizmoScissor.right  = static_cast<LONG>(marginX + size);
            gizmoScissor.bottom = static_cast<LONG>(marginY + size);

            const D3D12_CPU_DESCRIPTOR_HANDLE gizmoDsv = m_gizmoDsvHeap->GetCPUDescriptorHandleForHeapStart();
            commandList->OMSetRenderTargets(1, &backBufferRtv, FALSE, &gizmoDsv);
            commandList->RSSetViewports(1, &gizmoViewport);
            commandList->RSSetScissorRects(1, &gizmoScissor);

            // Clear Reverse-Z depth within the gizmo region for clean self-occlusion over the post-processed scene
            commandList->ClearDepthStencilView(gizmoDsv, D3D12_CLEAR_FLAG_DEPTH, 0.0f, 0, 1, &gizmoScissor);

            constexpr float gizmoCameraDistance = 4.05f;
            constexpr float gizmoFovDegrees     = 38.0f;

            const auto rot = m_camera->GetViewMatrix().GetRotationMatrix();
            Maths::Mat4x4 gizmoView(
                static_cast<float>(rot.m[0][0]), static_cast<float>(rot.m[0][1]), static_cast<float>(rot.m[0][2]), 0.0f,
                static_cast<float>(rot.m[1][0]), static_cast<float>(rot.m[1][1]), static_cast<float>(rot.m[1][2]), 0.0f,
                static_cast<float>(rot.m[2][0]), static_cast<float>(rot.m[2][1]), static_cast<float>(rot.m[2][2]), 0.0f,
                0.0f,                            0.0f,                            gizmoCameraDistance,             1.0f
            );

            // Perspective projection provides natural foreshortening between front-facing and receding gizmo axes
            const Maths::Mat4x4 gizmoProj = Maths::Mat4x4::Perspective(Maths::ToRadians(gizmoFovDegrees), 1.0f, 0.1f, 10.0f);

            SceneConstantBuffer gizmoCb;
            gizmoCb.mvp          = gizmoView * gizmoProj;
            gizmoCb.world        = Maths::Mat4x4::Identity();
            gizmoCb.ambientColor = Maths::Vec4::One();
            gizmoCb.fogColor     = Maths::Vec4(0.0f, 0.0f, 0.0f, 0.0f);
            gizmoCb.fogParams    = Maths::Vec4(0.0f, 0.0f, 0.0f, 0.0f);
            gizmoCb.lightCount   = 0;
            gizmoCb.isInstanced  = 0;

            if (m_gizmoPipelineState.GetPipelineState())
            {
                commandList->SetPipelineState(m_gizmoPipelineState.GetPipelineState());
            }

            const DynamicAllocation gizmoAlloc = m_dynamicConstantBuffer.Allocate(gizmoCb);
            commandList->SetGraphicsRootConstantBufferView(0, gizmoAlloc.gpuAddress);
            m_gizmoMesh->Draw(commandList);
            ++totalDrawCalls;

            // Restore depth-less back buffer binding and full-screen viewport for 2D overlay
            commandList->OMSetRenderTargets(1, &backBufferRtv, FALSE, nullptr);
            commandList->RSSetViewports(1, &m_frameBuffer.GetViewport());
            commandList->RSSetScissorRects(1, &m_frameBuffer.GetScissorRect());
        }

        // Render Diagnostic Text Overlay in the top-right corner onto the post-tonemapped swap chain back buffer
        if (m_showOverlay && m_debugOverlay && m_debugOverlay->IsInitialised())
        {
            // Total scene items include renderable meshes, the camera entity, and active light entities
            const size_t cameraCount = (m_camera != nullptr) ? 1 : 0;
            const size_t lightCount  = lights.size();
            const size_t sceneItemCount = (totalSceneItems > 0) ? totalSceneItems : (m_cachedVisibleMeshCount + cameraCount + lightCount);

            Engine::OverlayStatistics stats{};
            stats.gpuName       = m_gpuName;
            stats.fps           = m_smoothedFps;
            stats.ups           = updatesPerSecond;
            stats.targetFps     = m_targetFps;
            stats.targetUps     = (targetUps > 0.0f) ? targetUps : m_targetUps;
            stats.frameTimeMs   = m_smoothedFrameTimeMs;
            stats.sampleCount   = m_frameBuffer.GetSampleCount();
            stats.objectCount   = sceneItemCount;
            stats.itemCount     = sceneItemCount;
            stats.triangleCount = m_cachedTotalTriangles;
            stats.vertexCount   = m_cachedTotalVertices;
            stats.lightCount    = static_cast<uint32_t>(lightCount);

            // Dynamic render pipeline, memory, and dispatch metrics
            stats.drawCallCount   = totalDrawCalls;
            stats.batchCount      = static_cast<uint32_t>(m_renderQueue.GetTotalBatchCount());
            stats.culledItemCount = (renderItems.size() > m_cachedVisibleMeshCount) ? (renderItems.size() - m_cachedVisibleMeshCount) : 0;
            stats.uploadUsedBytes = m_dynamicConstantBuffer.GetCurrentFrameUsedBytes();

            stats.vramLocalUsedBytes   = m_cachedVramLocalUsedBytes;
            stats.vramLocalBudgetBytes = m_cachedVramLocalBudgetBytes;
            stats.windowMode           = m_cachedWindowMode;

            // Anti-aliasing description
            if (m_frameBuffer.GetSampleCount() > 1)
            {
                stats.aaDescription = std::format("MSAA {}x", m_frameBuffer.GetSampleCount());
            }
            else
            {
                stats.aaDescription = "Off";
            }

            stats.vSync = vSync;

            // 64-bit camera spatial coordinates and atmospheric background luminance behind the overlay region
            float bgLuminance = 0.83f;
            if (m_camera)
            {
                stats.cameraPosition = m_camera->GetPosition();

                const float fovY        = m_camera->GetFovY();
                const float aspectRatio = m_camera->GetAspectRatio();
                const float tanHalfFov  = std::tan(fovY * 0.5f);

                // Top-right screen region in camera view-space ray direction
                const float camX = 0.75f * tanHalfFov * aspectRatio;
                const float camY = 0.80f * tanHalfFov;
                const Maths::Vec4 rayCamera(camX, camY, 1.0f, 0.0f);

                // Transform view ray into world space
                const Maths::Mat4x4 invView = Maths::Mat4x4(m_camera->GetViewMatrix().Inverted());
                const Maths::Vec3 worldRay  = (invView * rayCamera).ToVec3().Normalised();

                // Physical atmospheric Rayleigh scattering luminance curve:
                // Directly on the horizon rim (elevation <= 0.0): bright pale forward scattering (~0.83).
                // Above 3 degrees elevation (elevation >= 0.05): transitioning into rich blue sky (~0.45 - 0.55).
                // Approaching zenith (elevation >= 0.70): celestial deep blue (~0.38).
                const float elevation = std::max(worldRay.y, 0.0f);
                bgLuminance = std::clamp(0.38f + 0.45f * std::exp(-elevation * 18.0f), 0.35f, 1.0f);
            }
            stats.backgroundLuminance = bgLuminance;

            if (m_overlayPipelineState.GetPipelineState())
            {
                commandList->SetPipelineState(m_overlayPipelineState.GetPipelineState());
            }

            m_debugOverlay->Update(frameIndex, stats, m_width, m_height);
            m_debugOverlay->Render(commandList, frameIndex, m_width, m_height);

            // Restore primary viewport and scissor rect from frame buffer
            commandList->RSSetViewports(1, &m_frameBuffer.GetViewport());
            commandList->RSSetScissorRects(1, &m_frameBuffer.GetScissorRect());
        }

        // Transition output target from RENDER_TARGET back to its idle state
        D3D12_RESOURCE_BARRIER backBufferToPresent{};
        backBufferToPresent.Type                   = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        backBufferToPresent.Flags                  = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        backBufferToPresent.Transition.pResource   = backBuffer;
        backBufferToPresent.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        backBufferToPresent.Transition.StateAfter  = outputIdleState;
        backBufferToPresent.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        commandList->ResourceBarrier(1, &backBufferToPresent);

        // Execute command list on GPU and present frame if targeting a swap chain
        m_commandContext.Execute(commandQueue, frameIndex);
        if (m_offscreenMode)
        {
            m_lastCompletedOffscreenIndex = frameIndex;
            m_offscreenFrameIndex = (m_offscreenFrameIndex + 1) % SwapChain::BufferCount;
        }
        else
        {
            m_swapChain.Present(vSync);
        }
    }

    void Renderer::CreateOffscreenTarget(ID3D12Device* device)
    {
        if (!device || m_width == 0 || m_height == 0)
        {
            return;
        }

        if (!m_offscreenRtvHeap)
        {
            D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc{};
            rtvHeapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
            rtvHeapDesc.NumDescriptors = SwapChain::BufferCount;
            rtvHeapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
            rtvHeapDesc.NodeMask       = 0;
            HR_CHECK(device->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(&m_offscreenRtvHeap)));
        }

        const UINT rtvStride = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        const D3D12_CPU_DESCRIPTOR_HANDLE rtvStart = m_offscreenRtvHeap->GetCPUDescriptorHandleForHeapStart();

        D3D12_HEAP_PROPERTIES heapProps{};
        heapProps.Type                 = D3D12_HEAP_TYPE_DEFAULT;
        heapProps.CPUPageProperty      = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
        heapProps.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;

        D3D12_RESOURCE_DESC resourceDesc{};
        resourceDesc.Dimension          = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        resourceDesc.Alignment          = 0;
        resourceDesc.Width              = m_width;
        resourceDesc.Height             = m_height;
        resourceDesc.DepthOrArraySize   = 1;
        resourceDesc.MipLevels          = 1;
        resourceDesc.Format             = SwapChain::BackBufferFormat;
        resourceDesc.SampleDesc.Count   = 1;
        resourceDesc.SampleDesc.Quality = 0;
        resourceDesc.Layout             = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        resourceDesc.Flags              = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

        D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
        rtvDesc.Format               = SwapChain::BackBufferFormat;
        rtvDesc.ViewDimension        = D3D12_RTV_DIMENSION_TEXTURE2D;
        rtvDesc.Texture2D.MipSlice   = 0;
        rtvDesc.Texture2D.PlaneSlice = 0;

        for (UINT i = 0; i < SwapChain::BufferCount; ++i)
        {
            m_offscreenTargets[i].Reset();

            HR_CHECK(device->CreateCommittedResource(
                &heapProps,
                D3D12_HEAP_FLAG_NONE,
                &resourceDesc,
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                nullptr,
                IID_PPV_ARGS(&m_offscreenTargets[i])
            ));

            D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = rtvStart;
            rtvHandle.ptr += static_cast<SIZE_T>(i) * rtvStride;
            device->CreateRenderTargetView(m_offscreenTargets[i].Get(), &rtvDesc, rtvHandle);
        }

        m_offscreenFrameIndex = 0;
        m_lastCompletedOffscreenIndex = 0;
    }

    void Renderer::CopyEnvironmentSettingsFrom(const Renderer& source) noexcept
    {
        SetClearColor(source.m_clearColor);
        SetFogColour(source.m_fogColor);
        SetFogParams(source.m_fogParams);
        SetAmbientColor(source.m_ambientColor);
        SetAtmosphereParameters(
            source.m_rayleighParams,
            source.m_mieParams,
            source.m_ozoneParams,
            source.m_atmosphereParams
        );
        SetBloomIntensity(source.m_bloomIntensity);
        SetAutoExposureEnabled(source.m_enableAutoExposure);
        SetExposureCompensation(source.m_exposureCompensation);
        m_colorGradeParams  = source.m_colorGradeParams;
        m_opticsParams      = source.m_opticsParams;
        m_stellarPhotometry = source.m_stellarPhotometry;
    }

    void Renderer::InitialiseTextureResources(ID3D12Device* device, [[maybe_unused]] ID3D12CommandQueue* commandQueue)
    {
        if (!device)
        {
            return;
        }

        // Allocate shader-visible SRV descriptor heap with headroom for global/post-process targets and per-material PBR texture triplets
        constexpr UINT totalSrvDescriptors = 512;
        D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
        heapDesc.NumDescriptors = totalSrvDescriptors;
        heapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        heapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        heapDesc.NodeMask       = 0;

        HR_CHECK(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&m_srvHeap)));
        m_srvDescriptorSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

        // Allocate RTV descriptor heap for the HDR bloom mip pyramid, auto-exposure targets, and selection outline mask
        constexpr UINT autoExposureRtvCount = 2;
        constexpr UINT selectionMaskRtvCount = 1;
        D3D12_DESCRIPTOR_HEAP_DESC bloomRtvHeapDesc{};
        bloomRtvHeapDesc.NumDescriptors = BloomMipCount + autoExposureRtvCount + selectionMaskRtvCount;
        bloomRtvHeapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        bloomRtvHeapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        bloomRtvHeapDesc.NodeMask       = 0;

        HR_CHECK(device->CreateDescriptorHeap(&bloomRtvHeapDesc, IID_PPV_ARGS(&m_bloomRtvHeap)));
        m_rtvDescriptorSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

        // Allocate single-entry DSV heap for the post-tonemap orientation gizmo depth buffer
        D3D12_DESCRIPTOR_HEAP_DESC gizmoDsvHeapDesc{};
        gizmoDsvHeapDesc.NumDescriptors = 1;
        gizmoDsvHeapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
        gizmoDsvHeapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        gizmoDsvHeapDesc.NodeMask       = 0;
        HR_CHECK(device->CreateDescriptorHeap(&gizmoDsvHeapDesc, IID_PPV_ARGS(&m_gizmoDsvHeap)));

        // Initialise Cascaded Directional Shadows depth array SRV at descriptor slot 27 (register t28)
        constexpr uint32_t shadowSrvSlot = 27;
        D3D12_CPU_DESCRIPTOR_HANDLE shadowHandle = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
        shadowHandle.ptr += shadowSrvSlot * m_srvDescriptorSize;
        m_cascadedShadowMap.CreateShaderResourceView(device, shadowHandle);

        // Initialise 8K ESA Gaia DR3 survey map at descriptor slot 31 (register t32)
        constexpr uint32_t celestialSrvSlot = 31;
        D3D12_CPU_DESCRIPTOR_HANDLE celestialHandle = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
        celestialHandle.ptr += celestialSrvSlot * m_srvDescriptorSize;

        constexpr std::string_view skyboxAssetPath = "environment/celestial/gaia_dr3_photometry_8k.dds";
        bool hasSkyboxSrv = false;

        if (Engine::Assets::IsInitialised())
        {
            m_skyboxTextureHandle = Engine::Assets::Load<Texture>(skyboxAssetPath);
            if (const Texture* sharedSkybox = Engine::Assets::TryGet(m_skyboxTextureHandle))
            {
                sharedSkybox->CreateShaderResourceView(device, celestialHandle);
                hasSkyboxSrv = true;
            }
        }
        else
        {
            const std::filesystem::path skyboxPath = "resources/environment/celestial/gaia_dr3_photometry_8k.dds";
            if (std::filesystem::exists(skyboxPath) && commandQueue)
            {
                ComPtr<ID3D12CommandAllocator> uploadAlloc;
                HR_CHECK(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&uploadAlloc)));

                ComPtr<ID3D12GraphicsCommandList> uploadCmdList;
                HR_CHECK(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, uploadAlloc.Get(), nullptr, IID_PPV_ARGS(&uploadCmdList)));

                ComPtr<ID3D12Resource> staging;
                m_skyboxTexture = Texture::LoadFromDds(device, uploadCmdList.Get(), skyboxPath, staging, "GaiaDR3Photometry8K");

                if (m_skyboxTexture)
                {
                    HR_CHECK(uploadCmdList->Close());
                    ID3D12CommandList* const ppCmdLists[] = { uploadCmdList.Get() };
                    commandQueue->ExecuteCommandLists(1, ppCmdLists);

                    ComPtr<ID3D12Fence> fence;
                    HR_CHECK(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));
                    HR_CHECK(commandQueue->Signal(fence.Get(), 1));

                    HANDLE eventHandle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
                    if (eventHandle)
                    {
                        if (fence->GetCompletedValue() < 1)
                        {
                            HR_CHECK(fence->SetEventOnCompletion(1, eventHandle));
                            WaitForSingleObject(eventHandle, INFINITE);
                        }
                        CloseHandle(eventHandle);
                    }

                    m_skyboxTexture->CreateShaderResourceView(device, celestialHandle);
                    hasSkyboxSrv = true;
                }
            }
        }

        if (!hasSkyboxSrv)
        {
            // Null SRV fallback preventing unbound descriptor faults
            D3D12_SHADER_RESOURCE_VIEW_DESC nullSrvDesc{};
            nullSrvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            nullSrvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
            nullSrvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            nullSrvDesc.TextureCube.MostDetailedMip = 0;
            nullSrvDesc.TextureCube.MipLevels = 1;
            nullSrvDesc.TextureCube.ResourceMinLODClamp = 0.0f;
            device->CreateShaderResourceView(nullptr, &nullSrvDesc, celestialHandle);
        }

        // Initialise 1x1 fallback PBR textures (white albedo/roughness, flat tangent-space normal) at slots 48..50 (t49..t51)
        constexpr uint32_t defaultMaterialSrvSlot = 48u;
        m_materialTextureBindings.clear();
        m_nextMaterialSrvSlot = 51u;

        if (commandQueue)
        {
            ComPtr<ID3D12CommandAllocator> uploadAlloc;
            HR_CHECK(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&uploadAlloc)));

            ComPtr<ID3D12GraphicsCommandList> uploadCmdList;
            HR_CHECK(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, uploadAlloc.Get(), nullptr, IID_PPV_ARGS(&uploadCmdList)));

            constexpr uint32_t whitePixel      = 0xFFFFFFFFu;
            constexpr uint32_t flatNormalPixel = 0xFFFF8080u; // R=128, G=128, B=255, A=255
            ComPtr<ID3D12Resource> whiteStaging;
            ComPtr<ID3D12Resource> normalStaging;
            m_defaultWhiteTexture      = Texture::Create2D(device, uploadCmdList.Get(), &whitePixel, 1u, 1u, DXGI_FORMAT_R8G8B8A8_UNORM, whiteStaging, "DefaultWhite1x1");
            m_defaultFlatNormalTexture = Texture::Create2D(device, uploadCmdList.Get(), &flatNormalPixel, 1u, 1u, DXGI_FORMAT_R8G8B8A8_UNORM, normalStaging, "DefaultFlatNormal1x1");

            HR_CHECK(uploadCmdList->Close());
            ID3D12CommandList* const ppCmdLists[] = { uploadCmdList.Get() };
            commandQueue->ExecuteCommandLists(1, ppCmdLists);

            ComPtr<ID3D12Fence> fence;
            HR_CHECK(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));
            HR_CHECK(commandQueue->Signal(fence.Get(), 1));

            HANDLE eventHandle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            if (eventHandle)
            {
                if (fence->GetCompletedValue() < 1)
                {
                    HR_CHECK(fence->SetEventOnCompletion(1, eventHandle));
                    WaitForSingleObject(eventHandle, INFINITE);
                }
                CloseHandle(eventHandle);
            }
        }

        const D3D12_CPU_DESCRIPTOR_HANDLE srvCpuStart = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
        for (uint32_t offset = 0; offset < 3u; ++offset)
        {
            D3D12_CPU_DESCRIPTOR_HANDLE slotHandle = srvCpuStart;
            slotHandle.ptr += static_cast<SIZE_T>(defaultMaterialSrvSlot + offset) * m_srvDescriptorSize;
            const Texture* fallbackTex = (offset == 1u) ? m_defaultFlatNormalTexture.get() : m_defaultWhiteTexture.get();
            if (fallbackTex)
            {
                fallbackTex->CreateShaderResourceView(device, slotHandle);
            }
            else
            {
                D3D12_SHADER_RESOURCE_VIEW_DESC null2dDesc{};
                null2dDesc.Format                        = DXGI_FORMAT_R8G8B8A8_UNORM;
                null2dDesc.ViewDimension                 = D3D12_SRV_DIMENSION_TEXTURE2D;
                null2dDesc.Shader4ComponentMapping       = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
                null2dDesc.Texture2D.MostDetailedMip     = 0;
                null2dDesc.Texture2D.MipLevels           = 1;
                null2dDesc.Texture2D.ResourceMinLODClamp = 0.0f;
                device->CreateShaderResourceView(nullptr, &null2dDesc, slotHandle);
            }
        }

        // Bind resolved HDR scene texture to descriptor slot 32 (register t33) and allocate bloom, auto-exposure, and gizmo depth targets
        UpdatePostProcessSrv(device);
        CreateBloomResources(device);
        CreateAutoExposureResources(device);
        CreateSelectionOutlineResources(device);
        CreateGizmoDepthBuffer(device);
    }

    D3D12_GPU_DESCRIPTOR_HANDLE Renderer::ResolveMaterialTextureTable(
        ID3D12Device* device,
        const Material* material,
        uint32_t& outTextureFlags)
    {
        outTextureFlags = 0u;
        if (!device || !m_srvHeap)
        {
            return D3D12_GPU_DESCRIPTOR_HANDLE{ 0 };
        }

        constexpr uint32_t defaultMaterialSrvSlot = 48u;
        constexpr uint32_t maxSrvDescriptors      = 512u;
        const D3D12_GPU_DESCRIPTOR_HANDLE gpuStart = m_srvHeap->GetGPUDescriptorHandleForHeapStart();

        auto slotGpuHandle = [&](uint32_t slot) noexcept -> D3D12_GPU_DESCRIPTOR_HANDLE
        {
            D3D12_GPU_DESCRIPTOR_HANDLE h = gpuStart;
            h.ptr += static_cast<UINT64>(slot) * m_srvDescriptorSize;
            return h;
        };

        if (!material)
        {
            return slotGpuHandle(defaultMaterialSrvSlot);
        }

        const Texture* albedoTex    = Engine::Assets::TryGet(material->GetAlbedoTexture());
        const Texture* normalTex    = Engine::Assets::TryGet(material->GetNormalTexture());
        const Texture* roughnessTex = Engine::Assets::TryGet(material->GetRoughnessTexture());

        if (albedoTex)
        {
            outTextureFlags |= (1u << 0u);
        }
        if (normalTex)
        {
            outTextureFlags |= (1u << 1u);
        }
        if (roughnessTex)
        {
            outTextureFlags |= (1u << 2u);
        }

        if (outTextureFlags == 0u)
        {
            return slotGpuHandle(defaultMaterialSrvSlot);
        }

        auto [it, inserted] = m_materialTextureBindings.try_emplace(material->GetId());
        MaterialTextureBinding& binding = it->second;
        if (inserted)
        {
            if (m_nextMaterialSrvSlot + 3u > maxSrvDescriptors)
            {
                m_materialTextureBindings.erase(it);
                outTextureFlags = 0u;
                return slotGpuHandle(defaultMaterialSrvSlot);
            }
            binding.srvBaseSlot = m_nextMaterialSrvSlot;
            m_nextMaterialSrvSlot += 3u;
        }

        const bool needsUpdate = inserted ||
            binding.albedoTexture    != albedoTex ||
            binding.normalTexture    != normalTex ||
            binding.roughnessTexture != roughnessTex;

        if (needsUpdate)
        {
            const D3D12_CPU_DESCRIPTOR_HANDLE cpuStart = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
            const Texture* resolvedTextures[3] = {
                albedoTex    ? albedoTex    : m_defaultWhiteTexture.get(),
                normalTex    ? normalTex    : m_defaultFlatNormalTexture.get(),
                roughnessTex ? roughnessTex : m_defaultWhiteTexture.get()
            };

            for (uint32_t i = 0; i < 3u; ++i)
            {
                if (resolvedTextures[i])
                {
                    D3D12_CPU_DESCRIPTOR_HANDLE dstHandle = cpuStart;
                    dstHandle.ptr += static_cast<SIZE_T>(binding.srvBaseSlot + i) * m_srvDescriptorSize;
                    resolvedTextures[i]->CreateShaderResourceView(device, dstHandle);
                }
            }

            binding.albedoTexture    = albedoTex;
            binding.normalTexture    = normalTex;
            binding.roughnessTexture = roughnessTex;
        }

        return slotGpuHandle(binding.srvBaseSlot);
    }

    void Renderer::CreateGizmoDepthBuffer(ID3D12Device* device)
    {
        if (!device || !m_gizmoDsvHeap || m_width == 0 || m_height == 0)
        {
            return;
        }

        m_gizmoDepthBuffer.Reset();

        D3D12_HEAP_PROPERTIES defaultHeapProps{};
        defaultHeapProps.Type                 = D3D12_HEAP_TYPE_DEFAULT;
        defaultHeapProps.CPUPageProperty      = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
        defaultHeapProps.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
        defaultHeapProps.CreationNodeMask     = 1;
        defaultHeapProps.VisibleNodeMask      = 1;

        D3D12_RESOURCE_DESC depthDesc{};
        depthDesc.Dimension        = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        depthDesc.Width            = m_width;
        depthDesc.Height           = m_height;
        depthDesc.DepthOrArraySize = 1;
        depthDesc.MipLevels        = 1;
        depthDesc.Format           = DXGI_FORMAT_D32_FLOAT;
        depthDesc.SampleDesc.Count = 1;
        depthDesc.Layout           = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        depthDesc.Flags            = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

        D3D12_CLEAR_VALUE clearValue{};
        clearValue.Format               = DXGI_FORMAT_D32_FLOAT;
        clearValue.DepthStencil.Depth   = 0.0f;
        clearValue.DepthStencil.Stencil = 0;

        HR_CHECK(device->CreateCommittedResource(
            &defaultHeapProps,
            D3D12_HEAP_FLAG_NONE,
            &depthDesc,
            D3D12_RESOURCE_STATE_DEPTH_WRITE,
            &clearValue,
            IID_PPV_ARGS(&m_gizmoDepthBuffer)
        ));

        D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
        dsvDesc.Format        = DXGI_FORMAT_D32_FLOAT;
        dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
        dsvDesc.Flags         = D3D12_DSV_FLAG_NONE;
        device->CreateDepthStencilView(m_gizmoDepthBuffer.Get(), &dsvDesc, m_gizmoDsvHeap->GetCPUDescriptorHandleForHeapStart());
    }

    void Renderer::CreateAutoExposureResources(ID3D12Device* device)
    {
        if (!device || !m_srvHeap || !m_bloomRtvHeap)
        {
            return;
        }

        m_luminanceMeterTexture.Reset();
        m_exposureTarget.Reset();
        m_exposureHistory.Reset();
        m_selectionMaskMsaaTexture.Reset();
        m_selectionMaskTexture.Reset();
        m_selectionMeshHandle = Engine::AssetHandle<Mesh>::Invalid();
        m_selectionMesh.reset();

        D3D12_HEAP_PROPERTIES defaultHeapProps{};
        defaultHeapProps.Type                 = D3D12_HEAP_TYPE_DEFAULT;
        defaultHeapProps.CPUPageProperty      = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
        defaultHeapProps.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
        defaultHeapProps.CreationNodeMask     = 1;
        defaultHeapProps.VisibleNodeMask      = 1;

        // 16x16 centre-weighted log-luminance metering target (RTV slot BloomMipCount, SRV slot 38 -> register t39)
        constexpr DXGI_FORMAT meterFormat = DXGI_FORMAT_R16G16_FLOAT;
        D3D12_RESOURCE_DESC meterDesc{};
        meterDesc.Dimension          = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        meterDesc.Width              = LuminanceMeterSize;
        meterDesc.Height             = LuminanceMeterSize;
        meterDesc.DepthOrArraySize   = 1;
        meterDesc.MipLevels          = 1;
        meterDesc.Format             = meterFormat;
        meterDesc.SampleDesc.Count   = 1;
        meterDesc.Layout             = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        meterDesc.Flags              = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

        HR_CHECK(device->CreateCommittedResource(
            &defaultHeapProps,
            D3D12_HEAP_FLAG_NONE,
            &meterDesc,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
            nullptr,
            IID_PPV_ARGS(&m_luminanceMeterTexture)
        ));

        D3D12_CPU_DESCRIPTOR_HANDLE meterRtv = m_bloomRtvHeap->GetCPUDescriptorHandleForHeapStart();
        meterRtv.ptr += static_cast<SIZE_T>(BloomMipCount) * m_rtvDescriptorSize;
        D3D12_RENDER_TARGET_VIEW_DESC meterRtvDesc{};
        meterRtvDesc.Format        = meterFormat;
        meterRtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        device->CreateRenderTargetView(m_luminanceMeterTexture.Get(), &meterRtvDesc, meterRtv);

        constexpr uint32_t meterSrvSlot = 38;
        D3D12_CPU_DESCRIPTOR_HANDLE meterSrv = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
        meterSrv.ptr += static_cast<SIZE_T>(meterSrvSlot) * m_srvDescriptorSize;
        D3D12_SHADER_RESOURCE_VIEW_DESC meterSrvDesc{};
        meterSrvDesc.Format                    = meterFormat;
        meterSrvDesc.ViewDimension             = D3D12_SRV_DIMENSION_TEXTURE2D;
        meterSrvDesc.Shader4ComponentMapping   = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        meterSrvDesc.Texture2D.MostDetailedMip = 0;
        meterSrvDesc.Texture2D.MipLevels       = 1;
        device->CreateShaderResourceView(m_luminanceMeterTexture.Get(), &meterSrvDesc, meterSrv);

        // 1x1 adapted exposure render target (RTV slot BloomMipCount + 1) and persistent history SRV (slot 39 -> register t40)
        constexpr DXGI_FORMAT exposureFormat = DXGI_FORMAT_R32_FLOAT;
        D3D12_RESOURCE_DESC exposureDesc{};
        exposureDesc.Dimension        = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        exposureDesc.Width            = 1;
        exposureDesc.Height           = 1;
        exposureDesc.DepthOrArraySize = 1;
        exposureDesc.MipLevels        = 1;
        exposureDesc.Format           = exposureFormat;
        exposureDesc.SampleDesc.Count = 1;
        exposureDesc.Layout           = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        exposureDesc.Flags            = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

        HR_CHECK(device->CreateCommittedResource(
            &defaultHeapProps,
            D3D12_HEAP_FLAG_NONE,
            &exposureDesc,
            D3D12_RESOURCE_STATE_RENDER_TARGET,
            nullptr,
            IID_PPV_ARGS(&m_exposureTarget)
        ));

        D3D12_CPU_DESCRIPTOR_HANDLE exposureRtv = m_bloomRtvHeap->GetCPUDescriptorHandleForHeapStart();
        exposureRtv.ptr += static_cast<SIZE_T>(BloomMipCount + 1u) * m_rtvDescriptorSize;
        D3D12_RENDER_TARGET_VIEW_DESC exposureRtvDesc{};
        exposureRtvDesc.Format        = exposureFormat;
        exposureRtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        device->CreateRenderTargetView(m_exposureTarget.Get(), &exposureRtvDesc, exposureRtv);

        D3D12_RESOURCE_DESC historyDesc = exposureDesc;
        historyDesc.Flags = D3D12_RESOURCE_FLAG_NONE;
        HR_CHECK(device->CreateCommittedResource(
            &defaultHeapProps,
            D3D12_HEAP_FLAG_NONE,
            &historyDesc,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
            nullptr,
            IID_PPV_ARGS(&m_exposureHistory)
        ));

        constexpr uint32_t exposureSrvSlot = 39;
        D3D12_CPU_DESCRIPTOR_HANDLE exposureSrv = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
        exposureSrv.ptr += static_cast<SIZE_T>(exposureSrvSlot) * m_srvDescriptorSize;
        D3D12_SHADER_RESOURCE_VIEW_DESC exposureSrvDesc{};
        exposureSrvDesc.Format                    = exposureFormat;
        exposureSrvDesc.ViewDimension             = D3D12_SRV_DIMENSION_TEXTURE2D;
        exposureSrvDesc.Shader4ComponentMapping   = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        exposureSrvDesc.Texture2D.MostDetailedMip = 0;
        exposureSrvDesc.Texture2D.MipLevels       = 1;
        device->CreateShaderResourceView(m_exposureHistory.Get(), &exposureSrvDesc, exposureSrv);
    }

    void Renderer::CreateBloomResources(ID3D12Device* device)
    {
        if (!device || !m_srvHeap || !m_bloomRtvHeap || m_width == 0 || m_height == 0)
        {
            return;
        }

        const DXGI_FORMAT bloomFormat = m_frameBuffer.GetRtvFormat();
        constexpr uint32_t bloomBaseSrvSlot = 33;

        uint32_t mipWidth  = std::max(m_width / 2u, 1u);
        uint32_t mipHeight = std::max(m_height / 2u, 1u);

        D3D12_HEAP_PROPERTIES defaultHeapProps{};
        defaultHeapProps.Type                 = D3D12_HEAP_TYPE_DEFAULT;
        defaultHeapProps.CPUPageProperty      = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
        defaultHeapProps.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
        defaultHeapProps.CreationNodeMask     = 1;
        defaultHeapProps.VisibleNodeMask      = 1;

        for (uint32_t mipIndex = 0; mipIndex < BloomMipCount; ++mipIndex)
        {
            BloomMip& mip = m_bloomMips[mipIndex];
            mip.texture.Reset();
            mip.width  = mipWidth;
            mip.height = mipHeight;

            D3D12_RESOURCE_DESC mipDesc{};
            mipDesc.Dimension          = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            mipDesc.Alignment          = 0;
            mipDesc.Width              = mipWidth;
            mipDesc.Height             = mipHeight;
            mipDesc.DepthOrArraySize   = 1;
            mipDesc.MipLevels          = 1;
            mipDesc.Format             = bloomFormat;
            mipDesc.SampleDesc.Count   = 1;
            mipDesc.SampleDesc.Quality = 0;
            mipDesc.Layout             = D3D12_TEXTURE_LAYOUT_UNKNOWN;
            mipDesc.Flags              = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

            HR_CHECK(device->CreateCommittedResource(
                &defaultHeapProps,
                D3D12_HEAP_FLAG_NONE,
                &mipDesc,
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                nullptr,
                IID_PPV_ARGS(&mip.texture)
            ));

            D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = m_bloomRtvHeap->GetCPUDescriptorHandleForHeapStart();
            rtvHandle.ptr += static_cast<SIZE_T>(mipIndex) * m_rtvDescriptorSize;

            D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
            rtvDesc.Format               = bloomFormat;
            rtvDesc.ViewDimension        = D3D12_RTV_DIMENSION_TEXTURE2D;
            rtvDesc.Texture2D.MipSlice   = 0;
            rtvDesc.Texture2D.PlaneSlice = 0;
            device->CreateRenderTargetView(mip.texture.Get(), &rtvDesc, rtvHandle);

            D3D12_CPU_DESCRIPTOR_HANDLE srvHandle = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
            srvHandle.ptr += static_cast<SIZE_T>(bloomBaseSrvSlot + mipIndex) * m_srvDescriptorSize;

            D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
            srvDesc.Format                        = bloomFormat;
            srvDesc.ViewDimension                 = D3D12_SRV_DIMENSION_TEXTURE2D;
            srvDesc.Shader4ComponentMapping       = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            srvDesc.Texture2D.MostDetailedMip     = 0;
            srvDesc.Texture2D.MipLevels           = 1;
            srvDesc.Texture2D.PlaneSlice          = 0;
            srvDesc.Texture2D.ResourceMinLODClamp = 0.0f;
            device->CreateShaderResourceView(mip.texture.Get(), &srvDesc, srvHandle);

            mipWidth  = std::max(mipWidth / 2u, 1u);
            mipHeight = std::max(mipHeight / 2u, 1u);
        }
    }

    void Renderer::CreateSelectionOutlineResources(ID3D12Device* device)
    {
        if (!device || !m_srvHeap || !m_bloomRtvHeap || m_width == 0 || m_height == 0 ||
            !m_selectionOutlinePipelineState.GetPipelineState())
        {
            return;
        }

        m_selectionMaskMsaaTexture.Reset();
        m_selectionMaskTexture.Reset();

        D3D12_HEAP_PROPERTIES defaultHeapProps{};
        defaultHeapProps.Type                 = D3D12_HEAP_TYPE_DEFAULT;
        defaultHeapProps.CPUPageProperty      = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
        defaultHeapProps.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
        defaultHeapProps.CreationNodeMask     = 1;
        defaultHeapProps.VisibleNodeMask      = 1;

        const UINT sampleCount = std::max(m_frameBuffer.GetSampleCount(), 1u);

        D3D12_RESOURCE_DESC msaaDesc{};
        msaaDesc.Dimension          = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        msaaDesc.Alignment          = 0;
        msaaDesc.Width              = m_width;
        msaaDesc.Height             = m_height;
        msaaDesc.DepthOrArraySize   = 1;
        msaaDesc.MipLevels          = 1;
        msaaDesc.Format             = DXGI_FORMAT_R8_UNORM;
        msaaDesc.SampleDesc.Count   = sampleCount;
        msaaDesc.SampleDesc.Quality = 0;
        msaaDesc.Layout             = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        msaaDesc.Flags              = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

        const float clearZero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        D3D12_CLEAR_VALUE clearValue{};
        clearValue.Format = DXGI_FORMAT_R8_UNORM;
        std::memcpy(clearValue.Color, clearZero, sizeof(clearZero));

        HR_CHECK(device->CreateCommittedResource(
            &defaultHeapProps,
            D3D12_HEAP_FLAG_NONE,
            &msaaDesc,
            D3D12_RESOURCE_STATE_RENDER_TARGET,
            &clearValue,
            IID_PPV_ARGS(&m_selectionMaskMsaaTexture)
        ));

        D3D12_RESOURCE_DESC resolvedDesc = msaaDesc;
        resolvedDesc.SampleDesc.Count    = 1;
        resolvedDesc.Flags               = D3D12_RESOURCE_FLAG_NONE;

        HR_CHECK(device->CreateCommittedResource(
            &defaultHeapProps,
            D3D12_HEAP_FLAG_NONE,
            &resolvedDesc,
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
            nullptr,
            IID_PPV_ARGS(&m_selectionMaskTexture)
        ));

        D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = m_bloomRtvHeap->GetCPUDescriptorHandleForHeapStart();
        rtvHandle.ptr += static_cast<SIZE_T>(BloomMipCount + 2) * m_rtvDescriptorSize;

        D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
        rtvDesc.Format        = DXGI_FORMAT_R8_UNORM;
        rtvDesc.ViewDimension = (sampleCount > 1) ? D3D12_RTV_DIMENSION_TEXTURE2DMS : D3D12_RTV_DIMENSION_TEXTURE2D;
        device->CreateRenderTargetView(m_selectionMaskMsaaTexture.Get(), &rtvDesc, rtvHandle);

        constexpr uint32_t selectionMaskSrvSlot = 40; // register t41
        D3D12_CPU_DESCRIPTOR_HANDLE srvHandle = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
        srvHandle.ptr += static_cast<SIZE_T>(selectionMaskSrvSlot) * m_srvDescriptorSize;

        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
        srvDesc.Format                        = DXGI_FORMAT_R8_UNORM;
        srvDesc.ViewDimension                 = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Shader4ComponentMapping       = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srvDesc.Texture2D.MostDetailedMip     = 0;
        srvDesc.Texture2D.MipLevels           = 1;
        srvDesc.Texture2D.PlaneSlice          = 0;
        srvDesc.Texture2D.ResourceMinLODClamp = 0.0f;
        device->CreateShaderResourceView(m_selectionMaskTexture.Get(), &srvDesc, srvHandle);
    }

    void Renderer::UpdatePostProcessSrv(ID3D12Device* device) noexcept
    {
        if (!device || !m_srvHeap)
        {
            return;
        }

        ID3D12Resource* hdrResource = m_frameBuffer.GetResolvedTarget();
        if (!hdrResource)
        {
            return;
        }

        constexpr uint32_t postProcessSrvSlot = 32;
        D3D12_CPU_DESCRIPTOR_HANDLE hdrSrvHandle = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
        hdrSrvHandle.ptr += postProcessSrvSlot * m_srvDescriptorSize;

        D3D12_SHADER_RESOURCE_VIEW_DESC hdrSrvDesc{};
        hdrSrvDesc.Format                        = m_frameBuffer.GetRtvFormat();
        hdrSrvDesc.ViewDimension                 = D3D12_SRV_DIMENSION_TEXTURE2D;
        hdrSrvDesc.Shader4ComponentMapping       = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        hdrSrvDesc.Texture2D.MostDetailedMip     = 0;
        hdrSrvDesc.Texture2D.MipLevels           = 1;
        hdrSrvDesc.Texture2D.PlaneSlice          = 0;
        hdrSrvDesc.Texture2D.ResourceMinLODClamp = 0.0f;

        device->CreateShaderResourceView(hdrResource, &hdrSrvDesc, hdrSrvHandle);
    }

    D3D12_CPU_DESCRIPTOR_HANDLE Renderer::GetShadowMapSrvHandle() const noexcept
    {
        if (!m_srvHeap)
        {
            return D3D12_CPU_DESCRIPTOR_HANDLE{ 0 };
        }
        constexpr uint32_t shadowSrvSlot = 27;
        D3D12_CPU_DESCRIPTOR_HANDLE handle = m_srvHeap->GetCPUDescriptorHandleForHeapStart();
        handle.ptr += shadowSrvSlot * m_srvDescriptorSize;
        return handle;
    }

    void Renderer::OnSceneInitialised() noexcept
    {
        // Emit renderer initialisation message if not already output during material staging
        if (!s_initialised)
        {
            Renderer::MarkInitialised();

            Core::Logger::LogInfo("[Renderer] Renderer initialised successfully.");
        }
    }
}
