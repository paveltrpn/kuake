module;

#include <vector>

#include <vulkan/vulkan.h>

export module graph : mdldrawvisitor;

import algebra;
import pipeline;

import : mdldrawable;
import : visitor;
import : lightvisitor;
import : light;
import : matrixstack;
import : group;
import : stategroup;
import : transformgroup;
import : entity;

namespace tire {

// ============================================================================
// ============================= MdlDrawVisitor ===============================
// ============================================================================

export struct MdlDrawVisitor final : public Visitor {
public:
    explicit MdlDrawVisitor( const VkCommandBuffer cb, const float dt, const algebra::matrix4f& projection,
                             const algebra::matrix4f& view, std::vector<OmniLightData> lights = {} )
        : _cb{ cb }
        , _dt{ dt }
        , _projection{ projection }
        , _view{ view }
        , _lights{ std::move( lights ) } {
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

        node.draw( _cb, _dt );
    }

private:
    // Uploads the collected omni lights into the pipeline-owned lights UBO and
    // binds it as set 1 (set 0 is the per-drawable skin texture set). Same
    // memcmp-guarded write-once behavior as the graph DrawVisitor.
    auto bindLightsUniforms() -> void {
        const auto descSet = _pipeline->lightsDescriptorSet();

        if ( descSet == VK_NULL_HANDLE ) {
            return;
        }

        const auto packed = packOmniLights( _lights );

        _pipeline->updateLights( packed.data(), packed.size() );

        vkCmdBindDescriptorSets( _cb, VK_PIPELINE_BIND_POINT_GRAPHICS, _pipeline->layout(), 1, 1, &descSet, 0,
                                 nullptr );
    }

private:
    VkCommandBuffer _cb{};

    float _dt{};

    algebra::matrix4f _projection{};
    algebra::matrix4f _view{};

    std::vector<OmniLightData> _lights{};

    MatrixStack _stack{};

    Pipeline* _pipeline{};
};

}  // namespace tire
