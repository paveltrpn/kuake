module;

#include <memory>
#include <vector>
#include <algorithm>
#include <functional>

#include <vulkan/vulkan.h>

export module graph : scene;

import : locale;
import : drawvisitor;
import : flycamera;
import : stategroup;
import : visitor;
import : light;
import : lightvisitor;

import context;

namespace tire {

// ============================================================================
// =================== Scene ==================================================
// ============================================================================

export struct Scene final {
public:
    Scene() = default;

    Scene( const Scene& other ) = delete;
    Scene( Scene&& other ) = delete;

    auto operator=( const Scene& other ) -> Scene& = delete;
    auto operator=( Scene&& other ) -> Scene& = delete;

    ~Scene() = default;

    [[nodiscard]] auto camera() const -> std::shared_ptr<FlyCamera> {
        //
        return _camera;
    }

    auto walk( const VkCommandBuffer cb, float dt ) -> void {
        const auto [width, height] = Context::instance().currentExtent();

        if ( height > 0 ) {
            _camera->setAspect( static_cast<float>( width ) / static_cast<float>( height ) );
        }

        _camera->traverse( dt );

        // kogl Scene parity: collect the omni lights per frame before drawing.
        auto collector = LightCollectorVisitor{};

        for ( auto&& locale : _locales ) {
            locale->accept( collector );
        }

        _omniLights = collector.omniLights();

        auto dv = DrawVisitor{ cb, _camera->projectionMatrix(), _camera->viewMatrix(), collector.omniLights() };

        for ( auto&& locale : _locales ) {
            locale->accept( dv );
        }

        if ( _postDraw ) {
            _postDraw( cb, dt );
        }
    }

    // Omni lights collected by the most recent walk() - consumed by external
    // draw passes (e.g. the mdl pass) that need the same lights as the
    // internal DrawVisitor pass.
    [[nodiscard]] auto omniLights() const -> std::vector<OmniLightData> {
        //
        return _omniLights;
    }

    // Applies an external visitor to every locale. Injects extra draw passes
    // (e.g. the mdl pass) from outside the graph module without a graph ->
    // mdl module dependency.
    auto visit( Visitor& visitor ) -> void {
        for ( auto&& locale : _locales ) {
            locale->accept( visitor );
        }
    }

    // Optional callback invoked at the end of walk() with the command buffer
    // and frame dt, after the internal DrawVisitor pass.
    auto setPostDrawCallback( std::function<void( const VkCommandBuffer, float )> callback ) -> void {
        //
        _postDraw = std::move( callback );
    }

    auto attachLocale( std::shared_ptr<Locale> child ) -> void {
        //
        _locales.push_back( std::move( child ) );
    }

    auto detachLocale( const Locale* child ) -> void {
        auto r = std::remove_if( _locales.begin(), _locales.end(), [child]( const auto& item ) -> bool {
            //
            return item.get() == child;
        } );

        _locales.erase( r, _locales.end() );
    }

private:
    std::vector<std::shared_ptr<Locale>> _locales{};

    std::vector<OmniLightData> _omniLights{};

    std::shared_ptr<FlyCamera> _camera{ std::make_shared<FlyCamera>() };

    std::function<void( const VkCommandBuffer, float )> _postDraw{};
};

}  // namespace tire
