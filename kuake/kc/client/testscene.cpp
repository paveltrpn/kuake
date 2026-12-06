module;

#include <array>
#include <print>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>
#include <cstddef>
#include <cstring>
#include <format>
#include <stdexcept>

export module client : testscene;

import log;
import program;
import pipeline;
import algebra;
import graph;
import pak;
import mdl;
import level;
import protocol;
import bsp;

namespace tire {

// ============================================================================
// ============================== BspScene ====================================
// ============================================================================

// Result of the bsp test scene build: the render scene plus the level locale
// holding the BSP map, driven by the client-side BSP draw pass.
export struct BspScene {
    std::shared_ptr<Scene> _scene{};
    std::shared_ptr<Locale> _levelLocale{};
};

// Loads the Quake palette lump from the loaded paks by name and validates
// its fixed size.
auto loadPalette( const std::shared_ptr<tire::PakCollection>& paks ) -> std::array<std::byte, d_paletteLumpSize> {
    const auto data = paks->getLump( d_paletteLumpPath );

    if ( !data.has_value() ) {
        throw std::runtime_error(
            std::format( "pak: palette entry {} not found in loaded paks", d_paletteLumpPath ) );
    }

    if ( data->size() != d_paletteLumpSize ) {
        throw std::runtime_error( std::format( "pak: palette entry {} has size {} bytes, expected {}",
                                               d_paletteLumpPath, data->size(), d_paletteLumpSize ) );
    }

    auto palette = std::array<std::byte, d_paletteLumpSize>{};

    std::memcpy( palette.data(), data->data(), palette.size() );

    return palette;
}

// Builds the mdl test scene: the fixed test entries loaded from the paks
// laid out in one row along +X with gaps, each normalized to ~unit scale,
// all animated by the mdl draw pass installed by KuakeClient.
auto mdlScene( const std::shared_ptr<tire::PakCollection>& paks ) -> std::shared_ptr<tire::Scene> {
    auto scene = std::make_shared<tire::Scene>();

    // Fixed test list for now: mdl entries pulled from the loaded paks.
    const auto mdlEntries = std::vector<std::string>{ "progs/wizard.mdl", "progs/soldier.mdl", "progs/knight.mdl" };

    // Quake palette from the loaded paks.
    const auto palette = loadPalette( paks );

    auto program = tire::Program{ tire::TextProgramSource( "mdl" ) };

    auto pipeline = std::make_unique<tire::PipelineMdl>();
    pipeline->buildPipeline( program );

    const auto skinLayout = pipeline->pipelineSescSetsLayout()[0];

    auto sg = std::make_shared<tire::StateGroup>( std::move( pipeline ) );

    constexpr float gap{ 0.25f };

    float xCursor{};

    std::vector<float> positions{};
    std::vector<float> scales{};
    std::vector<std::shared_ptr<tire::TransformGroup>> groups{};

    for ( const auto& entry : mdlEntries ) {
        auto data = paks->getLump( entry );

        if ( !data.has_value() ) {
            throw std::runtime_error( std::format( "mdl: entry {} not found in loaded paks", entry ) );
        }

        auto mdl = std::make_shared<tire::Mdl>( std::move( *data ) );

        auto drawable = std::make_shared<tire::MdlDrawable>( mdl, palette, skinLayout );

        const auto radius = mdl->header()._boundingRadius;

        // Normalize to ~unit size so the row matches the server world
        // scale: the default camera starts at the spawn eye (0, -0.08,
        // 0.34) with azimuth 90 and elevation 0, looking along the row.
        auto scale = 1.0f;

        if ( radius > 0.0f ) {
            scale = 1.0f / radius;
        }

        auto tg = std::make_shared<tire::TransformGroup>();
        tg->attach( drawable );

        positions.push_back( xCursor );
        xCursor += 1.0f * radius * scale + gap;

        scales.push_back( scale );
        groups.push_back( std::move( tg ) );

        tire::log::info( "mdl: loaded {}, bounding radius {}", entry, radius );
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
        { tire::algebra::vector3f{ -1.5f, 2.0f, 1.0f }, tire::algebra::vector3f{ 1.0f, 1.0f, 1.0f }, 3.0f, 16.0f },
        { tire::algebra::vector3f{ 3.0f, 2.0f, 0.0f }, tire::algebra::vector3f{ 1.0f, 1.0f, 1.0f }, 3.0f, 16.0f },
        { tire::algebra::vector3f{ 0.0f, 1.0f, 2.5f }, tire::algebra::vector3f{ 1.0f, 1.0f, 1.0f }, 3.0f, 16.0f },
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

// Builds the bsp test scene: maps/start.bsp loaded from the paks, rendered
// with the PipelineBsp base texture + lightmap atlas shader. The whole map is
// one BspDrawable leaf under a single transform scaling quake units to scene
// units. No omni lights are attached, lightmaps light the map. Returns the
// scene and the level locale so the client can drive the BSP draw pass.
auto bspScene( const std::shared_ptr<tire::PakCollection>& paks ) -> BspScene {
    auto scene = std::make_shared<tire::Scene>();

    // Quake palette from the loaded paks.
    const auto palette = loadPalette( paks );

    auto data = paks->getLump( sproto::d_defaultMap );

    if ( !data.has_value() ) {
        throw std::runtime_error( std::format( "bsp: entry {} not found in loaded paks", sproto::d_defaultMap ) );
    }

    auto bsp = std::make_shared<tire::Bsp>( std::move( *data ) );

    auto program = tire::Program{ tire::TextProgramSource( "bsp" ) };

    auto pipeline = std::make_unique<tire::PipelineBsp>();
    pipeline->buildPipeline( program );

    const auto setLayout = pipeline->pipelineSescSetsLayout()[0];

    auto sg = std::make_shared<tire::StateGroup>( std::move( pipeline ) );

    // Single base texture MVP: pick the first miptex with pixel data.
    const auto textures = bsp->textures();

    auto miptexIndex = size_t{};

    while ( ( miptexIndex < textures.size() ) && textures[miptexIndex]._pixels.empty() ) {
        ++miptexIndex;
    }

    if ( miptexIndex >= textures.size() ) {
        throw std::runtime_error( std::format( "bsp: no textured miptex found in {}", sproto::d_defaultMap ) );
    }

    // Texture names on disk are not guaranteed to be NUL terminated, bound
    // the name to the first NUL or the full 16 bytes for the log line.
    size_t nameLength{ 0 };
    while ( ( nameLength < textures[miptexIndex]._name.size() ) &&
            ( textures[miptexIndex]._name[nameLength] != '\0' ) ) {
        ++nameLength;
    }

    const auto textureName = std::string_view{ textures[miptexIndex]._name.data(), nameLength };

    tire::log::info( "bsp: base texture index {} \"{}\"", miptexIndex, textureName );

    // Quake units to scene units scale, mirrors updatescreen.cpp.
    constexpr auto d_worldScale = float{ 1.0f / 64.0f };

    auto drawable = std::make_shared<tire::BspDrawable>( bsp, miptexIndex, palette, setLayout );

    auto tg = std::make_shared<tire::TransformGroup>();
    tg->attach( drawable );
    tg->setMatrix( tire::algebra::translate( 0.0f, 0.0f, 0.0f ) *
                   tire::algebra::scale( d_worldScale, d_worldScale, d_worldScale ) );

    sg->attach( tg );

    auto locale = std::make_shared<tire::Locale>();
    locale->attachStateGroup( sg );

    scene->attachLocale( locale );

    return BspScene{ scene, locale };
}

}  // namespace tire
