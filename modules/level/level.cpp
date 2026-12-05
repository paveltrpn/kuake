module;

#include <array>
#include <cstring>
#include <format>
#include <memory>
#include <print>
#include <stdexcept>
#include <string_view>
#include <span>

export module level : level;

import engcontrol;
import graph;
import mdl;
import pak;
import bsp;

namespace tire {

// ============================================================================
// ============== Level =======================================================
// ============================================================================

export struct Level {
public:
    Level() = delete;

    Level( std::span<std::shared_ptr<Pak>> paks )
        : _paks{ paks } {
        //
    }

    Level( const Level& other ) = delete;
    Level( Level&& other ) = delete;
    auto operator=( const Level& other ) -> Level& = delete;
    auto operator=( Level&& other ) -> Level& = delete;

    ~Level() = default;

    // TODO: get bsp data in format suitable to use by server for
    // entitites and player collision detection? event handling and other.
    // I.e. this data used  by server to simulate world every frame.
    auto bsp() -> std::shared_ptr<Bsp> {
        //
        return _level;
    }

    // auto printHeader() const -> void {
    //     std::println( "bsp header: version {}", _bspHeader._version );

    //     const auto entries = std::array{
    //         std::pair{ std::string_view{ "entities" }, &_bspHeader._entities },
    //         std::pair{ std::string_view{ "planes" }, &_bspHeader._planes },
    //         std::pair{ std::string_view{ "miptex" }, &_bspHeader._miptex },
    //         std::pair{ std::string_view{ "vertices" }, &_bspHeader._vertices },
    //         std::pair{ std::string_view{ "visilist" }, &_bspHeader._visilist },
    //         std::pair{ std::string_view{ "nodes" }, &_bspHeader._nodes },
    //         std::pair{ std::string_view{ "texinfo" }, &_bspHeader._texinfo },
    //         std::pair{ std::string_view{ "faces" }, &_bspHeader._faces },
    //         std::pair{ std::string_view{ "lightmaps" }, &_bspHeader._lightmaps },
    //         std::pair{ std::string_view{ "clipnodes" }, &_bspHeader._clipnodes },
    //         std::pair{ std::string_view{ "leaves" }, &_bspHeader._leaves },
    //         std::pair{ std::string_view{ "lface" }, &_bspHeader._lface },
    //         std::pair{ std::string_view{ "edges" }, &_bspHeader._edges },
    //         std::pair{ std::string_view{ "ledges" }, &_bspHeader._ledges },
    //         std::pair{ std::string_view{ "models" }, &_bspHeader._models },
    //     };

    //     for ( const auto& entry : entries ) {
    //         std::println( "{}: offset {} size {}", entry.first, entry.second->_offset, entry.second->_size );
    //     }
    // }

    // Accept map name and serach appropriate map
    // across pak files load it and build level graph, server data and other.
    virtual auto loadLevel( std::string_view levelName ) -> void = 0;

protected:
    std::span<std::shared_ptr<Pak>> _paks{};
    std::shared_ptr<Bsp> _level{};

private:
    auto registerCommands() -> void {
        // List pak entries of particular pak file.
        // call: $ listpakentries {pakname}
        tire::EngControl::addCommand( "listpakentries", [this]( const tire::CmdArgs& args ) -> void {
            //
        } );
    }
};

}  // namespace tire
