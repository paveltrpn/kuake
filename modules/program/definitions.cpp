module;

#include <string>
#include <unordered_map>

#include <glslang/Include/glslang_c_interface.h>
#include <glslang/Public/resource_limits_c.h>

export module program : definitions;

namespace tire {

export enum class ShaderStageType {
    UNKNOWN,
    VERTEX,
    FRAGMENT,
    TESSELATION_EVAL,
    TESSELATION_CTRL,
    COMPUTE,
    GEOMETRY,
    RAYGEN,
    ANYHIT,
    CLOSESTHIT,
    MISS,
    INTERSECTION,
    CALLABLE,
    TASK,
    MESH,
    SUBPASSSHADING,
    CLUSTERCULLING,
};

export constexpr auto d_vertexStageSuffix = std::string{ "VERTEX" };
export constexpr auto d_tessctrlStageSuffix = std::string{ "TESSCTRL" };
export constexpr auto d_tessevalStageSuffix = std::string{ "TESSEVAL" };
export constexpr auto d_geometryStageSuffix = std::string{ "GEOMETRY" };
export constexpr auto d_fragmentStageSuffix = std::string{ "FRAGMENT" };
export constexpr auto d_computeStageSuffix = std::string{ "COMPUTE" };
export constexpr auto d_raygenStageSuffix = std::string{ "RAYGEN" };
export constexpr auto d_anyhitStageSuffix = std::string{ "ANYHIT" };
export constexpr auto d_closeshitStageSuffix = std::string{ "CLOSESTHIT" };
export constexpr auto d_missStageSuffix = std::string{ "MISS" };
export constexpr auto d_intersectionStageSuffix = std::string{ "INTERSECTION" };
export constexpr auto d_callableStageSuffix = std::string{ "CALLABLE" };
export constexpr auto d_taskStageSuffix = std::string{ "TASK" };
export constexpr auto d_meshStageSuffix = std::string{ "MESH" };
export constexpr auto d_subpassshadingStageSuffix = std::string{ "SUBPASSSHADING" };
export constexpr auto d_clustercullingStageSuffix = std::string{ "CLUSTERCULLING" };

export template <ShaderStageType Stage>
concept ShaderStage =
    ( Stage == ShaderStageType::VERTEX ) || ( Stage == ShaderStageType::FRAGMENT ) ||
    ( Stage == ShaderStageType::TESSELATION_EVAL ) || ( Stage == ShaderStageType::TESSELATION_CTRL ) ||
    ( Stage == ShaderStageType::GEOMETRY ) || ( Stage == ShaderStageType::COMPUTE ) ||
    ( Stage == ShaderStageType::RAYGEN ) || ( Stage == ShaderStageType::ANYHIT ) ||
    ( Stage == ShaderStageType::CLOSESTHIT ) || ( Stage == ShaderStageType::MISS ) ||
    ( Stage == ShaderStageType::INTERSECTION ) || ( Stage == ShaderStageType::CALLABLE ) ||
    ( Stage == ShaderStageType::TASK ) || ( Stage == ShaderStageType::MESH ) ||
    ( Stage == ShaderStageType::SUBPASSSHADING ) || ( Stage == ShaderStageType::CLUSTERCULLING );

const std::unordered_map<ShaderStageType, std::string> StageTypeToSuffixMap = {
    { ShaderStageType::VERTEX, d_vertexStageSuffix },
    { ShaderStageType::FRAGMENT, d_fragmentStageSuffix },
    { ShaderStageType::TESSELATION_EVAL, d_tessevalStageSuffix },
    { ShaderStageType::TESSELATION_CTRL, d_tessctrlStageSuffix },
    { ShaderStageType::GEOMETRY, d_geometryStageSuffix },
    { ShaderStageType::COMPUTE, d_computeStageSuffix },
    { ShaderStageType::RAYGEN, d_raygenStageSuffix },
    { ShaderStageType::ANYHIT, d_anyhitStageSuffix },
    { ShaderStageType::CLOSESTHIT, d_closeshitStageSuffix },
    { ShaderStageType::MISS, d_missStageSuffix },
    { ShaderStageType::INTERSECTION, d_intersectionStageSuffix },
    { ShaderStageType::CALLABLE, d_callableStageSuffix },
    { ShaderStageType::TASK, d_taskStageSuffix },
    { ShaderStageType::MESH, d_meshStageSuffix },
    { ShaderStageType::SUBPASSSHADING, d_subpassshadingStageSuffix },
    { ShaderStageType::CLUSTERCULLING, d_clustercullingStageSuffix },
};

const std::unordered_map<ShaderStageType, glslang_stage_t> GLSLANGStageToStageTypeMap = {
    { ShaderStageType::VERTEX, GLSLANG_STAGE_VERTEX },
    { ShaderStageType::FRAGMENT, GLSLANG_STAGE_FRAGMENT },
    { ShaderStageType::TESSELATION_EVAL, GLSLANG_STAGE_TESSEVALUATION },
    { ShaderStageType::TESSELATION_CTRL, GLSLANG_STAGE_TESSCONTROL },
    { ShaderStageType::GEOMETRY, GLSLANG_STAGE_GEOMETRY },
    { ShaderStageType::COMPUTE, GLSLANG_STAGE_COMPUTE },
    { ShaderStageType::RAYGEN, GLSLANG_STAGE_RAYGEN },
    { ShaderStageType::ANYHIT, GLSLANG_STAGE_ANYHIT },
    { ShaderStageType::CLOSESTHIT, GLSLANG_STAGE_CLOSESTHIT },
    { ShaderStageType::MISS, GLSLANG_STAGE_MISS },
    { ShaderStageType::INTERSECTION, GLSLANG_STAGE_INTERSECT },
    { ShaderStageType::CALLABLE, GLSLANG_STAGE_CALLABLE },
    { ShaderStageType::TASK, GLSLANG_STAGE_TASK },
    { ShaderStageType::MESH, GLSLANG_STAGE_MESH },
};

const std::unordered_map<std::string, ShaderStageType> SuffixToStageTypeMap = {
    { d_vertexStageSuffix, ShaderStageType::VERTEX },
    { d_fragmentStageSuffix, ShaderStageType::FRAGMENT },
    { d_tessevalStageSuffix, ShaderStageType::TESSELATION_EVAL },
    { d_tessctrlStageSuffix, ShaderStageType::TESSELATION_CTRL },
    { d_geometryStageSuffix, ShaderStageType::GEOMETRY },
    { d_computeStageSuffix, ShaderStageType::COMPUTE },
    { d_raygenStageSuffix, ShaderStageType::RAYGEN },
    { d_anyhitStageSuffix, ShaderStageType::ANYHIT },
    { d_closeshitStageSuffix, ShaderStageType::CLOSESTHIT },
    { d_missStageSuffix, ShaderStageType::MISS },
    { d_intersectionStageSuffix, ShaderStageType::INTERSECTION },
    { d_callableStageSuffix, ShaderStageType::CALLABLE },
    { d_taskStageSuffix, ShaderStageType::TASK },
    { d_meshStageSuffix, ShaderStageType::MESH },
    { d_subpassshadingStageSuffix, ShaderStageType::SUBPASSSHADING },
    { d_clustercullingStageSuffix, ShaderStageType::CLUSTERCULLING },
};

}  // namespace tire