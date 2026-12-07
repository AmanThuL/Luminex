//----------------------------------------------------------------------------------------------------------------------
/// @file LightLab.h
/// @brief Declares LightLab's device-free light and orbit-track generation.
//----------------------------------------------------------------------------------------------------------------------

#pragma once

#include "Engine/Asset/Model/SceneAnimation.h"
#include "Engine/Geometry/Mesh.h"
#include "Engine/Lights/LocalLight.h"

#include <cstdint>
#include <vector>

namespace lmx::scenes {

/// Lights-per-froxel reference count: `lightLabRange` returns `kLightLabReferenceRange` at exactly
/// this population, and scales as `1/sqrt(n)` away from it so density (lights per unit footprint
/// area times range squared) stays constant across every requested `n`.
constexpr uint32_t kLightLabReferenceLightCount = 256;

/// `lightLabRange(kLightLabReferenceLightCount)`, metres. Chosen so neighbouring lights on the
/// reference grid's spacing (`2 * kLightLabGridHalfExtent / sqrt(kLightLabReferenceLightCount)`)
/// overlap without one light's range spanning the whole field.
constexpr float kLightLabReferenceRange = 5.0f;

/// Half the side length, metres, of the saved field footprint the light grid occupies for every
/// `n`; only spacing between lights shrinks as `n` grows.
constexpr float kLightLabGridHalfExtent = 20.0f;

/// Seconds per revolution given to every orbiting light; divides the 12 s camera-rail loop so the
/// scene's motion repeats exactly with the rail.
constexpr float kLightLabOrbitPeriod = 6.0f;

/// Triangle count of `makeLightLabLantern()`'s closed octagonal body and caps.
constexpr uint32_t kLightLabLanternTriangles = 92;

/// Builds the lantern drawn at each generated light: a closed octagonal paper body centred on
/// the origin, 0.161 m tall and 0.14 m wide, the size a light of `kLightLabReferenceRange` shows.
/// The generator scales it by `range / kLightLabReferenceRange`. Closed and convex around its
/// centre, so the light inside it never lights its outer faces.
engine::MeshData makeLightLabLantern();

/// Returns the world-space point every `--lab-light-pile` light shares: near the centre of the
/// camera rail's view, so a saturated froxel is visible across the loop.
glm::vec3 lightLabPilePosition();

/// The per-light range at population `n`, scaled by `1/sqrt(n)` from the reference population and
/// range above so lights-per-unit-area times range^2 is constant. `n` must be at least 1.
float lightLabRange(uint32_t n);

/// Builds `n` deterministic lab lights on a jittered grid over `kLightLabGridHalfExtent`'s fixed
/// footprint, with heights between 0.35 and 0.65 times their range so every light illuminates
/// the floor even at the largest population; plus `pile` extra point lights stacked at
/// `lightLabPilePosition()`, in a fixed creation order: the `n` grid lights first (so
/// `LightOrbitTrack::light` indices from `lightLabTracks` stay valid), then the `pile` pile lights.
/// One in four grid lights (index % 4
/// == 1) is a spot pointing down with a deterministic tilt; the rest, including every pile light,
/// are points. Two calls at the same `(n, pile)` produce identical fields and byte-identical packed
/// LightRows: the seed, palette and derived values are fixed functions of the light's index.
/// `n` must be at least 1 and `n + pile` must not exceed `engine::kMaxLocalLights`.
std::vector<engine::LocalLight> lightLabLights(uint32_t n, uint32_t pile);

/// Builds the closed-form orbit tracks for `lightLabLights(n, pile)`'s orbiting grid lights (index
/// % 4 == 2): `LightOrbitTrack::light` is that light's position in the vector `lightLabLights`
/// returns, so the pair must be called with the same `(n, pile)`. Pile lights never orbit. Every
/// returned track's `period` is `kLightLabOrbitPeriod`, which divides the document rail duration.
std::vector<asset::LightOrbitTrack> lightLabTracks(uint32_t n, uint32_t pile);

} // namespace lmx::scenes
