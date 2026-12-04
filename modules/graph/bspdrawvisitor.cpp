module;

#include <vulkan/vulkan.h>

export module graph : bspdrawvisitor;

import algebra;
import pipeline;
import bsp;

import : bspdrawable;
import : visitor;
import : matrixstack;
import : light;
import : group;
import : stategroup;
import : transformgroup;

namespace tire {

// ============================================================================
// ============================ BspDrawVisitor ================================
// ============================================================================

// Traverses a scene graph and draws every BspDrawable leaf, mirroring the
// traversal behavior of graph's MdlDrawVisitor: binds the pipeline of each
// StateGroup and maintains the transform stack of TransformGroups. Pushes
// projection / view / model as three mat4 vertex-stage push constants and
// binds the per-drawable descriptor set 0 (base texture + lightmap atlas).
// The BSP shaders have no lights UBO, so no light list is needed here.
// graph::Visitor cannot gain apply( BspDrawable& ) without a graph -> level
// import cycle, so the acyclic visitor idiom is used: the Leaf overload
// downcasts and dispatches to the BspDrawable overload below.
export struct BspDrawVisitor final : public Visitor {
public:
    BspDrawVisitor( const VkCommandBuffer cb, const algebra::matrix4f& projection, const algebra::matrix4f& view )
        : _cb{ cb }
        , _projection{ projection }
        , _view{ view } {
        //
    }

    BspDrawVisitor( const BspDrawVisitor& other ) = delete;
    BspDrawVisitor( BspDrawVisitor&& other ) = delete;

    auto operator=( const BspDrawVisitor& other ) -> BspDrawVisitor& = delete;
    auto operator=( BspDrawVisitor&& other ) -> BspDrawVisitor& = delete;

    ~BspDrawVisitor() override = default;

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

    // Acyclic dispatch: only BspDrawable leaves are drawn.
    auto apply( Leaf& node ) -> void override {
        auto bspNode = dynamic_cast<BspDrawable*>( &node );

        if ( bspNode == nullptr ) {
            return;
        }

        apply( *bspNode );
    }

    // The actual draw command for this node type: descriptor set, push
    // constants and the whole map draw.
    auto apply( BspDrawable& node ) -> void {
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
