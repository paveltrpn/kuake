#version 450 core

layout( set = 0, binding = 0 ) uniform sampler2D baseTexture;
layout( set = 0, binding = 1 ) uniform sampler2D lightmapTexture;

layout( location = 0 ) in vec2 vTexCoord;
layout( location = 1 ) in vec2 vLmTexCoord;

layout( location = 0 ) out vec4 FragColor;

void main() {
    // TODO: Remove, just for tests.
    vec4 brighter = vec4(2.4, 2.4, 2.4, 1.0);

    FragColor = texture( baseTexture, vTexCoord ) * texture( lightmapTexture, vLmTexCoord ) * brighter;
}
