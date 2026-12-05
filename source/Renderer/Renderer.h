// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "DxCheck.h"
#include "SwapChain.h"
#include "CommandContext.h"
#include "PipelineState.h"
#include "ConstantBuffer.h"
#include "VertexBuffer.h"
#include "IndexBuffer.h"
#include "Mesh.h"
#include "RenderItem.h"
#include "Engine/AssetHandle.h"
#include "Engine/Camera.h"

#include <d3d12.h>
#include <array>
#include <cstdint>
#include <span>
#include <vector>
#include <memory>
#include <string>
#include <unordered_map>
#include <optional>

#include "SceneConstantBuffer.h"
#include "Engine/DebugOverlay.h"
#include "RenderBatch.h"
#include "DynamicUploadBuffer.h"
#include "FrameBuffer.h"
#include "Texture.h"
#include "CascadedShadowMap.h"

namespace Sandbox3D::Renderer
{
    using Engine::Camera;
    using Microsoft::WRL::ComPtr;

    // Orchestrates rendering passes, pipeline execution, and frame presentations
    class Renderer final
    {
    public:
        Renderer() = default;
        ~Renderer() = default;

        Renderer(const Renderer&) = delete;
        Renderer& operator=(const Renderer&) = delete;
        Renderer(Renderer&&) noexcept = default;
        Renderer& operator=(Renderer&&) noexcept = default;

        void Initialise(
            IDXGIFactory6* factory,
            ID3D12Device* device,
            ID3D12CommandQueue* commandQueue,
            HWND hwnd,
            uint32_t width,
            uint32_t height,
            const std::wstring& gpuDescription = {}
        );

        void InitialiseOffscreen(
            IDXGIFactory6* factory,
            ID3D12Device* device,
            ID3D12CommandQueue* commandQueue,
            uint32_t width,
            uint32_t height,
            const std::wstring& gpuDescription = {}
        );

        [[nodiscard]] ID3D12Resource* GetOffscreenResource() const noexcept { return m_offscreenTargets[m_lastCompletedOffscreenIndex].Get(); }
        [[nodiscard]] ID3D12Resource* GetOffscreenResource(UINT index) const noexcept { return m_offscreenTargets[index % SwapChain::BufferCount].Get(); }
        [[nodiscard]] UINT GetOffscreenIndex() const noexcept { return m_lastCompletedOffscreenIndex; }
        [[nodiscard]] bool IsOffscreen() const noexcept { return m_offscreenMode; }
        void CopyEnvironmentSettingsFrom(const Renderer& source) noexcept;

        void Shutdown(ID3D12CommandQueue* commandQueue) noexcept;
        void OnResize(ID3D12Device* device, ID3D12CommandQueue* commandQueue, uint32_t width, uint32_t height);
        void Render(
            ID3D12CommandQueue* commandQueue,
            std::span<const RenderItem> renderItems = {},
            std::span<const GpuLight> lights = {},
            bool vSync = true,
            size_t totalSceneItems = 0,
            float updatesPerSecond = 60.0f,
            float targetUps = 60.0f
        );

        void SetTargetFps(float targetFps) noexcept { m_targetFps = (targetFps > 0.0f) ? targetFps : 120.0f; }
        void SetTargetUps(float targetUps) noexcept { m_targetUps = (targetUps > 0.0f) ? targetUps : 60.0f; }

        // Camera binding (non-owning pointer interface)
        void SetCamera(Camera* camera) noexcept
        {
            m_camera = camera ? camera : &m_fallbackCamera;
            if (m_width > 0 && m_height > 0)
            {
                m_camera->UpdateAspectRatio(static_cast<float>(m_width) / static_cast<float>(m_height));
            }
        }
        [[nodiscard]] Camera* GetCamera() noexcept { return m_camera; }
        [[nodiscard]] const Camera* GetCamera() const noexcept { return m_camera; }

        // Scene ambient lighting configuration
        void SetAmbientColor(const Maths::Vec4& ambient) noexcept { m_ambientColor = ambient; }

        // Clear colour (background and sky) configuration
        void SetClearColor(const Maths::Vec4& color) noexcept
        {
            m_clearColor = color;
            m_frameBuffer.SetClearColor(color);
        }

        [[nodiscard]] const FrameBuffer& GetFrameBuffer() const noexcept { return m_frameBuffer; }
        [[nodiscard]] FrameBuffer& GetFrameBuffer() noexcept { return m_frameBuffer; }

        // Atmospheric aerial perspective and fog configuration
        void SetFogColour(const Maths::Vec4& color) noexcept { m_fogColor = color; }
        void SetFogParams(const Maths::Vec4& params) noexcept { m_fogParams = params; }
        void SetFogParams(float start, float end, float density) noexcept { m_fogParams = Maths::Vec4(start, end, density, 0.0f); }

        // Orientation gizmo management
        void SetShowGizmo(bool show) noexcept { m_showGizmo = show; }

        // Editor selection silhouette highlight
        void SetSelectionHighlight(Engine::AssetHandle<Mesh> meshHandle, const Maths::Mat4x4D& worldMatrix) noexcept
        {
            m_selectionMeshHandle  = meshHandle;
            m_selectionMesh.reset();
            m_selectionWorldMatrix = worldMatrix;
        }
        void SetSelectionHighlight(std::shared_ptr<Mesh> mesh, const Maths::Mat4x4D& worldMatrix) noexcept
        {
            m_selectionMeshHandle  = Engine::AssetHandle<Mesh>::Invalid();
            m_selectionMesh        = std::move(mesh);
            m_selectionWorldMatrix = worldMatrix;
        }
        void ClearSelectionHighlight() noexcept
        {
            m_selectionMeshHandle = Engine::AssetHandle<Mesh>::Invalid();
            m_selectionMesh.reset();
        }

        // Diagnostic text overlay management
        void SetShowOverlay(bool show) noexcept
        {
            const bool wasShown = m_showOverlay;
            m_showOverlay = show;
            if (m_debugOverlay)
            {
                m_debugOverlay->SetVisible(show);
            }
            if (show && !wasShown)
            {
                m_forceTelemetryUpdate = true;
            }
        }
        void ToggleOverlay() noexcept { SetShowOverlay(!m_showOverlay); }
        [[nodiscard]] Engine::DebugOverlay* GetDebugOverlay() noexcept { return m_debugOverlay.get(); }
        [[nodiscard]] const Engine::DebugOverlay* GetDebugOverlay() const noexcept { return m_debugOverlay.get(); }

        // Depth pre-pass configuration
        void SetEnableDepthPrePass(bool enable) noexcept { m_enableDepthPrePass = enable; }
        [[nodiscard]] bool IsDepthPrePassEnabled() const noexcept { return m_enableDepthPrePass; }

        // Cascaded Directional Shadows (CSM) configuration and access
        void SetEnableCascadedShadows(bool enable) noexcept { m_enableCascadedShadows = enable; }
        [[nodiscard]] bool IsCascadedShadowsEnabled() const noexcept { return m_enableCascadedShadows; }
        [[nodiscard]] const CascadedShadowMap& GetCascadedShadowMap() const noexcept { return m_cascadedShadowMap; }
        [[nodiscard]] CascadedShadowMap& GetCascadedShadowMap() noexcept { return m_cascadedShadowMap; }

        // Frame initialization and shadow pass execution
        void BeginFrame(
            ID3D12GraphicsCommandList* commandList,
            std::span<const GpuLight> lights,
            SceneConstantBuffer& commonCbData
        );

        // Cascaded shadow map resource access
        [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE GetShadowMapSrvHandle() const noexcept;

        // Diagnostic initialisation logging
        void OnSceneInitialised() noexcept;

        // Physically based atmospheric scattering parameters
        void SetAtmosphereParameters(
            const Maths::Vec4& rayleighParams,
            const Maths::Vec4& mieParams,
            const Maths::Vec4& ozoneParams,
            const Maths::Vec4& atmosphereParams
        ) noexcept
        {
            m_rayleighParams   = rayleighParams;
            m_mieParams        = mieParams;
            m_ozoneParams      = ozoneParams;
            m_atmosphereParams = atmosphereParams;
        }

        [[nodiscard]] const Maths::Vec4& GetRayleighParams() const noexcept { return m_rayleighParams; }
        [[nodiscard]] const Maths::Vec4& GetMieParams() const noexcept { return m_mieParams; }
        [[nodiscard]] const Maths::Vec4& GetOzoneParams() const noexcept { return m_ozoneParams; }
        [[nodiscard]] const Maths::Vec4& GetAtmosphereParams() const noexcept { return m_atmosphereParams; }

        // Astronomical inverse-square stellar photometry configuration
        void SetStellarPhotometry(const StellarPhotometry& photometry) noexcept { m_stellarPhotometry = photometry; }
        [[nodiscard]] const StellarPhotometry& GetStellarPhotometry() const noexcept { return m_stellarPhotometry; }

        // Post-processing optical bloom and auto-exposure configuration
        void SetBloomIntensity(float intensity) noexcept { m_bloomIntensity = (intensity >= 0.0f) ? intensity : 0.0f; }
        [[nodiscard]] float GetBloomIntensity() const noexcept { return m_bloomIntensity; }
        void SetAutoExposureEnabled(bool enabled) noexcept { m_enableAutoExposure = enabled; }
        [[nodiscard]] bool IsAutoExposureEnabled() const noexcept { return m_enableAutoExposure; }
        void SetExposureCompensation(float exposure) noexcept { m_exposureCompensation = (exposure > 0.0f) ? exposure : 1.0f; }
        [[nodiscard]] float GetExposureCompensation() const noexcept { return m_exposureCompensation; }
        void SetColorGrading(float temperature, float tint, float contrast, float saturation, float shadowToe = 0.0f) noexcept
        {
            m_colorGradeParams = Maths::Vec4(temperature, tint, (contrast > 0.01f) ? contrast : 1.0f, (saturation >= 0.0f) ? saturation : 1.0f);
            m_opticsParams.x   = (shadowToe >= 0.0f) ? shadowToe : 0.0f;
        }
        [[nodiscard]] const Maths::Vec4& GetColorGradeParams() const noexcept { return m_colorGradeParams; }
        void SetLensOptics(float vignetteStrength, float chromaticAberration, float filmGrainStrength = 0.0f) noexcept
        {
            m_opticsParams.y = (vignetteStrength >= 0.0f) ? vignetteStrength : 0.0f;
            m_opticsParams.z = (chromaticAberration >= 0.0f) ? chromaticAberration : 0.0f;
            m_opticsParams.w = (filmGrainStrength >= 0.0f) ? filmGrainStrength : 0.0f;
        }
        [[nodiscard]] const Maths::Vec4& GetOpticsParams() const noexcept { return m_opticsParams; }

    private:
        static constexpr uint32_t BloomMipCount      = 5;
        static constexpr uint32_t LuminanceMeterSize = 16;

        struct BloomMip
        {
            ComPtr<ID3D12Resource> texture;
            uint32_t               width{ 0 };
            uint32_t               height{ 0 };
        };

        void InitialiseInternal(
            IDXGIFactory6* factory,
            ID3D12Device* device,
            ID3D12CommandQueue* commandQueue,
            HWND hwnd,
            uint32_t width,
            uint32_t height,
            const std::wstring& gpuDescription,
            bool offscreen
        );
        void CreateOffscreenTarget(ID3D12Device* device);
        void BuildShaderPipelines(ID3D12Device* device);
        void InitialiseTextureResources(ID3D12Device* device, ID3D12CommandQueue* commandQueue);
        void UpdatePostProcessSrv(ID3D12Device* device) noexcept;
        void CreateBloomResources(ID3D12Device* device);
        void CreateAutoExposureResources(ID3D12Device* device);
        void CreateSelectionOutlineResources(ID3D12Device* device);
        void CreateGizmoDepthBuffer(ID3D12Device* device);

        static void MarkInitialised() noexcept { s_initialised = true; }

        // Pipeline state & material shader lookup
        [[nodiscard]] PipelineState* GetPipelineState(const std::string& shaderName) noexcept;
        [[nodiscard]] const PipelineState* GetPipelineState(const std::string& shaderName) const noexcept;

    private:
        SwapChain                                   m_swapChain;
        CommandContext                              m_commandContext;
        FrameBuffer                                 m_frameBuffer;
        ComPtr<ID3D12DescriptorHeap>                m_srvHeap;
        uint32_t                                    m_srvDescriptorSize{ 0 };
        std::unordered_map<std::string, PipelineState> m_pipelineStates;
        PipelineState                               m_pipelineState;
        PipelineState                               m_unlitPipelineState;
        PipelineState                               m_gizmoPipelineState;
        PipelineState                               m_depthPipelineState;
        PipelineState                               m_skyPipelineState;
        PipelineState                               m_postProcessPipelineState;
        PipelineState                               m_bloomPrefilterPipelineState;
        PipelineState                               m_bloomDownsamplePipelineState;
        PipelineState                               m_bloomUpsamplePipelineState;
        PipelineState                               m_luminanceMeterPipelineState;
        PipelineState                               m_exposureAdaptPipelineState;
        PipelineState                               m_selectionMaskPipelineState;
        PipelineState                               m_selectionOutlinePipelineState;
        PipelineState                               m_overlayPipelineState;
        std::array<BloomMip, BloomMipCount>         m_bloomMips{};
        ComPtr<ID3D12Resource>                      m_luminanceMeterTexture;
        ComPtr<ID3D12Resource>                      m_exposureTarget;
        ComPtr<ID3D12Resource>                      m_exposureHistory;
        ComPtr<ID3D12Resource>                      m_selectionMaskMsaaTexture;
        ComPtr<ID3D12Resource>                      m_selectionMaskTexture;
        Engine::AssetHandle<Mesh>                   m_selectionMeshHandle{};
        std::shared_ptr<Mesh>                       m_selectionMesh;
        Maths::Mat4x4D                              m_selectionWorldMatrix{ Maths::Mat4x4D::Identity() };
        ComPtr<ID3D12Resource>                      m_gizmoDepthBuffer;
        ComPtr<ID3D12DescriptorHeap>                m_gizmoDsvHeap;
        ComPtr<ID3D12DescriptorHeap>                m_bloomRtvHeap;
        uint32_t                                    m_rtvDescriptorSize{ 0 };
        float                                       m_bloomIntensity{ 0.50f };
        bool                                        m_enableAutoExposure{ true };
        float                                       m_exposureCompensation{ 1.0f };
        float                                       m_minAutoExposure{ 0.25f };
        float                                       m_maxAutoExposure{ 1.0f };
        float                                       m_adaptationSpeed{ 1.4f };
        Maths::Vec4                                 m_colorGradeParams{ 0.0f, 0.0f, 1.04f, 1.06f };
        Maths::Vec4                                 m_opticsParams{ 0.0f, 0.28f, 0.0020f, 0.014f };
        uint32_t                                    m_postProcessFrameIndex{ 0 };
        RenderQueue                                 m_renderQueue;
        DynamicUploadBuffer                         m_dynamicConstantBuffer;
        std::shared_ptr<Mesh>                       m_gizmoMesh;
        std::unique_ptr<Engine::DebugOverlay>       m_debugOverlay;

        Camera                                      m_fallbackCamera{};
        Camera*                                     m_camera{ &m_fallbackCamera };

        Maths::Vec4                                 m_clearColor{ 0.718f, 0.865f, 0.986f, 1.0f };
        Maths::Vec4                                 m_fogColor{ 0.718f, 0.865f, 0.986f, 1.0f };
        Maths::Vec4                                 m_fogParams{ 120.0f, 1600.0f, 0.0010f, 0.0f };
        GpuLight                                    m_defaultLight{
            Maths::Vec4(0.0f, 0.0f, 0.0f, 0.0f),
            Maths::Vec4(-0.577f, -0.707f, -0.408f, 0.0f),
            Maths::Vec4(0.9f, 0.9f, 0.95f, 1.0f),
            Maths::Vec4(1.0f, 0.0f, 0.0f, 0.0f)
        };
        Maths::Vec4                                 m_ambientColor{ 0.2f, 0.2f, 0.25f, 1.0f };
        std::string                                 m_gpuName{};
        std::chrono::high_resolution_clock::time_point m_lastFrameTime{};
        float                                       m_targetFps{ 120.0f };
        float                                       m_targetUps{ 60.0f };
        float                                       m_smoothedFps{ 120.0f };
        float                                       m_smoothedFrameTimeMs{ 8.33f };
        float                                       m_fpsTimeAccumulator{ 0.0f };
        uint32_t                                    m_fpsFrameCount{ 0 };
        float                                       m_gizmoSize{ 122.0f };
        float                                       m_gizmoMarginX{ 24.0f };
        float                                       m_gizmoMarginY{ 16.0f };
        uint32_t                                    m_width{ 0 };
        uint32_t                                    m_height{ 0 };
        bool                                        m_showGizmo{ true };
        bool                                        m_showOverlay{ false };
        bool                                        m_enableDepthPrePass{ true };
        bool                                        m_enableCascadedShadows{ true };
        bool                                        m_offscreenMode{ false };
        UINT                                        m_offscreenFrameIndex{ 0 };
        UINT                                        m_lastCompletedOffscreenIndex{ 0 };
        std::array<ComPtr<ID3D12Resource>, SwapChain::BufferCount> m_offscreenTargets;
        ComPtr<ID3D12DescriptorHeap>                m_offscreenRtvHeap;
        bool                                        m_isInitialised{ false };
        Maths::Vec4                                 m_rayleighParams{};
        Maths::Vec4                                 m_mieParams{};
        Maths::Vec4                                 m_ozoneParams{};
        Maths::Vec4                                 m_atmosphereParams{};
        StellarPhotometry                           m_stellarPhotometry{};
        // Helper for building material texture descriptor tables
        struct MaterialTextureBinding
        {
            uint32_t       srvBaseSlot{ 0 };
            const Texture* albedoTexture{ nullptr };
            const Texture* normalTexture{ nullptr };
            const Texture* roughnessTexture{ nullptr };
        };

        [[nodiscard]] D3D12_GPU_DESCRIPTOR_HANDLE ResolveMaterialTextureTable(
            ID3D12Device* device,
            const Material* material,
            uint32_t& outTextureFlags
        );

        CascadedShadowMap                           m_cascadedShadowMap;
        Engine::AssetHandle<Texture>                m_skyboxTextureHandle;
        std::shared_ptr<Texture>                    m_skyboxTexture;
        std::shared_ptr<Texture>                    m_defaultWhiteTexture;
        std::shared_ptr<Texture>                    m_defaultFlatNormalTexture;
        std::unordered_map<uint32_t, MaterialTextureBinding> m_materialTextureBindings;
        uint32_t                                    m_nextMaterialSrvSlot{ 51 };
        ComPtr<IDXGIAdapter3>                       m_dxgiAdapter;
        HWND                                        m_hwnd{ nullptr };
        uint64_t                                    m_cachedVramLocalUsedBytes{ 0 };
        uint64_t                                    m_cachedVramLocalBudgetBytes{ 0 };
        std::string                                 m_cachedWindowMode{ "Windowed" };
        size_t                                      m_cachedTotalTriangles{ 0 };
        size_t                                      m_cachedTotalVertices{ 0 };
        size_t                                      m_cachedVisibleMeshCount{ 0 };
        uint64_t                                    m_observedShaderGeneration{ 0 };
        bool                                        m_forceTelemetryUpdate{ true };
        inline static bool                          s_initialised{ false };
    };
}
