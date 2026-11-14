module;

#include <vulkan/vulkan.h>

export module mdl : mdldrawvisitor;

import graph;
import algebra;
import pipeline;

import : mdldrawable;

namespace tire {

// ============================================================================
// ============================= MdlDrawVisitor ===============================
// ============================================================================

// Traverses a scene graph and draws every MdlDrawable leaf, mirroring the
// traversal behavior of graph's internal DrawVisitor: binds the pipeline of
// each StateGroup and maintains the transform stack of TransformGroups.
// graph::Visitor cannot gain apply( MdlDrawable& ) without a graph -> mdl
// import cycle, so the acyclic visitor idiom is used: the Leaf overload
// downcasts and dispatches to the MdlDrawable overload below.
export struct MdlDrawVisitor final : public Visitor {
public:
    explicit MdlDrawVisitor( const VkCommandBuffer cb, const float dt, const algebra::matrix4f& projection,
                             const algebra::matrix4f& view )
        : _cb{ cb }
        , _dt{ dt }
        , _projection{ projection }
        , _view{ view } {
        //
    }

    MdlDrawVisitor( const MdlDrawVisitor& other ) = delete;
    MdlDrawVisitor( MdlDrawVisitor&& other ) = delete;

    auto operator=( const MdlDrawVisitor& other ) -> MdlDrawVisitor& = delete;
    auto operator=( MdlDrawVisitor&& other ) -> MdlDrawVisitor& = delete;

    ~MdlDrawVisitor() override = default;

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

    // Acyclic dispatch: only MdlDrawable leaves are drawn.
    auto apply( Leaf& node ) -> void override {
        auto mdlNode = dynamic_cast<MdlDrawable*>( &node );

        if ( mdlNode == nullptr ) {
            return;
        }

        apply( *mdlNode );
    }

    // The actual draw command for this node type: descriptor set, push
    // constants + dt-driven draw.
    auto apply( MdlDrawable& node ) -> void {
        const auto modelview = _view * _stack.top();

        auto descriptorSet = node.descriptorSet();

        vkCmdBindDescriptorSets( _cb, VK_PIPELINE_BIND_POINT_GRAPHICS, _pipeline->layout(), 0, 1, &descriptorSet, 0,
                                 nullptr );

        vkCmdPushConstants( _cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof( algebra::matrix4f ),
                            &_projection );

        vkCmdPushConstants( _cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT, sizeof( algebra::matrix4f ),
                            sizeof( algebra::matrix4f ), &modelview );

        node.draw( _cb, _dt );
    }

private:
    VkCommandBuffer _cb{};

    float _dt{};

    algebra::matrix4f _projection{};
    algebra::matrix4f _view{};

    MatrixStack _stack{};

    Pipeline* _pipeline{};
};

}  // namespace tire
