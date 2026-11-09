
module;

export module mdl : mdl;

namespace tire {

// ============================================================================
// ============== Mdl =========================================================
// ============================================================================

export struct Mdl final {
    Mdl() = default;

    Mdl( const Mdl& other ) = default;
    Mdl( Mdl&& other ) = default;

    auto operator=( const Mdl& other ) -> Mdl& = default;
    auto operator=( Mdl&& other ) -> Mdl& = default;

    ~Mdl() = default;
};

}  // namespace tire
