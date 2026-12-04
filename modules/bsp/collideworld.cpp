module;

#include <string>
#include <vector>

export module bsp : collideworld;

import : bspfile;

namespace tire {

// ============================================================================
// ============== CollideWorld ================================================
// ============================================================================

// Plain collision data cut of a parsed BSP map: planes, clipnode trees,
// models and the raw entity text, built and handed out by Bsp.
export struct CollideWorld {
    std::vector<DPlane> _planes{};
    std::vector<DsClipNode> _clipNodes{};
    std::vector<DModel> _models{};
    std::string _entityText{};
};

}  // namespace tire
