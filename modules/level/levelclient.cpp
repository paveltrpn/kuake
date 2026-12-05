module;

#include <memory>
#include <span>

export module level : levelclient;

import program;
import pipeline;

import : level;

namespace tire {

export struct LevelClient final : Level {
    LevelClient() = delete;

    LevelClient( std::span<std::shared_ptr<Pak>> paks )
        : Level{ paks } {
        //
    }

    LevelClient( const LevelClient& other ) = delete;
    LevelClient( LevelClient&& other ) = delete;
    auto operator=( const LevelClient& other ) -> LevelClient& = delete;
    auto operator=( LevelClient&& other ) -> LevelClient& = delete;

    ~LevelClient() = default;

private:
    // Render data.
    std::unique_ptr<tire::PipelineMdl> _pipelineMdl{};
    std::unique_ptr<tire::PipelineBsp> _pipelineBsp{};
};

}  // namespace tire
