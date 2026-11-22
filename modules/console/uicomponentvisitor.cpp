module;

#include <vulkan/vulkan.h>
#include "vulkan/vulkan_core.h"

export module console : uicomponentvisitor;

import : uigeometrybuffer;
import : label;
import : billboard;

namespace tire {

// ============================================================================
// =================== UiComponentVisitor =====================================
// ============================================================================

export struct UiComponentVisitor final {
    UiComponentVisitor( VkCommandBuffer cb, UiGeometryBuffer& labelBuffer, UiGeometryBuffer& billboardBuffer )
        : _cb{ cb }
        , _labelBuffer{ labelBuffer }
        , _billboardBuffer{ billboardBuffer } {
    }

    auto operator()( const tire::Label& item ) -> void {
        //
        _labelBuffer.updateGeometry( item, _cb );
    }

    auto operator()( const tire::Billboard& item ) -> void {
        //
        _billboardBuffer.updateGeometry( item, _cb );
    }

    VkCommandBuffer _cb;

    UiGeometryBuffer& _labelBuffer;
    UiGeometryBuffer& _billboardBuffer;
};

}  // namespace tire
