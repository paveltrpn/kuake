module;

#include <memory>
#include <string>
#include <tuple>
#include <vector>

export module barewindow : testscene;

import config;
import log;
import program;
import pipeline;
import mesh;
import algebra;
import graph;

auto testScene() -> std::shared_ptr<tire::Scene> {
    auto scene = std::make_shared<tire::Scene>();

    auto program = tire::Program{ tire::TextProgramSource( "mesh" ) };

    auto pipeline = std::make_unique<tire::PipelineIndexedMesh>();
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

    auto locale = std::make_shared<tire::Locale>();
    locale->attachStateGroup( sg );

    scene->attachLocale( locale );

    return scene;
}
