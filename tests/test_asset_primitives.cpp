// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Engine/Assets/AssetHandle.h"
#include "Engine/Assets/AssetId.h"
#include "Engine/Assets/AssetPool.h"

#include <cassert>
#include <iostream>
#include <memory>
#include <string>

using namespace Sandbox3D::Engine;

namespace
{
    struct MoveOnlyDummyAsset
    {
        int         payload{ 0 };
        std::string label;

        explicit MoveOnlyDummyAsset(int v, std::string name = {})
            : payload(v)
            , label(std::move(name))
        {
        }

        MoveOnlyDummyAsset(const MoveOnlyDummyAsset&) = delete;
        MoveOnlyDummyAsset& operator=(const MoveOnlyDummyAsset&) = delete;
        MoveOnlyDummyAsset(MoveOnlyDummyAsset&&) noexcept = default;
        MoveOnlyDummyAsset& operator=(MoveOnlyDummyAsset&&) noexcept = default;
    };
}

int main()
{
    std::cout << "=== Running Asset Primitives Verification ===\n\n";

    // Compile-time constexpr FNV-1a and path normalisation checks
    static_assert(AssetId::FromPath("resources/entities/character.mesh") == AssetId::FromPath("entities/Character.MESH"));
    static_assert(AssetId::FromPath("resources\\environment\\terrain\\garsdale.trn") == AssetId::FromPath("environment/terrain/garsdale.trn"));
    static_assert(AssetId::FromPath("source/Shaders/Standard.hlsl") == AssetId::FromPath("shaders/standard.hlsl"));
    static_assert(!AssetId::FromPath("").IsValid());
    static_assert(!AssetId::FromPath("resources/").IsValid());

    std::cout << "[Test] Verifying runtime path canonicalisation and hash parity...\n";
    assert(CanonicaliseAssetPath("resources\\Entities//Character.MESH") == "entities/character.mesh");
    assert(CanonicaliseAssetPath("./source\\Shaders\\Terrain.hlsl") == "shaders/terrain.hlsl");
    assert(AssetId::FromPath("resources\\Entities//Character.MESH") == AssetId::FromPath("entities/character.mesh"));
    std::cout << "  Passed: CanonicaliseAssetPath and constexpr AssetId::FromPath match.\n";

    std::cout << "[Test] Verifying strictly sorted .3da extension classification...\n";
    assert(ClassifyAssetExtension("Standard.hlsl") == ArchiveCategory::Shaders);
    assert(ClassifyAssetExtension("SceneBuffers.hlsli") == ArchiveCategory::Shaders);
    assert(ClassifyAssetExtension("Standard_VS.cso") == ArchiveCategory::Shaders);
    assert(ClassifyAssetExtension("shared/materials/titanium.mat") == ArchiveCategory::Materials);
    assert(ClassifyAssetExtension("entities/character.mesh") == ArchiveCategory::Meshes);
    assert(ClassifyAssetExtension("environment/celestial/gaia_dr3_photometry_8k.dds") == ArchiveCategory::Textures);
    assert(ClassifyAssetExtension("environment/terrain/garsdale.trn") == ArchiveCategory::Terrain);
    assert(ClassifyAssetExtension("entities/ship_hull.col") == ArchiveCategory::Physics);
    assert(ClassifyAssetExtension("audio/thruster.aud") == ArchiveCategory::Audio);
    assert(ClassifyAssetExtension("shared/fonts/spacemono/SpaceMono-Regular.ttf") == ArchiveCategory::Fonts);
    assert(ClassifyAssetExtension("ui/hud.ui") == ArchiveCategory::Interface);
    assert(ClassifyAssetExtension("scenes/orbit.scene") == ArchiveCategory::Scenes);
    assert(!IsSupportedAssetPath("tools/terrain/SD68ne_DTM_1m.tif"));
    assert(!IsSupportedAssetPath("resources/shared/fonts/spacemono/OFL.txt"));
    assert(!IsSupportedAssetPath("resources/entities/.gitkeep"));
    assert(IsArchiveCategorySharded(ArchiveCategory::Textures));
    assert(!IsArchiveCategorySharded(ArchiveCategory::Shaders));
    std::cout << "  Passed: All 10 .3da categories classified and authoring files rejected.\n";

    std::cout << "[Test] Verifying AssetHandle<T> packing and AssetPool<T> generational lifecycle...\n";
    AssetPool<MoveOnlyDummyAsset> pool;
    const AssetId charId = AssetId::FromPath("entities/character.mesh");
    const AssetHandle<MoveOnlyDummyAsset> h1 = pool.Insert(
        charId,
        MoveOnlyDummyAsset(42, "v1"),
        CanonicaliseAssetPath("resources/entities/character.mesh")
    );

    assert(h1.IsValid());
    assert(AssetHandle<MoveOnlyDummyAsset>::FromPacked(h1.Packed()) == h1);
    assert(pool.ActiveCount() == 1);
    assert(pool.FindByPath("resources/Entities/character.mesh") == h1);
    assert(pool.GetPath(h1) == "entities/character.mesh");
    assert(pool.TryGet(h1) != nullptr && pool.TryGet(h1)->payload == 42);

    // Hot-reload in-place must preserve index and generation while returning the displaced asset
    auto displaced = pool.ReplaceInPlace(h1, MoveOnlyDummyAsset(99, "v2_reloaded"));
    assert(displaced.has_value() && displaced->payload == 42);
    assert(pool.TryGet(h1) != nullptr && pool.TryGet(h1)->payload == 99);

    // Removal must invalidate h1 and reuse the slot with an incremented generation
    auto removed = pool.Remove(h1);
    assert(removed.has_value() && removed->payload == 99);
    assert(pool.ActiveCount() == 0);
    assert(pool.TryGet(h1) == nullptr);
    assert(!pool.FindHandle(charId).IsValid());

    const AssetId cubeId = AssetId::FromPath("builtin/cube.mesh");
    const AssetHandle<MoveOnlyDummyAsset> h2 = pool.Insert(cubeId, MoveOnlyDummyAsset(7, "cube"), "builtin/cube.mesh");
    assert(h2.Index() == h1.Index());
    assert(h2.Generation() == h1.Generation() + 1u);
    assert(pool.TryGet(h1) == nullptr);
    assert(pool.TryGet(h2) != nullptr && pool.TryGet(h2)->payload == 7);
    std::cout << "  Passed: O(1) slot reuse, generation invalidation, and in-place reload replacement verified.\n";

    std::cout << "\n>>> All Asset Primitives Verification Tests PASSED Successfully! <<<\n";
    return 0;
}
