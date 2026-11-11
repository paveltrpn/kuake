module;

#include <memory>

#include <vulkan/vulkan.h>
#include "vulkan/vulkan_core.h"
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

#include "context/context.h"

#include "algebra/vector3.h"
#include "algebra/matrix4.h"

export module render : testbox;

import program;
import pipeline;

namespace tire {

// ============================================================================
// =================== TestBox ================================================
// ============================================================================

export struct TestBox final {
    TestBox();

    auto draw( const VkCommandBuffer cb, float duration ) -> void;

    auto setPosition( float x, float y, float z ) -> void;
    auto setPosition( algebra::vector3f p ) -> void;

    auto clean() -> void;

private:
    std::unique_ptr<Pipeline> _pipeline{};

    algebra::vector3f _position{ 0.0, 0.0, 0.0 };

    float _angle{};
};

TestBox::TestBox() {
    //
    _pipeline = std::make_unique<PiplineTestBox>();

    auto testBoxProgram = Program{ TextProgramSource( "testbox" ) };
    _pipeline->buildPipeline( testBoxProgram );
}

auto TestBox::draw( const VkCommandBuffer cb, float duration ) -> void {
    // =================================
    auto offset = algebra::translate( _position );

    const auto [width, height] = Context::instance().currentExtent();
    const auto proj =
        algebra::perspective<float>( 40.0f, static_cast<float>( width ) / static_cast<float>( height ), 0.1f, 100.0f );
    const auto viewMatrix = proj * offset;
    _angle += duration * 25.0f;
    algebra::vector3f ax{ 0.0f, 1.0f, 1.0f };
    ax.normalizeSelf();
    const auto modelMatrix = algebra::rotate( ax, _angle );
    // =================================

    vkCmdBindPipeline( cb, VK_PIPELINE_BIND_POINT_GRAPHICS, _pipeline->pipeline() );

    vkCmdPushConstants( cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof( algebra::matrix4f ),
                        &viewMatrix );

    vkCmdPushConstants( cb, _pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT, sizeof( algebra::matrix4f ),
                        sizeof( algebra::matrix4f ), &modelMatrix );

    vkCmdDraw( cb, 36, 3, 0, 0 );
}

auto TestBox::setPosition( float x, float y, float z ) -> void {
    //
    _position = algebra::vector3f{ x, y, z };
}

auto TestBox::setPosition( algebra::vector3f p ) -> void {
    //
    _position = p;
}

auto TestBox::clean() -> void {
    //
}

}  // namespace tire
