#version 450 core

layout( location = 0 ) in vec3 inPosition;
layout( location = 1 ) in vec3 inNormal;
layout( location = 2 ) in vec2 inTexCoord;
layout( location = 3 ) in vec2 inLmTexCoord;
layout( location = 4 ) in uint inTexIndex;

layout( location = 0 ) out vec2 vTexCoord;
layout( location = 1 ) out vec2 vLmTexCoord;
layout( location = 2 ) out flat uint vTexIndex;

layout( push_constant ) uniform PushConstants {
    mat4 projection;
    mat4 view;
    mat4 model;
} pc;

void main() {
    gl_Position = pc.projection * pc.view * pc.model * vec4( inPosition, 1.0 );

    vTexCoord   = inTexCoord;
    vLmTexCoord = inLmTexCoord;
    vTexIndex   = inTexIndex;
}
