module;

#include <print>
#include <memory>
#include <string>
#include <tuple>
#include <vector>
#include <array>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <format>
#include <stdexcept>

export module barewindow : testscene;

import config;
import log;
import program;
import pipeline;
import mesh;
import algebra;
import graph;
import pak;
import mdl;

auto testScene() -> std::shared_ptr<tire::Scene> {
    auto scene = std::make_shared<tire::Scene>();

    auto program = tire::Program{ tire::TextProgramSource( "forwardlight" ) };

    auto pipeline = std::make_unique<tire::PipelineForwardLight>();
    pipeline->buildPipeline( program );

    auto sg = std::make_shared<tire::StateGroup>( std::move( pipeline ) );

    const auto bodies = std::vector<std::tuple<std::string, tire::algebra::vector3f>>{
        { "box", tire::algebra::vector3f{ -1.5f, 0.0f, 0.0f } },
        { "frame", tire::algebra::vector3f{ 0.0f, 0.0f, 0.0f } },
        { "prism", tire::algebra::vector3f{ 1.5f, 0.0f, 0.0f } },
    };

    for ( auto [name, offset] : bodies ) {
        const auto objPath = tire::Config::instance().basePath() / "assets/bodies" / ( name + ".obj" );

        auto obj = tire::readWavefrontObjFile( objPath.string() );

        if ( !obj.has_value() ) {
            tire::log::fatal()( "{}", obj.error() );
        }

        const auto mesh = tire::IndexedMesh{ std::move( *( obj.value() ) ) };

        auto drawable = std::make_shared<tire::Drawable>( mesh );

        auto tg = std::make_shared<tire::TransformGroup>();
        tg->setMatrix( tire::algebra::translate( offset ) );

        tg->attach( drawable );
        sg->attach( tg );
    }

    // Omni lights above and around the body row, placed kogl m02.kt style:
    // each light wrapped in a TransformGroup carrying its offset, attached as
    // a sibling of the body TransformGroups inside the same StateGroup. Lights
    // are skipped by DrawVisitor (empty Visitor overloads) and collected per
    // frame by the LightCollectorVisitor run in Scene::walk.
    const auto lights = std::vector<std::tuple<tire::algebra::vector3f, tire::algebra::vector3f, float, float>>{
        { tire::algebra::vector3f{ -2.0f, 2.5f, 0.0f }, tire::algebra::vector3f{ 1.0f, 0.95f, 0.85f }, 2.0f, 7.0f },
        { tire::algebra::vector3f{ 2.0f, 2.5f, 0.0f }, tire::algebra::vector3f{ 1.0f, 0.2f, 0.15f }, 2.0f, 6.0f },
        { tire::algebra::vector3f{ 0.0f, 1.5f, 2.0f }, tire::algebra::vector3f{ 0.2f, 1.0f, 0.25f }, 1.5f, 5.0f },
        { tire::algebra::vector3f{ 3.0f, 2.0f, 0.0f }, tire::algebra::vector3f{ 0.25f, 0.45f, 1.0f }, 3.0f, 8.0f },
        { tire::algebra::vector3f{ -1.5f, 1.0f, 1.5f }, tire::algebra::vector3f{ 1.0f, 0.9f, 0.2f }, 1.0f, 4.0f },
    };

    for ( auto [offset, color, intensity, radius] : lights ) {
        auto light = std::make_shared<tire::OmniLight>();
        light->setColor( color );
        light->setIntensity( intensity );
        light->setRadius( radius );

        auto tg = std::make_shared<tire::TransformGroup>();
        tg->setMatrix( tire::algebra::translate( offset ) );

        tg->attach( light );
        sg->attach( tg );
    }

    auto locale = std::make_shared<tire::Locale>();
    locale->attachStateGroup( sg );

    scene->attachLocale( locale );

    return scene;
}

// Reads a loose .mdl file fully into memory. All failure modes name the
// path so a multi-file invocation reports which file is broken.
auto readMdlFile( const std::string& path ) -> std::vector<std::byte> {
    auto stream = std::ifstream{ path, std::ios::binary };

    if ( !stream.is_open() ) {
        throw std::runtime_error( std::format( "mdl: cannot open file: {}", path ) );
    }

    stream.seekg( 0, std::ios::end );

    const auto size = static_cast<std::streamoff>( stream.tellg() );

    if ( size < 0 ) {
        throw std::runtime_error( std::format( "mdl: cannot determine size of file: {}", path ) );
    }

    if ( size == 0 ) {
        throw std::runtime_error( std::format( "mdl: empty file: {}", path ) );
    }

    stream.seekg( 0, std::ios::beg );

    auto data = std::vector<std::byte>( static_cast<size_t>( size ) );

    stream.read( reinterpret_cast<char*>( data.data() ), static_cast<std::streamsize>( data.size() ) );

    if ( !stream ) {
        throw std::runtime_error( std::format( "mdl: short read on file: {}", path ) );
    }

    return data;
}

// Builds a test scene with all given loose .mdl files laid out in one row
// along +X with gaps, each normalized to ~unit scale, all animated by the
// mdl draw pass installed by BareWindow.
auto mdlScene( const std::vector<std::string>& files ) -> std::shared_ptr<tire::Scene> {
    auto scene = std::make_shared<tire::Scene>();

    // Quake palette from the base game pak.
    const auto pakPath = tire::Config::instance().basePath() / "id1/pak0.pak";
    auto pak = tire::Pak{ pakPath };

    const std::string_view palettePath{ "gfx/palette.lmp" };

    const auto paletteEntry = pak.find( palettePath );

    if ( !paletteEntry.has_value() ) {
        throw std::runtime_error(
            std::format( "mdl: palette entry {} not found in {}", palettePath, pakPath.string() ) );
    }

    auto paletteData = pak.read( *paletteEntry );

    constexpr size_t paletteSize{ 768 };

    if ( paletteData.size() != paletteSize ) {
        throw std::runtime_error( std::format( "mdl: palette entry {} has size {} bytes, expected {}", palettePath,
                                               paletteData.size(), paletteSize ) );
    }

    auto palette = std::array<std::byte, paletteSize>{};

    std::memcpy( palette.data(), paletteData.data(), palette.size() );

    auto program = tire::Program{ tire::TextProgramSource( "mdl" ) };

    auto pipeline = std::make_unique<tire::PipelineMdl>();
    pipeline->buildPipeline( program );

    const auto skinLayout = pipeline->pipelineSescSetsLayout()[0];

    auto sg = std::make_shared<tire::StateGroup>( std::move( pipeline ) );

    constexpr float gap{ 0.5f };

    float xCursor{};

    std::vector<float> positions{};
    std::vector<float> scales{};
    std::vector<std::shared_ptr<tire::TransformGroup>> groups{};

    for ( const auto& file : files ) {
        std::println( " ============== {}", file );
        auto data = readMdlFile( file );

        auto mdl = std::make_shared<tire::Mdl>( std::move( data ) );

        auto drawable = std::make_shared<tire::MdlDrawable>( mdl, palette, skinLayout );

        const auto radius = mdl->header()._boundingRadius;

        // Normalize to ~unit size so the default camera at (0, 0, 4) sees
        // the whole row.
        const auto scale = radius > 0.0f ? 1.0f / radius : 1.0f;

        auto tg = std::make_shared<tire::TransformGroup>();
        tg->attach( drawable );

        positions.push_back( xCursor );
        xCursor += 2.0f * radius * scale + gap;

        scales.push_back( scale );
        groups.push_back( std::move( tg ) );

        tire::log::info()( "mdl: loaded {}, bounding radius {}", file, radius );
    }

    // Center the row on the origin.
    const auto shift = -( positions.front() + positions.back() ) * 0.5f;

    for ( size_t i{ 0 }; i < groups.size(); ++i ) {
        const auto x = positions[i] + shift;

        groups[i]->setMatrix( tire::algebra::translate( x, 0.0f, 0.0f ) *
                              tire::algebra::scale( scales[i], scales[i], scales[i] ) );

        sg->attach( groups[i] );
    }

    // Omni lights above and around the model row so the per-pixel forward
    // lighting in the mdl shaders has something to work with.
    const auto lights = std::vector<std::tuple<tire::algebra::vector3f, tire::algebra::vector3f, float, float>>{
        { tire::algebra::vector3f{ -1.5f, 2.0f, 1.0f }, tire::algebra::vector3f{ 1.0f, 0.95f, 0.85f }, 2.0f, 6.0f },
        { tire::algebra::vector3f{ 3.0f, 2.0f, 0.0f }, tire::algebra::vector3f{ 0.3f, 0.5f, 1.0f }, 2.0f, 6.0f },
        { tire::algebra::vector3f{ 0.0f, 1.0f, 2.5f }, tire::algebra::vector3f{ 0.25f, 1.0f, 0.4f }, 1.0f, 4.0f },
    };

    for ( auto [offset, color, intensity, radius] : lights ) {
        auto light = std::make_shared<tire::OmniLight>();
        light->setColor( color );
        light->setIntensity( intensity );
        light->setRadius( radius );

        auto tg = std::make_shared<tire::TransformGroup>();
        tg->setMatrix( tire::algebra::translate( offset ) );

        tg->attach( light );
        sg->attach( tg );
    }

    auto locale = std::make_shared<tire::Locale>();
    locale->attachStateGroup( sg );

    scene->attachLocale( locale );

    return scene;
}
