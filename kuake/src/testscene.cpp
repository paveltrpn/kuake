module;

#include <print>
#include <memory>
#include <string>
#include <tuple>
#include <vector>
#include <array>
#include <cstddef>
#include <cstring>
#include <format>
#include <stdexcept>

export module barewindow : testscene;

import log;
import program;
import pipeline;
import algebra;
import graph;
import pak;
import mdl;

// Builds the mdl test scene: the fixed test entries loaded from the paks
// laid out in one row along +X with gaps, each normalized to ~unit scale,
// all animated by the mdl draw pass installed by BareWindow.
auto mdlScene( const std::shared_ptr<tire::PakCollection>& paks ) -> std::shared_ptr<tire::Scene> {
    auto scene = std::make_shared<tire::Scene>();

    // Fixed test list for now: mdl entries pulled from the loaded paks.
    const auto mdlEntries = std::vector<std::string>{ "progs/wizard.mdl", "progs/soldier.mdl" };

    // Quake palette from the loaded paks.
    const std::string_view palettePath{ "gfx/palette.lmp" };

    const auto paletteData{ paks->get( palettePath ) };

    if ( !paletteData.has_value() ) {
        throw std::runtime_error(
            std::format( "mdl: palette entry {} not found in {}", palettePath, paks->path().string() ) );
    }

    constexpr size_t paletteSize{ 768 };

    if ( paletteData->size() != paletteSize ) {
        throw std::runtime_error( std::format( "mdl: palette entry {} has size {} bytes, expected {}", palettePath,
                                               paletteData->size(), paletteSize ) );
    }

    auto palette = std::array<std::byte, paletteSize>{};

    std::memcpy( palette.data(), paletteData->data(), palette.size() );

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

    for ( const auto& entry : mdlEntries ) {
        std::println( " ============== {}", entry );

        auto data = paks->get( entry );

        if ( !data.has_value() ) {
            throw std::runtime_error( std::format( "mdl: entry {} not found in {}", entry, paks->path().string() ) );
        }

        auto mdl = std::make_shared<tire::Mdl>( std::move( *data ) );

        auto drawable = std::make_shared<tire::MdlDrawable>( mdl, palette, skinLayout );

        const auto radius = mdl->header()._boundingRadius;

        // Normalize to ~unit size so the default camera at (0, 0, 4) sees
        // the whole row.
        auto scale = 1.0f;

        if ( radius > 0.0f ) {
            scale = 1.0f / radius;
        }

        auto tg = std::make_shared<tire::TransformGroup>();
        tg->attach( drawable );

        positions.push_back( xCursor );
        xCursor += 2.0f * radius * scale + gap;

        scales.push_back( scale );
        groups.push_back( std::move( tg ) );

        tire::log::info()( "mdl: loaded {}, bounding radius {}", entry, radius );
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
