//----------------------------------------------------------------------------------------------------------------------
/// @file CatalogScenes.h
/// @brief Declares append-only lab generators over one unfinished document scene.
//----------------------------------------------------------------------------------------------------------------------

#pragma once
#include "Engine/Scene/SceneInstantiate.h"
#include "Scenes/VisibilityLab.h"
namespace lmx::scenes {
/// Appends deterministic visibility instances and optional walls; validates population bounds.
/// When the context holds every `palette`, `walls` and `marker` file, instances draw palette models
/// chosen by `visibilityLabSurface`, probes draw the marker and walls the wall models; otherwise
/// the original cube and icosphere primitives with four materials are drawn.
asset::AssetResult<void> appendVisibilityLab(rojoRHI::Device& device, engine::Scene& scene,
                                             const VisibilityLabParams& params,
                                             engine::GeneratorContext& context);
/// Appends scalable lights, pile and rebased orbits, retaining the document's saved material field.
asset::AssetResult<void> appendLightLab(engine::Scene& scene, uint32_t lights, uint32_t pile,
                                        const engine::EnvironmentHook& environment);
} // namespace lmx::scenes
