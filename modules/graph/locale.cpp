module;

#include <memory>

export module graph : locale;

import : node;
import : visitor;
import : stategroup;
import : transformgroup;
import algebra;

namespace tire {

// ============================================================================
// =================== Locale =================================================
// ============================================================================

export struct Locale final : public std::enable_shared_from_this<Locale> {
public:
    Locale()
        : _root{ std::make_shared<TransformGroup>() } {
        //
    }

    Locale( const Locale& other ) = delete;
    Locale( Locale&& other ) = delete;

    auto operator=( const Locale& other ) -> Locale& = delete;
    auto operator=( Locale&& other ) -> Locale& = delete;

    ~Locale() = default;

    auto accept( Visitor& visitor ) -> void {
        //
        visitor.apply( *( _root.get() ) );
    }

    auto origin() -> algebra::vector3f {
        //
        return _origin;
    }

    auto setOrigin( algebra::vector3f value ) -> void {
        //
        _origin = value;
        _root->setMatrix( algebra::translate( value ) );
    }

    auto attachStateGroup( std::shared_ptr<StateGroup> sg ) -> void {
        //
        _root->attach( std::move( sg ) );
    }

    auto detachStateGroup( const StateGroup* sg ) -> void {
        // /
        _root->detach( sg );
    }

private:
    algebra::vector3f _origin{};
    std::shared_ptr<TransformGroup> _root{};
};

}  // namespace tire
