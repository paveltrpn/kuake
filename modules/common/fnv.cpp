module;

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

export module common : fnv;

namespace tire {

constexpr auto d_fnvOffsetBasis64 = uint64_t{ 0xCBF29CE484222325 };
constexpr auto d_fnvPrime64 = uint64_t{ 0x100000001B3 };

// Computes the 64-bit FNV-1a hash over the given bytes; uint64_t arithmetic
// wraps modulo 2^64, which replaces the Python 64-bit mask, and an empty
// span yields the offset basis.
export auto fnv1a64( std::span<const std::byte> data ) -> uint64_t {
    auto hash = d_fnvOffsetBasis64;

    for ( const auto element : data ) {
        hash ^= std::to_integer<uint8_t>( element );
        hash *= d_fnvPrime64;
    }

    return hash;
}

// Same hash over string characters, a convenience for hashing names.
export auto fnv1a64( std::string_view data ) -> uint64_t {
    //
    return fnv1a64( std::as_bytes( std::span<const char>{ data } ) );
}

}  // namespace tire
