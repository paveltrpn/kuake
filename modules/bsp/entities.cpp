module;

#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module bsp : entities;

import algebra;

import : bspfile;

namespace tire {

using namespace algebra;

// ============================================================================
// ============== EntityRawData ===============================================
// ============================================================================

// One parsed entity block: ordered key/value pairs from one brace block.
export struct EntityRawData {
    EntityRawData() = default;

    EntityRawData( const EntityRawData& other ) = default;
    EntityRawData( EntityRawData&& other ) = default;

    auto operator=( const EntityRawData& other ) -> EntityRawData& = default;
    auto operator=( EntityRawData&& other ) -> EntityRawData& = default;

    ~EntityRawData() = default;

    // Value of the first matching key, nullopt when the key is absent.
    [[nodiscard]]
    auto getValue( std::string_view key ) const -> std::optional<std::string> {
        for ( const auto& [name, value] : _pairs ) {
            if ( name == key ) {
                return value;
            }
        }

        return std::nullopt;
    }

    auto append( std::string key, std::string value ) -> void {
        _pairs.emplace_back( std::move( key ), std::move( value ) );
    }

private:
    std::vector<std::pair<std::string, std::string>> _pairs{};
};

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

// Parses the entity lump text into a list of key/value entities
// (ED_ParseEdict parity): one brace block per entity, "key" "value" pairs,
// keys and values truncated to the engine limits. Stray tokens between
// blocks are tolerated, an unterminated block keeps what was parsed.
export auto parseEntities( std::string_view text ) -> std::vector<EntityRawData> {
    auto entities = std::vector<EntityRawData>{};

    auto pos = size_t{ 0 };

    while ( true ) {
        const auto token = parseToken( text, pos );

        if ( !token.has_value() ) {
            break;
        }

        if ( token.value() != "{" ) {
            continue;
        }

        auto entity = EntityRawData{};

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

            entity.append( std::move( keyName ), std::move( valueText ) );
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
export auto findSpawnPoint( const std::vector<EntityRawData>& entities ) -> std::optional<SpawnPointSct> {
    for ( const auto& entity : entities ) {
        const auto classname = entity.getValue( "classname" );

        if ( !classname.has_value() || ( classname.value() != "info_player_start" ) ) {
            continue;
        }

        const auto originText = entity.getValue( "origin" );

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

        const auto angleText = entity.getValue( "angle" );

        if ( angleText.has_value() ) {
            spot._yaw = std::strtof( angleText.value().c_str(), nullptr );
        }

        return spot;
    }

    return std::nullopt;
}

}  // namespace tire
