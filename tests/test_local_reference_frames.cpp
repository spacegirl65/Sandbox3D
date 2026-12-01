// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Engine/Base.h"
#include "Engine/Body.h"
#include "Engine/Camera.h"
#include "Engine/Character.h"
#include "Engine/RigidBody.h"
#include "Engine/Scene.h"
#include "Engine/StaticBody.h"
#include "Maths/Maths.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>

#ifdef _MSC_VER
#include <crtdbg.h>
#endif

using namespace Sandbox3D::Engine;
using namespace Sandbox3D::Maths;
using namespace Sandbox3D::Maths::PhysicalConstants;

namespace
{
    [[nodiscard]] bool NearEqual(double a, double b, double tolerance = 1e-9) noexcept
    {
        return std::abs(a - b) <= tolerance;
    }

    [[nodiscard]] bool VectorsNear(const Vec3D& a, const Vec3D& b, double tolerance = 1e-9) noexcept
    {
        return (a - b).Length() <= tolerance;
    }

    void TestParentChildTransformPropagation()
    {
        std::cout << "[Test] Verifying parent-child local transform propagation and StaticBody cache invalidation...\n";

        auto parent = std::make_shared<RigidBody>("ParentPlatform");
        parent->SetPosition(Vec3D(100.0, 200.0, -300.0));

        auto staticChild = std::make_shared<StaticBody>("SurfaceBeacon");
        constexpr double beaconRadius = 2.0;
        staticChild->SetSphereCollider(beaconRadius);
        staticChild->SetPosition(Vec3D(110.0, 205.0, -290.0));

        const uint64_t initialRevision = staticChild->GetStaticStateRevision();

        // Attach while preserving existing world transform
        Base::SetParent(staticChild, parent, true);
        assert(staticChild->HasParent());
        assert(staticChild->GetParentRaw() == parent.get());
        assert(VectorsNear(staticChild->GetLocalPosition(), Vec3D(10.0, 5.0, 10.0), 1e-11));
        assert(VectorsNear(staticChild->GetPosition(), Vec3D(110.0, 205.0, -290.0), 1e-11));

        // Rotate parent 90 degrees about +Y and move it; child world position and bounds must cascade automatically
        const QuatD quarterTurnY = QuatD::FromAxisAngle(Vec3D::Up(), HalfPi<double>);
        parent->SetOrientation(quarterTurnY);
        parent->SetPosition(Vec3D(500.0, 200.0, -300.0));

        const Vec3D expectedChildWorld = Vec3D(500.0, 200.0, -300.0) + quarterTurnY.Rotate(Vec3D(10.0, 5.0, 10.0));
        assert(VectorsNear(staticChild->GetPosition(), expectedChildWorld, 1e-10));
        assert(staticChild->GetStaticStateRevision() > initialRevision);
        assert(VectorsNear(staticChild->GetWorldBoundingSphere().center, expectedChildWorld, 1e-10));

        // Attach a grandchild with keepWorldTransform = false so its pre-configured local offset applies directly
        auto grandChild = std::make_shared<RigidBody>("SensorPod");
        constexpr Vec3D podScale(1.5, 2.0, 0.75);
        Mat4x4D podLocal = Mat4x4D::Scale(podScale);
        podLocal.SetTranslation(Vec3D(0.0, 3.0, 0.0));
        grandChild->SetLocalMatrix(podLocal);
        Base::SetParent(grandChild, staticChild, false);

        assert(Base::FindLowestCommonAncestor(staticChild.get(), grandChild.get()) == staticChild.get());
        assert(Base::FindLowestCommonAncestor(grandChild.get(), parent.get()) == parent.get());

        const Vec3D expectedGrandChildOffset = quarterTurnY.Rotate(Vec3D(0.0, 3.0, 0.0));
        assert(VectorsNear(
            Base::ComputeRelativeWorldOffset(*grandChild, *staticChild),
            expectedGrandChildOffset,
            1e-12
        ));
    }

    void TestSednaOuterSystemPrecision()
    {
        std::cout << "[Test] Verifying sub-micrometre LCA camera-relative precision at Sedna aphelion (~937 AU)...\n";

        constexpr double sednaAphelionAu      = 937.0;
        constexpr double sednaDistanceMetres  = sednaAphelionAu * AstronomicalUnit;
        constexpr double sednaOrbitalSpeedMps = 4640.0;
        constexpr float  tickDtSeconds        = 1.0f / 60.0f;

        Scene scene("OuterSolarSystemPrecisionScene");

        // Place a tilted, moving dwarf planet parent at ~1.402e14 metres (where naive double ULP is ~3.125 cm)
        auto sednaFrame = scene.CreateBody<RigidBody>("SednaFrame");
        sednaFrame->SetKinematic(true);
        const QuatD sednaTilt = QuatD::FromEulerAngles(ToRadians(18.5), ToRadians(42.0), ToRadians(-11.0)).Normalised();
        sednaFrame->SetOrientation(sednaTilt);
        sednaFrame->SetPosition(Vec3D(sednaDistanceMetres, -0.35 * sednaDistanceMetres, 0.62 * sednaDistanceMetres));
        sednaFrame->SetVelocity(Vec3D(0.0, sednaOrbitalSpeedMps * 0.25, sednaOrbitalSpeedMps));

        // Attach a player Character and a nearby surface prop separated by (1.25, 0.50, -2.75) metres in Sedna's local frame
        constexpr Vec3D characterLocalPos(120.0, 0.0, -45.0);
        constexpr Vec3D propLocalSeparation(1.25, 0.50, -2.75);
        const Vec3D     propLocalPos = characterLocalPos + propLocalSeparation;

        auto character = scene.CreateBody<Character>("SurfaceAstronaut");
        Base::SetParent(character, sednaFrame, false);
        character->SetLocalPosition(characterLocalPos);
        character->SetOrientation(ToRadians(35.0), ToRadians(-12.0));

        auto surfaceProp = scene.CreateStaticBody("SurfaceSampleMarker");
        Base::SetParent(surfaceProp, sednaFrame, false);
        surfaceProp->SetLocalPosition(propLocalPos);

        // Advance the scene over several simulation ticks while Sedna translates across heliocentric space
        UpdateContext ctx{};
        ctx.deltaTime = tickDtSeconds;
        constexpr uint64_t stepCount = 10;
        for (uint64_t step = 0; step < stepCount; ++step)
        {
            ctx.tickIndex = step;
            scene.UpdateObjects(ctx);
        }

        const Camera* eyeCamera = character->GetEyeCamera();
        assert(eyeCamera != nullptr);
        assert(eyeCamera->GetReferenceAnchor() == character.get());

        // Compute the exact analytical world-space vector from the astronaut's eye to the prop using small local vectors only
        const QuatD localHeadQuat      = QuatD::FromEulerAngles(character->GetPitch(), character->GetYaw(), 0.0);
        const QuatD worldHeadQuat      = (sednaTilt * localHeadQuat).Normalised();
        const Vec3D worldBodyUp        = sednaTilt.Rotate(Vec3D::Up());
        const Vec3D worldForward       = worldHeadQuat.Rotate(Vec3D::Forward());
        const Vec3D eyeOffsetFromBody  = worldBodyUp * character->GetHeadPivotHeight() + worldForward * character->GetEyeDistance();
        const Vec3D exactPropWorldRel  = sednaTilt.Rotate(propLocalSeparation) - eyeOffsetFromBody;

        // Verify double-precision relative position cancels the 937 AU translation to sub-picometre accuracy
        const Vec3D evaluatedRelDouble = eyeCamera->CalculateRelativePosition(*surfaceProp);
        const double doubleErrorMetres = (evaluatedRelDouble - exactPropWorldRel).Length();
        assert(doubleErrorMetres < 1e-12);

        // Verify camera view basis preserves exact unit forward direction at 937 AU (SetLookDirection + LookTo)
        const double forwardDirError = (eyeCamera->GetForwardDirection() - worldForward).Length();
        assert(forwardDirError < 1e-12);

        // Verify GPU float32 camera-relative world matrix matches analytical offset to sub-micrometre accuracy (< 1e-6 m vs 3.1 cm ULP)
        Sandbox3D::Renderer::RenderItem propRenderItem{};
        propRenderItem.worldMatrix = surfaceProp->GetWorldMatrix();
        propRenderItem.owner       = surfaceProp.get();
        propRenderItem.isVisible   = true;

        const Mat4x4 gpuCameraRelWorld = eyeCamera->CalculateCameraRelativeWorld(propRenderItem);
        const Vec3   gpuTranslation    = gpuCameraRelWorld.GetTranslation();
        const Vec3   exactFloat32(
            static_cast<float>(exactPropWorldRel.x),
            static_cast<float>(exactPropWorldRel.y),
            static_cast<float>(exactPropWorldRel.z)
        );
        const float gpuPositionErrorMetres = (gpuTranslation - exactFloat32).Length();
        assert(gpuPositionErrorMetres < 1e-6f);
    }

    void TestRotatingFrameInertialForces()
    {
        std::cout << "[Test] Verifying rotating-frame centrifugal and Coriolis inertial accelerations...\n";

        constexpr double omegaRadPerSec = 2.0;
        constexpr double radiusMetres   = 10.0;
        constexpr double radialSpeedMps = 5.0;
        constexpr double dtSeconds      = 0.001;

        auto rotatingStation = std::make_shared<RigidBody>("RotatingStation");
        rotatingStation->SetKinematic(true);
        rotatingStation->SetAngularVelocity(Vec3D(0.0, omegaRadPerSec, 0.0));

        auto testMass = std::make_shared<RigidBody>("TestCargo");
        testMass->SetMass(50.0);
        Base::SetParent(testMass, rotatingStation, false);
        testMass->SetUseLocalReferenceFrame(true);
        testMass->SetApplyInertialFrameForces(true);
        testMass->SetLocalPosition(Vec3D(radiusMetres, 0.0, 0.0));
        testMass->SetLocalLinearVelocity(Vec3D(radialSpeedMps, 0.0, 0.0));

        testMass->IntegrateDynamics(dtSeconds);

        // Expected local acceleration:
        // Centrifugal = -omega x (omega x r): for omega = (0, w, 0) and r = (R, 0, 0), omega x r = (0, 0, -wR),
        // omega x (omega x r) = (-w^2 R, 0, 0) => centrifugal = (+w^2 R, 0, 0) = (+40, 0, 0) m/s^2.
        // Coriolis = -2 * (omega x v): for v = (vx, 0, 0), omega x v = (0, 0, -w * vx) => Coriolis = (0, 0, +2 * w * vx) = (0, 0, +20) m/s^2.
        const Vec3D expectedAccel(
            omegaRadPerSec * omegaRadPerSec * radiusMetres,
            0.0,
            2.0 * omegaRadPerSec * radialSpeedMps
        );
        const Vec3D expectedLocalVel = Vec3D(radialSpeedMps, 0.0, 0.0) + expectedAccel * dtSeconds;
        assert(VectorsNear(testMass->GetLocalLinearVelocity(), expectedLocalVel, 1e-9));
    }

    void TestTopDownSceneUpdateAndSnapshotRestore()
    {
        std::cout << "[Test] Verifying top-down Scene::UpdateObjects order and hierarchy snapshot restoration...\n";

        Scene scene("HierarchyOrderScene");

        // Intentionally register the child BEFORE the parent in Scene to prove UpdateObjects traverses root-to-child
        auto childCrate  = scene.CreateBody<RigidBody>("ChildCrate");
        auto parentMover = scene.CreateBody<RigidBody>("ParentMover");

        parentMover->SetKinematic(true);
        parentMover->SetPosition(Vec3D(10.0, 0.0, 0.0));
        parentMover->SetVelocity(Vec3D(100.0, 0.0, 0.0));

        Base::SetParent(childCrate, parentMover, false);
        childCrate->SetKinematic(true);
        childCrate->SetLocalPosition(Vec3D(0.0, 2.0, 0.0));
        childCrate->SetLocalLinearVelocity(Vec3D(0.0, 5.0, 0.0));
        childCrate->SetApplyInertialFrameForces(true);

        const SceneSnapshot savedSnapshot = scene.CaptureSnapshot();

        UpdateContext ctx{};
        ctx.deltaTime = 0.5f;
        ctx.tickIndex = 0;
        scene.UpdateObjects(ctx);

        // After one 0.5 s tick: parent moved from x = 10 to x = 60, and child moved locally from y = 2 to y = 4.5 in the SAME tick
        assert(VectorsNear(parentMover->GetPosition(), Vec3D(60.0, 0.0, 0.0), 1e-9));
        assert(VectorsNear(childCrate->GetLocalPosition(), Vec3D(0.0, 4.5, 0.0), 1e-9));
        assert(VectorsNear(childCrate->GetPosition(), Vec3D(60.0, 4.5, 0.0), 1e-9));

        // Restore pre-play snapshot and verify hierarchy, local transform, world transform, and velocities return to initial values
        scene.RestoreSnapshot(savedSnapshot);
        assert(childCrate->GetParentRaw() == parentMover.get());
        assert(VectorsNear(parentMover->GetPosition(), Vec3D(10.0, 0.0, 0.0), 1e-9));
        assert(VectorsNear(childCrate->GetLocalPosition(), Vec3D(0.0, 2.0, 0.0), 1e-9));
        assert(VectorsNear(childCrate->GetPosition(), Vec3D(10.0, 2.0, 0.0), 1e-9));
        assert(VectorsNear(childCrate->GetLocalLinearVelocity(), Vec3D(0.0, 5.0, 0.0), 1e-9));
        assert(VectorsNear(childCrate->GetVelocity(), Vec3D(100.0, 5.0, 0.0), 1e-9));
        assert(childCrate->AppliesInertialFrameForces());
    }
}

int main()
{
#ifdef _MSC_VER
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif

    TestParentChildTransformPropagation();
    TestSednaOuterSystemPrecision();
    TestRotatingFrameInertialForces();
    TestTopDownSceneUpdateAndSnapshotRestore();

    std::cout << "All local reference frame unit tests passed successfully.\n";
    return EXIT_SUCCESS;
}
