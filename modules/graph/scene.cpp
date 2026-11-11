module;

#include <memory>
#include <vector>
#include <algorithm>

#include <vulkan/vulkan.h>

export module graph : scene;

import context;
import pipeline;
import algebra;

import : locale;
import : visitor;
import : stategroup;
import : transformgroup;
import : drawable;
import : matrixstack;

namespace tire {

// ============================================================================
// =================== DrawVisitor ============================================
// ============================================================================

struct DrawVisitor final : public Visitor {
public:
    explicit DrawVisitor( const VkCommandBuffer cb )
        : _cb{ cb } {
        const auto [width, height] = Context::instance().currentExtent();

        const auto aspect = static_cast<float>( width ) / static_cast<float>( height );

        _projection = algebra::perspective<float>( 40.0f, aspect, 0.1f, 100.0f );
        _view = algebra::translate( 0.0f, 0.0f, -4.0f );
    }

    DrawVisitor( const DrawVisitor& other ) = delete;
    DrawVisitor( DrawVisitor&& other ) = delete;

    auto operator=( const DrawVisitor& other ) -> DrawVisitor& = delete;
    auto operator=( DrawVisitor&& other ) -> DrawVisitor& = delete;

    ~DrawVisitor() override = default;

    auto apply( Group& node ) -> void override {
        //
        node.traverse( *this );
    }

    auto apply( StateGroup& node ) -> void override {
        _pipeline = node.pipeline();

        vkCmdBindPipeline( _cb, VK_PIPELINE_BIND_POINT_GRAPHICS, _pipeline->pipeline() );

        node.traverse( *this );
    }

    auto apply( TransformGroup& node ) -> void override {
        _stack.push( node.matrix() );

        node.traverse( *this );

        _stack.pop();
    }

    auto apply( Drawable& node ) -> void override {
        const auto modelview = _view * _stack.top();

        vkCmdPushConstants( _cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof( algebra::matrix4f ),
                            &_projection );

        vkCmdPushConstants( _cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT, sizeof( algebra::matrix4f ),
                            sizeof( algebra::matrix4f ), &modelview );

        node.draw( _cb );
    }

private:
    VkCommandBuffer _cb{};

    algebra::matrix4f _projection{};
    algebra::matrix4f _view{};

    MatrixStack _stack{};

    Pipeline* _pipeline{};
};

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

    auto walk( const VkCommandBuffer cb ) -> void {
        auto dv = DrawVisitor{ cb };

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
};

}  // namespace tire
