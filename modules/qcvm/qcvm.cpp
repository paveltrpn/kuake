module;

export module qcvm : qcvm;

import : qcvmdef;

namespace tire {

// ============================================================================
// ============== QCVM ========================================================
// ============================================================================

export struct QCVM final {
public:
    QCVM() = default;

    QCVM( const QCVM& rhs ) = delete;
    QCVM( QCVM&& rhs ) noexcept = default;

    auto operator=( const QCVM& rhs ) -> QCVM& = delete;
    auto operator=( QCVM&& rhs ) noexcept -> QCVM& = default;

    ~QCVM() = default;
};

}  // namespace tire
