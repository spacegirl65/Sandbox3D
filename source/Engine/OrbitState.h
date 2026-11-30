// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "Maths/Maths.h"

#include <cstdint>
#include <memory>

namespace Sandbox3D::Engine
{
    class Base;

    // Pure-data orbital state container attached optionally to simulation bodies
    // Analytical Keplerian and numerical n-body mechanics remain strictly in Sandbox3D::Maths
    struct OrbitState final
    {
        uint32_t               parentBodyId{ 0u };                                   // Scene entity ID of gravitational parent (0 = unbound)
        std::weak_ptr<Base>    parentBody{};                                         // Non-owning handle to gravitational parent entity
        Maths::KeplerianOrbitD elements{};                                           // Classical two-body conic elements and central mu
        Maths::StateVectorD    state{};                                              // Cached parent-relative Cartesian position (m) and velocity (m/s)
        Maths::Mat3x3D         cachedPerifocalMatrix{ Maths::Mat3x3D::Identity() };   // Cached SO(3) perifocal-to-inertial orientation matrix
        double                 lastEvaluatedEpoch{ 0.0 };                            // Simulation epoch (s) corresponding to cached state
        bool                   elementsDirty{ true };                                // True when elements or perifocal basis require refresh from state
        bool                   stateDirty{ true };                                   // True when Cartesian state requires re-evaluation at current epoch
        bool                   enabled{ true };                                      // Enables or suspends orbital propagation for this entity
    };
}
