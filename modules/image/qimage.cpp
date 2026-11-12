module;

#include <vector>
#include <cstdint>

export module image : qimage;

import : image;

namespace tire {

// ============================================================================
// ======================= QImage =============================================
// ============================================================================

// Name refers to "Quake Image", not qt related class.
struct QImage {
    QImage( std::vector<std::byte> data, const std::array<std::byte, 768>& palette );
};

}  // namespace tire
