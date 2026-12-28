module;

#include <vulkan/vulkan.h>

export module graph : brushdrawvisitor;

import algebra;
import pipeline;
import models;

import : brushdrawable;
import : visitor;
import : matrixstack;
import : light;
import : group;
import : stategroup;
import : transformgroup;

namespace tire {

// ============================================================================
// ============================ BrushDrawVisitor ==============================
// ============================================================================

export struct BrushDrawVisitor final : public Visitor {
public:
    BrushDrawVisitor( const VkCommandBuffer cb, const algebra::matrix4f& projection, const algebra::matrix4f& view )
        : _cb{ cb }
        , _projection{ projection }
        , _view{ view } {
        //
    }

    BrushDrawVisitor( const BrushDrawVisitor& other ) = delete;
    BrushDrawVisitor( BrushDrawVisitor&& other ) = delete;

    auto operator=( const BrushDrawVisitor& other ) -> BrushDrawVisitor& = delete;
    auto operator=( BrushDrawVisitor&& other ) -> BrushDrawVisitor& = delete;

    ~BrushDrawVisitor() override = default;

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

    // Acyclic dispatch: only BrushDrawable leaves are drawn.
    auto apply( Leaf& node ) -> void override {
        auto brushNode = dynamic_cast<BrushDrawable*>( &node );

        if ( brushNode == nullptr ) {
            return;
        }

        apply( *brushNode );
    }

    // The actual draw command for this node type: descriptor set, push
    // constants and the whole map draw.
    auto apply( BrushDrawable& node ) -> void {
        const auto model = _stack.top();

        auto descriptorSet = node.descriptorSet();

        vkCmdBindDescriptorSets( _cb, VK_PIPELINE_BIND_POINT_GRAPHICS, _pipeline->layout(), 0, 1, &descriptorSet, 0,
                                 nullptr );

        vkCmdPushConstants( _cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof( algebra::matrix4f ),
                            &_projection );

        vkCmdPushConstants( _cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT, sizeof( algebra::matrix4f ),
                            sizeof( algebra::matrix4f ), &_view );

        vkCmdPushConstants( _cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT, sizeof( algebra::matrix4f ) * 2,
                            sizeof( algebra::matrix4f ), &model );

        node.draw( _cb );
    }

private:
    VkCommandBuffer _cb{};

    algebra::matrix4f _projection{};
    algebra::matrix4f _view{};

    MatrixStack _stack{};

    Pipeline* _pipeline{};
};

}  // namespace tire
