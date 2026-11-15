module;

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <print>
#include <vector>

#include <vulkan/vulkan.h>

export module graph : drawvisitor;

import pipeline;
import algebra;

import : visitor;
import : matrixstack;
import : drawable;
import : light;
import : transformgroup;
import : stategroup;

namespace tire {

export struct Node;
export struct Group;
export struct StateGroup;
export struct TransformGroup;
export struct Switch;
export struct Leaf;
export struct Drawable;

// Lights UBO byte layout (std140): vec4 posRadius[maxOmniLights] @ 0, vec4
// colorIntensity[maxOmniLights] @ 256, int lightsCount @ 512, padded to 528
// bytes (block alignment 16). Must match the PipelineForwardLight buffer.
constexpr size_t lightsPosRadiusBytes{ maxOmniLights * sizeof( float ) * 4 };

constexpr size_t lightsCountOffset{ lightsPosRadiusBytes * 2 };

constexpr size_t lightsUboBytes{ lightsCountOffset + sizeof( float ) * 4 };

// ============================================================================
// =================== DrawVisitor ============================================
// ============================================================================

struct DrawVisitor final : public Visitor {
public:
    explicit DrawVisitor( const VkCommandBuffer cb, const algebra::matrix4f& projection,
                          const algebra::matrix4f& view, std::vector<OmniLightData> lights = {} )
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
    // Packs the collected omni lights into the pipeline-owned lights UBO byte
    // layout (per light: vec4 pos.xyz + radius, vec4 color.xyz + intensity;
    // int lightsCount after the 32 slots; unused slots zero-filled) and binds
    // the lights descriptor set when the active pipeline owns one. Lights are
    // static per run, so the memcmp guard in updateLights writes exactly once
    // on the first frame before the first submit - safe with frames in flight.
    auto bindLightsUniforms() -> void {
        const auto descSet = _pipeline->lightsDescriptorSet();

        if ( descSet == VK_NULL_HANDLE ) {
            return;
        }

        auto count = _lights.size();

        if ( count > maxOmniLights ) {
            std::println( "[warning] DrawVisitor: {} omni lights collected, clamped to {}", count, maxOmniLights );

            count = maxOmniLights;
        }

        auto packed = std::array<std::byte, lightsUboBytes>{};

        for ( size_t i{ 0 }; i < count; ++i ) {
            const auto& light = _lights[i];

            const auto posRadius = std::array<float, 4>{ light._position.x(), light._position.y(),
                                                         light._position.z(), light._radius };

            const auto colorIntensity = std::array<float, 4>{ light._color.x(), light._color.y(), light._color.z(),
                                                              light._intensity };

            std::memcpy( packed.data() + i * sizeof( float ) * 4, posRadius.data(), sizeof( float ) * 4 );

            std::memcpy( packed.data() + lightsPosRadiusBytes + i * sizeof( float ) * 4, colorIntensity.data(),
                         sizeof( float ) * 4 );
        }

        const auto lightsCount = static_cast<int32_t>( count );

        std::memcpy( packed.data() + lightsCountOffset, &lightsCount, sizeof( int32_t ) );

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
