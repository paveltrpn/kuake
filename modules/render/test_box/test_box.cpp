#include <memory>

#include <vulkan/vulkan.h>
#include "vulkan/vulkan_core.h"
#include <vulkan/vk_enum_string_helper.h>

#include "vma/vk_mem_alloc.h"

#include "test_box.h"

#include "context/context.h"

#include "algebra/vector3.h"
#include "algebra/matrix4.h"

import program;
import pipeline;

namespace tire {

TestBox::TestBox() {
    //
    pipeline_ = std::make_unique<PiplineTestBox>();

    auto testBoxProgram = Program{ TextProgramSource( "testbox" ) };
    pipeline_->buildPipeline( testBoxProgram );
}

auto TestBox::draw( const VkCommandBuffer cb, float duration ) -> void {
    // =================================
    auto offset = algebra::translate( position_ );

    const auto [width, height] = Context::instance().currentExtent();
    const auto proj =
        algebra::perspective<float>( 40.0f, static_cast<float>( width ) / static_cast<float>( height ), 0.1f, 100.0f );
    const auto viewMatrix = proj * offset;
    angle_ += duration * 25.0f;
    algebra::vector3f ax{ 0.0f, 1.0f, 1.0f };
    ax.normalizeSelf();
    const auto modelMatrix = algebra::rotate( ax, angle_ );
    // =================================

    vkCmdBindPipeline( cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_->pipeline() );

    vkCmdPushConstants( cb, pipeline_->layout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof( algebra::matrix4f ),
                        &viewMatrix );

    vkCmdPushConstants( cb, pipeline_->layout(), VK_SHADER_STAGE_VERTEX_BIT, sizeof( algebra::matrix4f ),
                        sizeof( algebra::matrix4f ), &modelMatrix );

    vkCmdDraw( cb, 36, 3, 0, 0 );
}

auto TestBox::setPosition( float x, float y, float z ) -> void {
    //
    position_ = algebra::vector3f{ x, y, z };
}

auto TestBox::setPosition( algebra::vector3f p ) -> void {
    //
    position_ = p;
}

auto clean() -> void {
    //
};

}  // namespace tire
