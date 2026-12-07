//----------------------------------------------------------------------------------------------------------------------
/// @file VisibilityLab.h
/// @brief Declares VisibilityLab's device-free layouts, terrace grade and palette surface cycle.
//----------------------------------------------------------------------------------------------------------------------

#pragma once

#include <glm/vec3.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace lmx::scenes {

/// Where VisibilityLab places its ordinary instances; the five boundary probes never move.
enum class VisibilityLabLayout {
    Ground,  ///< A square of `ceil(sqrt(n))` per side on the X/Z plane, raised by the grade.
    Lattice, ///< The original floating cube of `ceil(cbrt(n))` per side.
};

/// Parses `ground` or `lattice`; returns empty for any other word.
std::optional<VisibilityLabLayout> parseVisibilityLabLayout(std::string_view word);

/// Terrace rule for the ground layout: an ordinary instance rises by `step` for every break that
/// lies below `|x + z|` of its position. Empty breaks leave the ground flat.
struct VisibilityLabGrade {
    std::vector<float> breaks; ///< Ascending `|x + z|` thresholds in metres.
    float step = 0.0f;         ///< Height added per crossed break in metres.
};

/// Height the grade adds at ground position `(x, z)`; beyond the last break it stays at the top.
float visibilityLabGradeHeight(const VisibilityLabGrade& grade, float x, float z);

/// Effective VisibilityLab generator parameters after document values and CLI overrides.
struct VisibilityLabParams {
    uint32_t instances = 4096;                                ///< Probes plus ordinary instances.
    uint32_t occluders = 0;                                   ///< Walls between camera and field.
    VisibilityLabLayout layout = VisibilityLabLayout::Ground; ///< Ordinary instance layout.
    VisibilityLabGrade grade; ///< Terrace rule for the ground layout.
};

/// One generated instance before its mesh is chosen, in creation order.
struct VisibilityLabSlot {
    /// Probe or cube centre; a palette model's base centre stands here for ordinary slots.
    glm::vec3 position{0.0f};
    float scale = 1.0f; ///< Probe or cube edge length in metres.
    bool probe = false; ///< One of the five camera-relative boundary probes.
};

/// One occluder box: centre and full extent.
struct VisibilityLabWall {
    glm::vec3 position{0.0f}; ///< Box centre.
    glm::vec3 scale{1.0f};    ///< Box extent in metres.
};

/// Spacing between neighbouring ordinary slots in metres, along every layout axis.
constexpr float kVisibilityLabSpacing = 3.0f;

/// Returns `instances` slots: the five boundary probes on the initial camera's frustum edges and
/// near plane (fewer when `instances < 5`), then the ordinary slots of `layout` with one seeded
/// jitter draw per axis in X, Y, Z order. The ground layout adds `grade` to each ordinary slot's
/// height at its jittered X/Z; the lattice ignores it. The lattice reproduces the original
/// generator's positions bit for bit. `instances` must be 1..1048576.
std::vector<VisibilityLabSlot> visibilityLabSlots(uint32_t instances, VisibilityLabLayout layout,
                                                  const VisibilityLabGrade& grade);

/// Returns `occluders` walls at z = -5 between the initial camera and the field, spread across the
/// slots' cube bounds (at least 12 m wide and 8 m tall) with gaps between them, 0.2 m deep.
std::vector<VisibilityLabWall> visibilityLabWalls(std::span<const VisibilityLabSlot> slots,
                                                  uint32_t occluders);

/// The surface a palette instance at creation index `index` takes, following the original
/// four-material cycle: indices 0 and 1 of every four are opaque, 2 is masked one-sided and 3 is
/// masked two-sided.
enum class VisibilityLabSurface {
    Opaque,         ///< Opaque, single-sided.
    Masked,         ///< Alpha-masked, single-sided.
    MaskedTwoSided, ///< Alpha-masked, two-sided.
};

/// Surface class for creation index `index`.
VisibilityLabSurface visibilityLabSurface(uint32_t index);

/// Position of creation index `index` among earlier indices of the same surface class, which
/// picks a palette model by cycling through that class's models.
uint32_t visibilityLabSurfaceOrdinal(uint32_t index);

} // namespace lmx::scenes
