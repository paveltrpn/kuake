module;

#include <memory>

export module graph : stategroup;

import : group;

import pipeline;

namespace tire {

// ============================================================================
// =================== StateGroup =============================================
// ============================================================================

export struct StateGroup final : public Group {
public:
    StateGroup( std::shared_ptr<Pipeline> pipeline )
        : _pipeline{ std::move( pipeline ) } {
        //
    }

    StateGroup( const StateGroup& other ) = delete;
    StateGroup( StateGroup&& other ) = delete;

    auto operator=( const StateGroup& other ) -> StateGroup& = delete;
    auto operator=( StateGroup&& other ) -> StateGroup& = delete;

    ~StateGroup() override = default;

    auto accept( Visitor& visitor ) -> void override {
        //
        visitor.apply( *this );
    }

    auto pipeline() const -> Pipeline* {
        //
        return _pipeline.get();
    }

private:
    std::shared_ptr<Pipeline> _pipeline{};
};

}  // namespace tire
