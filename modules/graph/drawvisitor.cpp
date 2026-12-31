module;

#include <vector>

#include <vulkan/vulkan.h>

export module graph : drawvisitor;

import pipeline;
import algebra;

import : visitor;
import : matrixstack;
import : drawable;
import : light;
import : lightvisitor;
import : transformgroup;
import : stategroup;
import : entity;

namespace tire {

export struct Node;
export struct Group;
export struct StateGroup;
export struct TransformGroup;
export struct Switch;
export struct Leaf;
export struct Drawable;

// ============================================================================
// =================== DrawVisitor ============================================
// ============================================================================

struct DrawVisitor final : public Visitor {
public:
    explicit DrawVisitor( const VkCommandBuffer cb, const algebra::matrix4f& projection, const algebra::matrix4f& view,
                          std::vector<OmniLightData> lights = {} )
        : _cb{ cb }
        , _projection{ projection }
        , _view{ view }
        , _lights{ std::move( lights ) } {
        //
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

        bindLightsUniforms();

        node.traverse( *this );
    }

    auto apply( TransformGroup& node ) -> void override {
        _stack.push( node.matrix() );

        node.traverse( *this );

        _stack.pop();
    }

    auto apply( Entity& node ) -> void override {
        _stack.push( node.matrix() );

        node.traverse( *this );

        _stack.pop();
    }

    auto apply( Drawable& node ) -> void override {
        const auto model = _stack.top();

        vkCmdPushConstants( _cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof( algebra::matrix4f ),
                            &_projection );

        vkCmdPushConstants( _cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT, sizeof( algebra::matrix4f ),
                            sizeof( algebra::matrix4f ), &_view );

        vkCmdPushConstants( _cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT, sizeof( algebra::matrix4f ) * 2,
                            sizeof( algebra::matrix4f ), &model );

        node.draw( _cb );
    }

private:
    // Uploads the collected omni lights into the pipeline-owned lights UBO and
    // binds the lights descriptor set when the active pipeline owns one. Lights
    // are static per run, so the memcmp guard in updateLights writes exactly
    // once on the first frame before the first submit - safe with frames in
    // flight.
    auto bindLightsUniforms() -> void {
        const auto descSet = _pipeline->lightsDescriptorSet();

        if ( descSet == VK_NULL_HANDLE ) {
            return;
        }

        const auto packed = packOmniLights( _lights );

        _pipeline->updateLights( packed.data(), packed.size() );

        vkCmdBindDescriptorSets( _cb, VK_PIPELINE_BIND_POINT_GRAPHICS, _pipeline->layout(), 0, 1, &descSet, 0,
                                 nullptr );
    }

private:
    VkCommandBuffer _cb{};

    algebra::matrix4f _projection{};
    algebra::matrix4f _view{};

    std::vector<OmniLightData> _lights{};

    MatrixStack _stack{};

    Pipeline* _pipeline{};
};

}  // namespace tire
