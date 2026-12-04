module;

#include <cstdint>
#include <exception>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module level : entities;

import algebra;

import : bspfile;

namespace tire {

using namespace algebra;

// COM_Parse style tokenizer for the entity text: skips whitespace, reads
// quoted strings with the quotes stripped and single character braces.
// Advances the read position, nullopt at end of input.
auto parseToken( std::string_view data, size_t& pos ) -> std::optional<std::string_view> {
    while ( ( pos < data.size() ) && ( data[pos] <= ' ' ) ) {
        ++pos;
    }

    if ( pos >= data.size() ) {
        return std::nullopt;
    }

    if ( data[pos] == '"' ) {
        ++pos;

        const auto start = pos;

        while ( ( pos < data.size() ) && ( data[pos] != '"' ) ) {
            ++pos;
        }

        const auto token = data.substr( start, pos - start );

        if ( pos < data.size() ) {
            ++pos;  // Consume the closing quote.
        }

        return token;
    }

    // Single character tokens for the brace block structure.
    if ( ( data[pos] == '{' ) || ( data[pos] == '}' ) ) {
        const auto token = data.substr( pos, 1 );

        ++pos;

        return token;
    }

    // Regular word, ends at whitespace.
    const auto start = pos;

    while ( ( pos < data.size() ) && ( data[pos] > ' ' ) ) {
        ++pos;
    }

    return data.substr( start, pos - start );
}

// ============================================================================
// ============== EntitySct ===================================================
// ============================================================================

// One parsed entity block: ordered key/value pairs from one brace block.
export struct EntitySct {
    EntitySct() = default;

    EntitySct( const EntitySct& other ) = default;
    EntitySct( EntitySct&& other ) = default;

    auto operator=( const EntitySct& other ) -> EntitySct& = default;
    auto operator=( EntitySct&& other ) -> EntitySct& = default;

    ~EntitySct() = default;

    // Value of the first matching key, nullopt when the key is absent.
    [[nodiscard]]
    auto findValue( std::string_view key ) const -> std::optional<std::string> {
        for ( const auto& [name, value] : _pairs ) {
            if ( name == key ) {
                return value;
            }
        }

        return std::nullopt;
    }

    std::vector<std::pair<std::string, std::string>> _pairs{};
};

// Parses the entity lump text into a list of key/value entities
// (ED_ParseEdict parity): one brace block per entity, "key" "value" pairs,
// keys and values truncated to the engine limits. Stray tokens between
// blocks are tolerated, an unterminated block keeps what was parsed.
export auto parseEntities( std::string_view text ) -> std::vector<EntitySct> {
    auto entities = std::vector<EntitySct>{};

    auto pos = size_t{ 0 };

    while ( true ) {
        const auto token = parseToken( text, pos );

        if ( !token.has_value() ) {
            break;
        }

        if ( token.value() != "{" ) {
            continue;
        }

        auto entity = EntitySct{};

        while ( true ) {
            const auto key = parseToken( text, pos );

            if ( !key.has_value() ) {
                break;
            }

            if ( key.value() == "}" ) {
                break;
            }

            const auto value = parseToken( text, pos );

            if ( !value.has_value() ) {
                break;
            }

            auto keyName = std::string{ key.value() };
            auto valueText = std::string{ value.value() };

            if ( keyName.size() > static_cast<size_t>( d_maxKey ) ) {
                keyName.resize( static_cast<size_t>( d_maxKey ) );
            }

            if ( valueText.size() > static_cast<size_t>( d_maxValue ) ) {
                valueText.resize( static_cast<size_t>( d_maxValue ) );
            }

            entity._pairs.emplace_back( std::move( keyName ), std::move( valueText ) );
        }

        entities.push_back( std::move( entity ) );
    }

    return entities;
}

// ============================================================================
// ============== SpawnPointSct ===============================================
// ============================================================================

// Map spawn spot: origin at feet level and the yaw from the angle key.
export struct SpawnPointSct {
    vector3f _origin{};
    float _yaw{};
};

// Finds the first info_player_start entity: origin from the "origin" key
// ("x y z"), yaw from the "angle" key (engine maps angle to angles[1]
// parity). Nullopt when the map has no spawn spot or a malformed one.
export auto findSpawnPoint( const std::vector<EntitySct>& entities ) -> std::optional<SpawnPointSct> {
    for ( const auto& entity : entities ) {
        const auto classname = entity.findValue( "classname" );

        if ( !classname.has_value() || ( classname.value() != "info_player_start" ) ) {
            continue;
        }

        const auto originText = entity.findValue( "origin" );

        if ( !originText.has_value() ) {
            return std::nullopt;
        }

        auto origin = vector3f{};

        if ( std::sscanf( originText.value().c_str(), "%f %f %f", &origin[0], &origin[1], &origin[2] ) != 3 ) {
            return std::nullopt;
        }

        auto spot = SpawnPointSct{};
        spot._origin = origin;
        spot._yaw = 0.0f;

        const auto angleText = entity.findValue( "angle" );

        if ( angleText.has_value() ) {
            spot._yaw = std::strtof( angleText.value().c_str(), nullptr );
        }

        return spot;
    }

    return std::nullopt;
}

}  // namespace tire
