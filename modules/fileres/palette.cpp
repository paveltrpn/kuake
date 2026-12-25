module;

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <vector>

export module fileres : palette;

import common;

namespace tire {

// Quake palette lump: entry path inside the paks and its fixed byte size.
export constexpr auto d_paletteLumpSize = size_t{ 768 };
export constexpr auto d_paletteLumpPath = std::string_view{ "gfx/palette.lmp" };

// Palette indices >= fullbrightStart ignore lighting (fullbright colors),
// mirrors FULLBRIGHT_START in the reference. Reserved for future mdl skin
// lighting work.
export constexpr auto d_fullbrightStart = uint8_t{ 224 };

constexpr auto d_paletteGrayRamp =
    std::array<uint8_t, 16>{ 0, 15, 31, 47, 63, 75, 91, 107, 123, 139, 155, 171, 187, 203, 219, 235 };

export constexpr auto d_transparentPaletteIndex = uint8_t{ std::numeric_limits<uint8_t>::max() };

// ============================================================================
// ================================ Palette ===================================
// ============================================================================

export struct Palette final {
    explicit Palette( std::vector<std::byte> data ) {
        exception::require(
            data.size() == d_paletteLumpSize,
            [&data]() -> std::string {
                return std::format( "palette entry {} has size {} bytes, expected {}", d_paletteLumpPath, data.size(),
                                    d_paletteLumpSize );
            },
            exception::ErrCode::RESOURCE );

        std::copy( data.begin(), data.end(), _data.begin() );

        for ( size_t i{ 0 }; i < d_paletteGrayRamp.size(); ++i ) {
            const auto expected = d_paletteGrayRamp[i];
            const auto r = static_cast<uint8_t>( _data[i * 3 + 0] );
            const auto g = static_cast<uint8_t>( _data[i * 3 + 1] );
            const auto b = static_cast<uint8_t>( _data[i * 3 + 2] );

            exception::require(
                ( r == expected ) && ( g == expected ) && ( b == expected ),
                [&]() -> std::string {
                    return std::format( "bad palette, index {} must be ({}, {}, {}) but is ({}, {}, {})", i, expected,
                                        expected, expected, r, g, b );
                },
                exception::ErrCode::RESOURCE );
        }
    }

    Palette( const Palette& other ) = default;
    Palette( Palette&& other ) noexcept = default;

    auto operator=( const Palette& other ) -> Palette& = default;
    auto operator=( Palette&& other ) noexcept -> Palette& = default;

    ~Palette() = default;

    [[nodiscard]]
    auto data() const -> std::span<const std::byte> {
        return _data;
    }

private:
    std::array<std::byte, d_paletteLumpSize> _data{};
};

}  // namespace tire
