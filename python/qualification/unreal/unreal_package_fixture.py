"""Run inside the selected Unreal Editor to create and inspect the source fixture."""

import json
import os
from pathlib import Path
import re

import unreal


REQUESTED = "/Game/Maps/Requested"
SECOND = "/Game/Maps/Second"
UNRELATED = "/Game/Maps/Contamination/Unrelated"
SHARED = "/Game/Materials/Shared"

# Global resources used by native initialization across the target minors. The
# values come from this installation's base configuration, so renamed defaults
# do not inherit a package path from a different engine build.
ENGINE_DEFAULTS = {
    "DefaultMaterialName": "UMaterial default surface material",
    "DefaultLightFunctionMaterialName": "UMaterial default light function",
    "DefaultDeferredDecalMaterialName": "UMaterial default deferred decal",
    "DefaultPostProcessMaterialName": "UMaterial default post-process material",
    "DefaultTextureName": "UEngine::InitializeObjectReferences fallback texture",
    "DefaultDiffuseTextureName": "UEngine::InitializeObjectReferences fallback diffuse",
    "HighFrequencyNoiseTextureName": "UEngine::InitializeObjectReferences high-frequency noise",
    "DefaultBokehTextureName": "UEngine::InitializeObjectReferences bokeh texture",
    "PreIntegratedSkinBRDFTextureName": "UEngine::ConditionallyLoadPreIntegratedSkinBRDFTexture",
    "MiniFontTextureName": "UEngine::InitializeObjectReferences mini font",
    "DefaultPhysMaterialName": "UEngine::InitializeObjectReferences default physics material",
    "NaniteHiddenSectionMaterialName": "UEngine::InitializeObjectReferences Nanite hidden sections",
    "DebugMeshMaterialName": "UEngine::InitializeObjectReferences debug meshes",
    "EmissiveMeshMaterialName": "UEngine::InitializeObjectReferences emissive meshes",
    "RemoveSurfaceMaterialName": "UEngine::InitializeObjectReferences surface removal",
    "InvalidLightmapSettingsMaterialName": "UEngine::InitializeObjectReferences lightmap fallback",
    "DefaultFlattenMaterialName": "UEngine::InitializeObjectReferences editor flattening",
    "DefaultHLODFlattenMaterialName": "UEngine::InitializeObjectReferences HLOD flattening",
    "DefaultLandscapeFlattenMaterialName": "UEngine::InitializeObjectReferences landscape flattening",
    "WeightMapPlaceholderTextureName": "UEngine::InitializeObjectReferences weight map fallback",
    "WeightMapArrayPlaceholderTextureName": "UEngine::InitializeObjectReferences weight map array fallback",
    "LightMapDensityTextureName": "UEngine::InitializeObjectReferences light map density",
}


def startup_roots():
    section = ""
    source = Path(os.environ["DARKHEPHY_UE_BASE_ENGINE"])
    roots = {
        "/Engine/EngineMaterials/PhAT_JointLimitMaterial": "UEngine::InitializeObjectReferences constraint limit",
    }
    for line in source.read_text(encoding="utf-8-sig").splitlines():
        line = line.strip()
        if line.startswith("["):
            section = line[1:-1]
            continue

        key, _, value = line.partition("=")
        match = re.match(r"(/Engine/[A-Za-z0-9_/]+)(?:\.|$)", value.strip())
        if not match:
            continue

        reason = None
        if section == "Engine.StartupPackages" and key == "+Package":
            reason = "engine-declared startup package"
        elif section == "/Script/Engine.Engine":
            reason = ENGINE_DEFAULTS.get(key)
        elif section == "SlateStyle" and key == "DefaultFontName":
            reason = "default Slate startup font"
        elif (
            section == "/Script/EngineSettings.GameMapsSettings"
            and key == "ServerDefaultMap"
        ):
            reason = "inherited server startup map collected by the cooker"

        if reason:
            roots[match[1]] = (
                f"Engine/Config/BaseEngine.ini [{section}] {key}: {reason}"
            )

    return roots


def create_maps():
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(
        "Shared", "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew()
    )
    if material is None or not unreal.EditorAssetLibrary.save_loaded_asset(material):
        raise RuntimeError("Could not save the fixture material")

    levels = unreal.EditorLoadingAndSavingUtils
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    for package in (REQUESTED, SECOND, UNRELATED):
        world = levels.new_blank_map(False)
        if world is None:
            raise RuntimeError(f"Could not create {package}")

        actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(0, 0, 200))
        if package != UNRELATED:
            actor = actors.spawn_actor_from_class(
                unreal.StaticMeshActor, unreal.Vector()
            )
            component = actor.get_editor_property("static_mesh_component")
            component.set_static_mesh(cube)
            component.set_material(0, material)

        if not levels.save_map(world, package):
            raise RuntimeError(f"Could not save {package}")


def source_graph():
    startup = startup_roots()
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    registry.scan_paths_synchronous(["/Game", "/Engine"], force_rescan=True)
    options = unreal.AssetRegistryDependencyOptions(
        include_hard_package_references=True,
        include_soft_package_references=True,
        include_searchable_names=False,
        include_soft_management_references=False,
        include_hard_management_references=False,
    )
    graph = {}
    pending = [REQUESTED, SECOND, UNRELATED, *startup]
    while pending:
        package = pending.pop()
        if package in graph:
            continue

        if not registry.get_assets_by_package_name(
            package, include_only_on_disk_assets=True
        ):
            raise RuntimeError(f"No on-disk registry entry for {package}")

        deps = registry.get_dependencies(package, options) or []
        graph[package] = sorted(
            str(dep) for dep in deps if not str(dep).startswith("/Script/")
        )
        pending.extend(graph[package])

    Path(os.environ["DARKHEPHY_UE_SOURCE"]).write_text(
        json.dumps({"graph": graph, "startup": startup}, indent=2, sort_keys=True),
        encoding="utf-8",
    )


if __name__ == "__main__":
    create_maps()
    if os.environ.get("DARKHEPHY_UE_SOURCE"):
        source_graph()
