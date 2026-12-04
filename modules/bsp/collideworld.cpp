module;

#include <optional>
#include <vector>

export module bsp : collideworld;

import : bspfile;
import : entities;

namespace tire {

// ============================================================================
// ============== CollideWorld ================================================
// ============================================================================

// Plain collision data cut of a parsed BSP map: planes, clipnode trees,
// models and the spawn spot found in the parsed entities, built and handed
// out by Bsp.
export struct CollideWorld {
    std::vector<DPlane> _planes{};
    std::vector<DsClipNode> _clipNodes{};
    std::vector<DModel> _models{};
    std::optional<SpawnPointSct> _spawn{};
};

}  // namespace tire
