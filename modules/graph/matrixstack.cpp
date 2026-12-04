module;

#include <vector>

export module graph : matrixstack;

import algebra;

namespace tire {

// ============================================================================
// =================== MatrixStack ============================================
// ============================================================================

export struct MatrixStack final {
public:
    MatrixStack() = default;

    MatrixStack( const MatrixStack& other ) = delete;
    MatrixStack( MatrixStack&& other ) = delete;

    auto operator=( const MatrixStack& other ) -> MatrixStack& = delete;
    auto operator=( MatrixStack&& other ) -> MatrixStack& = delete;

    ~MatrixStack() = default;

    auto push( const algebra::matrix4f& matrix ) -> void {  //
        _stack.push_back( _stack.back() * matrix );
    }

    auto pop() -> void {
        //
        _stack.pop_back();
    }

    [[nodiscard]]
    auto top() const -> algebra::matrix4f {
        //
        return _stack.back();
    }

private:
    std::vector<algebra::matrix4f> _stack{ algebra::matrix4f{} };
};

}  // namespace tire
