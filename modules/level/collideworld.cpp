module;

#include <optional>
#include <vector>

export module level : collideworld;

import bsp;

namespace tire {

// Plain collision data cut of a parsed BSP map: planes, clipnode trees,
// models and the spawn spot found in the parsed entities, assembled and
// owned by LevelServer.
export struct CollideWorld {
    std::vector<BspPlane> _planes{};
    std::vector<BspClipNodeShort> _clipNodes{};
    std::vector<BspModel> _models{};
    std::optional<SpawnPointSct> _spawn{};
};

}  // namespace tire
