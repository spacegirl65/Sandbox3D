// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Renderer/Material.h"

#include <cassert>
#include <filesystem>
#include <iostream>
#include <string_view>

using namespace Sandbox3D;
using namespace Sandbox3D::Renderer;
using namespace Sandbox3D::Engine;

int main()
{
    std::cout << "=== Running Material Text & Binary S3MT Serialisation Verification ===\n\n";

    Material titanium("Titanium Hull");
    titanium.SetShaderName("StandardPBR");
    titanium.SetAlbedo(0.72f, 0.73f, 0.76f, 1.0f);
    titanium.SetRoughness(0.28f);
    titanium.SetMetallic(1.0f);
    titanium.SetSpecular(0.9f);
    titanium.SetEmissive(0.01f, 0.02f, 0.03f);
    titanium.SetLightChannels(LightChannel::Default | LightChannel::Character);
    titanium.SetWireframe(false);
    titanium.SetTransparent(true);
    titanium.SetAlbedoTexturePath("resources/shared/textures/titanium_albedo.dds");
    titanium.SetNormalTexturePath("shared/textures/titanium_normal.dds");
    titanium.SetRoughnessTexturePath("shared/textures/titanium_orm.dds");

    std::cout << "[Test] Verifying human-readable key-value .mat round-trip on disc...\n";
    const std::filesystem::path tempMatPath = "intermediate/tests_run/titanium_test.mat";
    assert(titanium.SaveToTextFile(tempMatPath));
    auto fromTextFile = Material::LoadFromFile(tempMatPath);
    assert(fromTextFile != nullptr);
    assert(fromTextFile->GetName() == "Titanium Hull");
    assert(fromTextFile->GetShaderName() == "StandardPBR");
    assert(Maths::ApproximatelyEqual(fromTextFile->GetAlbedo().x, 0.72f));
    assert(Maths::ApproximatelyEqual(fromTextFile->GetRoughness(), 0.28f));
    assert(Maths::ApproximatelyEqual(fromTextFile->GetMetallic(), 1.0f));
    assert(Maths::ApproximatelyEqual(fromTextFile->GetSpecular(), 0.9f));
    assert(Maths::ApproximatelyEqual(fromTextFile->GetEmissive().z, 0.03f));
    assert(fromTextFile->GetLightChannels() == (LightChannel::Default | LightChannel::Character));
    assert(fromTextFile->IsTransparent());
    assert(!fromTextFile->IsWireframe());
    assert(!fromTextFile->IsUnlit());
    assert(fromTextFile->GetAlbedoTexturePath() == "shared/textures/titanium_albedo.dds");
    assert(fromTextFile->GetAlbedoTextureId() == AssetId::FromPath("shared/textures/titanium_albedo.dds"));
    assert(fromTextFile->GetNormalTextureId() == AssetId::FromPath("shared/textures/titanium_normal.dds"));
    assert(fromTextFile->GetRoughnessTextureId() == AssetId::FromPath("shared/textures/titanium_orm.dds"));
    std::filesystem::remove(tempMatPath);
    std::cout << "  Passed: Human-readable .mat text serialisation and MappedFile LoadFromFile verified.\n";

    std::cout << "[Test] Verifying cooked binary S3MT 96-byte record round-trip and string stripping...\n";
    const auto binaryBytes = titanium.SerialiseToBinary();
    assert(binaryBytes.size() == sizeof(MaterialBinaryRecord));

    // Auto-detecting LoadFromMemory must recognise the S3MT signature
    auto fromBinary = Material::LoadFromMemory(binaryBytes, "shared/materials/titanium.mat");
    assert(fromBinary != nullptr);
    assert(fromBinary->GetName() == "shared/materials/titanium.mat");
    assert(fromBinary->GetShaderName() == "StandardPBR");
    assert(fromBinary->GetShaderAssetId() == AssetId::FromPath("shaders/StandardPBR.hlsl"));
    assert(Maths::ApproximatelyEqual(fromBinary->GetRoughness(), 0.28f));
    assert(Maths::ApproximatelyEqual(fromBinary->GetMetallic(), 1.0f));
    assert(fromBinary->IsTransparent());
    assert(fromBinary->GetLightChannels() == (LightChannel::Default | LightChannel::Character));

    // Cooked binary must omit plain-text paths while retaining exact 64-bit FNV-1a AssetIds
    assert(fromBinary->GetAlbedoTexturePath().empty());
    assert(fromBinary->HasAlbedoTexture());
    assert(fromBinary->GetAlbedoTextureId() == AssetId::FromPath("shared/textures/titanium_albedo.dds"));
    assert(fromBinary->GetNormalTextureId() == AssetId::FromPath("shared/textures/titanium_normal.dds"));
    assert(fromBinary->GetRoughnessTextureId() == AssetId::FromPath("shared/textures/titanium_orm.dds"));
    std::cout << "  Passed: Binary S3MT serialisation, auto-detection, and plain-text path stripping verified.\n";

    std::cout << "\n>>> All Material Serialisation Verification Tests PASSED Successfully! <<<\n";
    return 0;
}
