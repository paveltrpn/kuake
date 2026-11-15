#version 450

layout( location = 0 ) in vec3 inPosition;
layout( location = 1 ) in vec3 inNormal;
layout( location = 2 ) in vec2 inTexCoord;

layout( location = 0 ) out vec3 worldPos;
layout( location = 1 ) out vec3 worldNrm;
layout( location = 2 ) out vec3 fragColor;

layout( push_constant ) uniform PushConstants {
    mat4 projection;
    mat4 view;
    mat4 model;
} pc;

vec3 color = vec3( 0.4, 0.9, 0.7 );

void main() {
    mat4 itModel    = transpose( inverse( pc.model ) );
    vec4 updatedNrm = itModel * vec4( inNormal, 0.0 );
    vec4 wp         = pc.model * vec4( inPosition, 1.0 );

    worldPos        = wp.xyz;
    worldNrm        = normalize( updatedNrm ).xyz;
    fragColor       = color;

    gl_Position     = pc.projection * pc.view * wp;
}
