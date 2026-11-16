module;

#include <cstdint>

export module image : rgbaimage;

namespace tire {

// ============================================================================
// ======================= Image ==============================================
// ============================================================================

export struct RGBAImage {
    [[nodiscard]]
    virtual auto width() const -> int = 0;

    [[nodiscard]]
    virtual auto height() const -> int = 0;

    [[nodiscard]]
    virtual auto data() const -> const uint8_t* = 0;

    [[nodiscard]]
    auto components() const -> int {
        //
        return _components;
    };

    [[nodiscard]]
    auto bpp() const -> int {
        //
        return _bpp;
    };

    virtual ~RGBAImage() = default;

private:
    static constexpr int _components{ 4 };
    static constexpr int _bpp{ 32 };
};

}  // namespace tire
