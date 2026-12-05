// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Sandbox.h"
#include "Assets.h"
#include "Collider.h"
#include "Core/Logger.h"
#include "Core/Time.h"
#include "Maths/Maths.h"

#include <d3d12.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <windows.h>

namespace Sandbox3D
{
    using namespace Maths;
    using Engine::LightChannel;

    Sandbox::Sandbox(Renderer::Renderer& renderer, ID3D12Device* device, ID3D12CommandQueue* commandQueue)
        : m_renderer(renderer)
    {
        (void)commandQueue;

        auto camera = m_scene.CreateObject<Engine::Camera>();
        m_scene.SetCamera(camera);
        m_renderer.SetCamera(camera.get());

        /*
        // Configure summer sky clear colour, atmospheric aerial perspective, and warm balanced ambient fill
        m_renderer.SetClearColor(Maths::Vec4(0.718f, 0.865f, 0.986f, 1.0f));
        m_renderer.SetFogColour(Maths::Vec4(0.718f, 0.865f, 0.986f, 0.15f));
        m_renderer.SetFogParams(3500.0f, 12000.0f, 0.00008f);
        m_renderer.SetAmbientColor(Maths::Vec4(0.22f, 0.22f, 0.20f, 1.0f));
        m_renderer.SetAtmosphereParameters(
            m_atmosphereParams.rayleighParams,
            m_atmosphereParams.mieParams,
            m_atmosphereParams.ozoneParams,
            m_atmosphereParams.planetParams
        );
        */

        m_renderer.SetClearColor(Maths::Vec4(0.0f, 0.0f, 0.0f, 1.0f));
        m_renderer.SetFogColour(Maths::Vec4(0.0f, 0.0f, 0.0f, 0.0f));
        m_renderer.SetAmbientColor(Maths::Vec4(0.008f, 0.009f, 0.012f, 1.0f));
        m_atmosphereParams.rayleighParams = Maths::Vec4(0.0f, 0.0f, 0.0f, 0.0f);
        m_atmosphereParams.mieParams      = Maths::Vec4(0.0f, 0.0f, 0.0f, 0.0f);
        m_atmosphereParams.ozoneParams    = Maths::Vec4(0.0f, 0.0f, 0.0f, 0.0f);
        m_atmosphereParams.planetParams   = Maths::Vec4(0.0f, 0.0f, 22.0f, 0.0f);
        m_renderer.SetAtmosphereParameters(
            m_atmosphereParams.rayleighParams,
            m_atmosphereParams.mieParams,
            m_atmosphereParams.ozoneParams,
            m_atmosphereParams.planetParams
        );

        m_renderer.OnSceneInitialised();

        /*
        // Primary directional sun affecting all channels (terrain and character)
        m_sunLight = CreateLight("JulySummerSun");
        m_sunLight->SetChannels(LightChannel::All);
        */

        const Maths::Vec3 spaceSunVector = Engine::AtmosphereParameters::DirectionFromAzimuthElevation(
            Maths::DegToRad<float> * 37.2f,
            Maths::DegToRad<float> * 21.8f
        );
        const Maths::Vec3 spaceSunDirection = -spaceSunVector;
        constexpr float defaultSpaceSolarTemperature = 5778.0f;
        constexpr float defaultSpaceSolarIntensity   = 1.30f;

        auto sunLight = m_scene.CreateLight(
            spaceSunDirection,
            defaultSpaceSolarTemperature,
            defaultSpaceSolarIntensity,
            "Sun"
        );
        sunLight->SetChannels(LightChannel::All);
        m_scene.SetSunLight(std::move(sunLight));

        // Initialise private debug spatial cell wireframe meshes and material (excluded from Resource Browser)
        if (device)
        {
            const Maths::Vec4 gridLineColor(1.0f, 1.0f, 1.0f, 0.5f);
            m_debugCellMesh = Renderer::Mesh::CreateWireframeBox(
                device,
                1.0f,
                0.002f,
                gridLineColor,
                Maths::Vec4(1.0f, 1.0f, 1.0f, 0.0f)
            );
            m_activeCellMesh = Renderer::Mesh::CreateWireframeBox(
                device,
                1.0f,
                0.002f,
                gridLineColor,
                Maths::Vec4(1.0f, 1.0f, 1.0f, 0.15f)
            );
        }
        m_debugCellMaterial = Renderer::Material::CreateUnlit(Maths::Vec4::White(), "DebugCellMaterial");

        // Register procedural primitive meshes and core materials in Engine::Assets
        Engine::AssetHandle<Renderer::Mesh> characterMeshHandle{};
        Engine::AssetHandle<Renderer::Material> titaniumMaterialHandle{};

        if (Engine::Assets::IsInitialised())
        {
            if (device)
            {
                auto registerPrimitiveMesh = [](std::string_view logicalPath, std::shared_ptr<Renderer::Mesh> generatedMesh, std::string_view displayName) -> Engine::AssetHandle<Renderer::Mesh>
                {
                    if (!generatedMesh)
                    {
                        return Engine::AssetHandle<Renderer::Mesh>::Invalid();
                    }
                    generatedMesh->SetName(displayName);
                    return Engine::Assets::Register<Renderer::Mesh>(logicalPath, std::move(*generatedMesh), true);
                };

                (void)registerPrimitiveMesh("primitive/cube.mesh", Renderer::Mesh::CreateCube(device), "Cube");
                (void)registerPrimitiveMesh("primitive/sphere.mesh", Renderer::Mesh::CreateSphere(device), "Sphere");
                (void)registerPrimitiveMesh("primitive/cone.mesh", Renderer::Mesh::CreateCone(device), "Cone");
                (void)registerPrimitiveMesh("primitive/quad.mesh", Renderer::Mesh::CreateQuad(device), "Quad");
            }

            (void)Engine::Assets::Load<Renderer::Material>("shared/materials/default.mat");
            titaniumMaterialHandle = Engine::Assets::Load<Renderer::Material>("shared/materials/titanium.mat");

            if (device)
            {
                characterMeshHandle = Engine::Assets::Load<Renderer::Mesh>("entities/character.mesh");
            }
        }

        auto character = m_scene.CreateBody<Engine::Character>(characterMeshHandle, "PlayerCharacter");
        constexpr double groundClearance = 0.02;
        constexpr double playerSpawnX    = 0.0;
        constexpr double playerSpawnZ    = -2650.0;
        constexpr double spawnY          = groundClearance;
        character->SetPosition(Maths::Vec3D(playerSpawnX, spawnY, playerSpawnZ));

        constexpr double playerInitialYaw   = 0.45;
        constexpr double playerInitialPitch = -0.05;
        character->SetOrientation(playerInitialYaw, playerInitialPitch);

        if (titaniumMaterialHandle.IsValid())
        {
            character->SetMaterial(titaniumMaterialHandle);
        }
        m_scene.SetCharacter(character);
        m_spatialGrid.InsertEntity(character, character->GetWorldBoundingBox().GetCenter());

        constexpr double spectatorDistanceOffset  = -3.80;
        constexpr double spectatorLateralOffset   = 4.90;
        constexpr double spectatorVerticalOffset  = 2.58;
        constexpr double spectatorInitialYaw      = -0.508;
        constexpr double spectatorInitialPitch    = -Maths::DegToRad<double> * 12.50;

        const Maths::Vec3D spectatorCameraPosition(
            playerSpawnX + spectatorLateralOffset,
            spawnY + spectatorVerticalOffset,
            playerSpawnZ + spectatorDistanceOffset
        );

        SetCameraPosition(spectatorCameraPosition, spectatorInitialYaw, spectatorInitialPitch);
        if (auto* activeCamera = GetActiveCamera())
        {
            m_renderer.SetCamera(activeCamera);
        }

        m_renderer.SetShowGizmo(m_useSpectatorCamera);
        SyncStellarPhotometry();

        Core::Logger::LogInfo("[Sandbox] Scene loaded from file.");
    }

    std::span<const Renderer::RenderItem> Sandbox::GetRenderItems(bool includeDebugOverlays) const noexcept
    {
        m_cachedRenderItems.clear();
        m_scene.CollectRenderItems(m_cachedRenderItems);

        if (includeDebugOverlays && m_showDebugCells && m_debugCellMesh)
        {
            const auto* activeCamera = GetActiveCamera();
            const Maths::Vec3D cameraPos = activeCamera ? activeCamera->GetPosition() : Maths::Vec3D::Zero();
            const Engine::CellCoord activeCoord = m_spatialGrid.GetCellCoord(cameraPos);
            const auto activeCell = m_spatialGrid.FindCell(activeCoord);
            const bool isCameraInsideGridCell = (activeCell != nullptr && activeCell->IsOccupied());

            for (const auto* cell : m_visibleCells)
            {
                if (cell && cell->IsVisible() && cell->IsOccupied())
                {
                    if (isCameraInsideGridCell && cell->GetCoord() == activeCoord)
                    {
                        continue;
                    }
                    m_cachedRenderItems.push_back(cell->CreateDebugRenderItem(m_debugCellMesh, m_debugCellMaterial));
                }
            }

            if (isCameraInsideGridCell && m_activeCellMesh)
            {
                m_cachedRenderItems.push_back(activeCell->CreateDebugRenderItem(m_activeCellMesh, m_debugCellMaterial));
            }
        }

        return m_cachedRenderItems;
    }

    std::span<const Renderer::GpuLight> Sandbox::GetLightData() const noexcept
    {
        const auto* activeCamera = GetActiveCamera();
        const Maths::Vec3D cameraPos = activeCamera ? activeCamera->GetPosition() : Maths::Vec3D::Zero();
        return m_scene.GetLightData(cameraPos);
    }

    Renderer::StellarPhotometry Sandbox::EvaluateStellarPhotometry() const noexcept
    {
        const auto* activeCamera = GetActiveCamera();
        const Maths::Vec3D cameraPos = activeCamera ? activeCamera->GetPosition() : Maths::Vec3D::Zero();
        return m_scene.EvaluateStellarPhotometry(cameraPos);
    }

    void Sandbox::SyncStellarPhotometry() noexcept
    {
        const Renderer::StellarPhotometry photometry = EvaluateStellarPhotometry();
        m_renderer.SetStellarPhotometry(photometry);
        if (m_playRenderer && m_playRenderer != &m_renderer)
        {
            m_playRenderer->SetStellarPhotometry(photometry);
        }
    }

    Engine::Camera* Sandbox::GetActiveCamera() noexcept
    {
        auto character = m_scene.GetCharacter();
        if (!m_useSpectatorCamera && character && character->GetEyeCamera())
        {
            return character->GetEyeCamera();
        }
        return m_scene.GetCamera();
    }

    const Engine::Camera* Sandbox::GetActiveCamera() const noexcept
    {
        auto character = m_scene.GetCharacter();
        if (!m_useSpectatorCamera && character && character->GetEyeCamera())
        {
            return character->GetEyeCamera();
        }
        return m_scene.GetCamera();
    }

    void Sandbox::ToggleCameraMode() noexcept
    {
        m_useSpectatorCamera = !m_useSpectatorCamera;
        auto* activeCamera = GetActiveCamera();
        if (activeCamera)
        {
            if (m_playRenderer)
            {
                m_playRenderer->SetCamera(activeCamera);
            }
            m_visibleCells.clear();
            m_spatialGrid.UpdateVisibility(*activeCamera, m_visibleCells);
        }
        if (auto character = m_scene.GetCharacter())
        {
            character->ResetInputState();
            character->SetHorizontalSpeed(Maths::Vec3D{ 0.0, 0.0, 0.0 });
        }
        SyncStellarPhotometry();
    }

    void Sandbox::SetSpectatorCameraActive(bool active) noexcept
    {
        if (m_useSpectatorCamera != active)
        {
            ToggleCameraMode();
        }
    }

    void Sandbox::SetCameraPosition(const Maths::Vec3D& position)
    {
        m_initialCameraPosition = position;
        m_cameraPosition        = position;

        auto character = m_scene.GetCharacter();
        const Vec3D initialTarget = (!m_useSpectatorCamera && character)
            ? Maths::Vec3D(character->GetPosition().x, character->GetPosition().y + 0.885, character->GetPosition().z)
            : Maths::Vec3D(0.0, 0.0, 0.0);
        const Vec3D toTarget = initialTarget - position;
        const double horizontalDist = std::sqrt(toTarget.x * toTarget.x + toTarget.z * toTarget.z);

        m_cameraPitch = std::atan2(toTarget.y, horizontalDist);
        if (horizontalDist > Maths::DefaultEpsilon<double>)
        {
            m_cameraYaw = std::atan2(toTarget.x, toTarget.z);
        }

        UpdateCameraVectors();
    }

    void Sandbox::SetCameraPosition(const Maths::Vec3D& position, double yawRadians, double pitchRadians)
    {
        m_initialCameraPosition = position;
        m_cameraPosition        = position;
        m_cameraYaw             = yawRadians;
        m_cameraPitch           = pitchRadians;

        UpdateCameraVectors();
    }

    void Sandbox::UpdateCameraVectors()
    {
        const QuatD cameraQuat = QuatD::FromEulerAngles(m_cameraPitch, m_cameraYaw, 0.0);
        const Vec3D forward    = cameraQuat.Rotate(Vec3D::Forward());
        const Vec3D cameraUp   = cameraQuat.Rotate(Vec3D::Up());

        m_cameraTarget = m_cameraPosition + forward;

        if (auto* camera = m_scene.GetCamera())
        {
            camera->SetLookAt(m_cameraPosition, m_cameraTarget, cameraUp);
        }
        SyncStellarPhotometry();
    }

    void Sandbox::SetSunAzimuth(float azimuthRadians) noexcept
    {
        m_sunAzimuth = std::fmod(azimuthRadians, Maths::TwoPi<float>);
        if (m_sunAzimuth < 0.0f)
        {
            m_sunAzimuth += Maths::TwoPi<float>;
        }
        UpdateSunDirection();
    }

    void Sandbox::SetSunElevation(float elevationRadians) noexcept
    {
        constexpr float minElev = -Maths::DegToRad<float> * 15.0f;
        constexpr float maxElev =  Maths::DegToRad<float> * 89.9f;
        m_sunElevation = std::clamp(elevationRadians, minElev, maxElev);
        UpdateSunDirection();
    }

    void Sandbox::SetSunAngles(float azimuthRadians, float elevationRadians) noexcept
    {
        m_sunAzimuth = std::fmod(azimuthRadians, Maths::TwoPi<float>);
        if (m_sunAzimuth < 0.0f)
        {
            m_sunAzimuth += Maths::TwoPi<float>;
        }

        constexpr float minElev = -Maths::DegToRad<float> * 15.0f;
        constexpr float maxElev =  Maths::DegToRad<float> * 89.9f;
        m_sunElevation = std::clamp(elevationRadians, minElev, maxElev);
        UpdateSunDirection();
    }

    void Sandbox::UpdateSunDirection() noexcept
    {
        const bool isDeepSpace = (m_atmosphereParams.planetParams.x <= 0.0f);
        if (isDeepSpace)
        {
            return;
        }

        const Maths::Vec3 sunVector = Engine::AtmosphereParameters::DirectionFromAzimuthElevation(
            m_sunAzimuth,
            m_sunElevation
        );
        const Maths::Vec3 lightDir = -sunVector;

        if (auto* sunLight = m_scene.GetSunLight())
        {
            const float sinElev = std::sin(m_sunElevation);
            if (sinElev > 0.0f)
            {
                sunLight->SetDirection(lightDir);
                const float intensityFactor = std::clamp(sinElev * 1.5f, 0.0f, 1.0f);
                sunLight->SetIntensity(1.05f * intensityFactor);

                const float kelvin = std::lerp(2800.0f, 5000.0f, std::clamp(sinElev * 2.0f, 0.0f, 1.0f));
                sunLight->SetColourTemperature(kelvin);
            }
            else
            {
                sunLight->SetIntensity(0.0f);
            }
        }
    }

    void Sandbox::SetAtmosphereParameters(const Engine::AtmosphereParameters& params) noexcept
    {
        m_atmosphereParams = params;
        m_renderer.SetAtmosphereParameters(
            m_atmosphereParams.rayleighParams,
            m_atmosphereParams.mieParams,
            m_atmosphereParams.ozoneParams,
            m_atmosphereParams.planetParams
        );
    }

    void Sandbox::Update(float deltaTime, bool isWindowFocused)
    {
        Engine::UpdateContext context{
            .deltaTime = deltaTime,
            .tickIndex = m_currentTick++,
            .totalTime = static_cast<float>(m_simulationTime)
        };
        m_simulationTime += static_cast<double>(deltaTime);
        Update(context, isWindowFocused);
    }

    void Sandbox::Update(const Engine::UpdateContext& context, bool isWindowFocused)
    {
        const double dt = std::clamp(static_cast<double>(context.deltaTime), 0.0, 0.1);

        if (m_enableSolarCycle)
        {
            m_sunAzimuth += m_solarTimeScale * static_cast<float>(dt);
            if (m_sunAzimuth >= Maths::TwoPi<float>)
            {
                m_sunAzimuth = std::fmod(m_sunAzimuth, Maths::TwoPi<float>);
            }
            UpdateSunDirection();
        }

        auto character = m_scene.GetCharacter();

        if (isWindowFocused)
        {
            if (character)
            {
                character->ProcessPlayerInput(static_cast<float>(dt), !m_useSpectatorCamera);
            }

            const bool isToggleKeyDown = (GetAsyncKeyState(VK_F11) & 0x8000) != 0;
            if (isToggleKeyDown && !m_wasOverlayToggleKeyDown)
            {
                if (m_playRenderer)
                {
                    m_playRenderer->ToggleOverlay();
                }
            }
            m_wasOverlayToggleKeyDown = isToggleKeyDown;

            const bool isCellToggleKeyDown = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
            if (isCellToggleKeyDown && !m_wasDebugCellToggleKeyDown)
            {
                ToggleDebugCells();
            }
            m_wasDebugCellToggleKeyDown = isCellToggleKeyDown;

            const bool isCameraToggleKeyDown = (GetAsyncKeyState(VK_F8) & 0x8000) != 0;
            if (isCameraToggleKeyDown && !m_wasCameraToggleKeyDown)
            {
                ToggleCameraMode();
            }
            m_wasCameraToggleKeyDown = isCameraToggleKeyDown;
        }
        else
        {
            if (character)
            {
                character->ProcessPlayerInput(static_cast<float>(dt), false);
            }
            m_wasOverlayToggleKeyDown   = false;
            m_wasDebugCellToggleKeyDown = false;
            m_wasCameraToggleKeyDown    = false;
        }

        m_scene.UpdateObjects(context);
        for (const auto& dynamicBody : m_scene.GetDynamicBodies())
        {
            if (dynamicBody && dynamicBody->IsActive())
            {
                m_spatialGrid.UpdateEntity(dynamicBody, dynamicBody->GetWorldBoundingBox().GetCenter());
            }
        }
        ResolveCollisions(static_cast<float>(dt));

        if (auto* activeCamera = GetActiveCamera())
        {
            m_visibleCells.clear();
            m_spatialGrid.UpdateVisibility(*activeCamera, m_visibleCells);
        }
        SyncStellarPhotometry();
    }

    void Sandbox::ResolveCollisions([[maybe_unused]] float deltaTime) noexcept
    {
        const auto bodies = m_scene.GetBodies();
        const size_t bodyCount = bodies.size();
        if (bodyCount < 2u)
        {
            return;
        }

        // Test unique unordered pairs and skip static-against-static overlap queries
        for (size_t i = 0; i < bodyCount; ++i)
        {
            const auto& body = bodies[i];
            if (!body || !body->IsActive() || !body->HasCollider())
            {
                continue;
            }

            for (size_t j = i + 1; j < bodyCount; ++j)
            {
                const auto& other = bodies[j];
                if (!other || !other->IsActive() || !other->HasCollider())
                {
                    continue;
                }

                if (body->IsStatic() && other->IsStatic())
                {
                    continue;
                }

                (void)body->Intersects(*other);
            }
        }
    }

    void Sandbox::BeginPlaySession()
    {
        if (m_playSnapshot.has_value())
        {
            return;
        }

        PlaySessionSnapshot snapshot;
        snapshot.scene              = m_scene.CaptureSnapshot();
        snapshot.sunAzimuth         = m_sunAzimuth;
        snapshot.sunElevation       = m_sunElevation;
        snapshot.enableSolarCycle   = m_enableSolarCycle;
        snapshot.solarTimeScale     = m_solarTimeScale;
        snapshot.atmosphereParams   = m_atmosphereParams;
        snapshot.cameraPosition     = m_cameraPosition;
        snapshot.cameraTarget       = m_cameraTarget;
        snapshot.cameraYaw          = m_cameraYaw;
        snapshot.cameraPitch        = m_cameraPitch;
        snapshot.useSpectatorCamera = m_useSpectatorCamera;
        snapshot.currentTick        = m_currentTick;

        m_playSnapshot = std::move(snapshot);
    }

    void Sandbox::EndPlaySession()
    {
        if (!m_playSnapshot.has_value())
        {
            return;
        }

        const PlaySessionSnapshot& snapshot = *m_playSnapshot;
        m_scene.RestoreSnapshot(snapshot.scene);

        m_sunAzimuth         = snapshot.sunAzimuth;
        m_sunElevation       = snapshot.sunElevation;
        m_enableSolarCycle   = snapshot.enableSolarCycle;
        m_solarTimeScale     = snapshot.solarTimeScale;
        m_cameraPosition     = snapshot.cameraPosition;
        m_cameraTarget       = snapshot.cameraTarget;
        m_cameraYaw          = snapshot.cameraYaw;
        m_cameraPitch        = snapshot.cameraPitch;
        m_useSpectatorCamera = snapshot.useSpectatorCamera;
        m_currentTick        = snapshot.currentTick;
        if (auto character = m_scene.GetCharacter())
        {
            character->ResetInputState();
        }

        SetAtmosphereParameters(snapshot.atmosphereParams);
        m_renderer.SetShowGizmo(m_useSpectatorCamera);
        SyncStellarPhotometry();

        m_spatialGrid.Clear();
        for (const auto& body : m_scene.GetBodies())
        {
            if (body)
            {
                m_spatialGrid.InsertEntity(body, body->GetWorldBoundingBox().GetCenter());
            }
        }
        m_visibleCells.clear();

        m_playSnapshot.reset();
    }
}
