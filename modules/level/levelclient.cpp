module;

#include <memory>
#include <vector>

export module level : levelclient;

import program;
import pipeline;

import : level;

namespace tire {

export struct LevelClient final : Level {
    LevelClient() = delete;

    LevelClient( std::shared_ptr<tire::PakCollection> paks )
        : Level{ std::move( paks ) } {
        //
        {
            auto program = tire::Program{ tire::TextProgramSource( "mdl" ) };
            _pipelineMdl = std::make_unique<tire::PipelineMdl>();
            _pipelineMdl->buildPipeline( program );
        }

        {
            auto program = tire::Program{ tire::TextProgramSource( "bsp" ) };
            auto pipeline = std::make_unique<tire::PipelineBsp>();
            pipeline->buildPipeline( program );
        }
    }

    LevelClient( const LevelClient& other ) = delete;
    LevelClient( LevelClient&& other ) = delete;
    auto operator=( const LevelClient& other ) -> LevelClient& = delete;
    auto operator=( LevelClient&& other ) -> LevelClient& = delete;

    ~LevelClient() = default;

    auto loadLevel( std::string_view levelName ) -> void override {
        //
    }

    auto releaseLevel() -> void override {
        //
    }

    // Get current level graph root to traverse it. Consumed by render.
    [[nodiscard]]
    auto levelGraph() const -> std::shared_ptr<Locale> {
        //
        return _levelGraph;
    }

    auto attachTestModels() -> void {
        //
    }

private:
    // Build a level graph to render for. Level graph is a root locale with attached
    // state groups and child geometry (drawable) nodes - such as mdl`s, bsp
    // geometry and other.
    auto buildLevelGraph( const std::vector<std::byte> bspData ) -> void {
        //
    }

private:
    // Render data.
    std::unique_ptr<tire::PipelineMdl> _pipelineMdl{};
    std::unique_ptr<tire::PipelineBsp> _pipelineBsp{};

    // Graph.
    std::shared_ptr<Locale> _levelGraph{};
};

}  // namespace tire
