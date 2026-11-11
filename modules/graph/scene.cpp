module;

#include <memory>
#include <vector>
#include <algorithm>

#include <vulkan/vulkan.h>

export module graph : scene;

import : locale;
import : drawvisitor;
import : flycamera;
import : stategroup;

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

        auto dv = DrawVisitor{ cb, _camera->projectionMatrix(), _camera->viewMatrix() };

        for ( auto&& locale : _locales ) {
            locale->accept( dv );
        }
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

    std::shared_ptr<FlyCamera> _camera{ std::make_shared<FlyCamera>() };
};

}  // namespace tire
