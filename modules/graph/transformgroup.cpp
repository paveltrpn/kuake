module;

export module graph : transformgroup;

import : group;

import algebra;

namespace tire {

// ============================================================================
// =================== TransformGroup =========================================
// ============================================================================

export struct TransformGroup final : public Group {
public:
    TransformGroup() = default;

    TransformGroup( const TransformGroup& other ) = delete;
    TransformGroup( TransformGroup&& other ) = delete;

    auto operator=( const TransformGroup& other ) -> TransformGroup& = delete;
    auto operator=( TransformGroup&& other ) -> TransformGroup& = delete;

    ~TransformGroup() override = default;

    auto accept( Visitor& visitor ) -> void override {
        //
        visitor.apply( *this );
    }

    auto matrix() const -> algebra::matrix4f {
        //
        return _matrix;
    }

    auto setMatrix( const algebra::matrix4f& matrix ) -> void {
        //
        _matrix = matrix;
    }

private:
    algebra::matrix4f _matrix{};
};

}  // namespace tire
