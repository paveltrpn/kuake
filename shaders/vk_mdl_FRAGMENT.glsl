#version 450 core

layout( location = 0 ) in vec2 vTexCoord;
layout( location = 1 ) in vec3 vLighting;

layout( set = 0, binding = 0 ) uniform sampler2D skinTexture;

layout( location = 0 ) out vec4 FragColor;

void main() {
    FragColor = vec4( texture( skinTexture, vTexCoord ).rgb * vLighting, 1.0 );
}
