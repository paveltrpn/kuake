#version 450 core

layout( location = 0 ) in vec2 TexCoord;
layout( location = 1 ) in vec4 Color;

layout( location = 0 ) out vec4 FragColor;

layout(set = 0, binding = 0) uniform sampler2D fontTexture;

// All four view components drive the ortho box left, right, top, bottom.
layout( push_constant ) uniform PushConstants {
    vec4 view;
    ivec4 textureFlag;
} constants;

void main() {
    vec4 c;

    if (constants.textureFlag.x == 1) {
        c = texture(fontTexture, TexCoord) * Color;
    } else {
        c =  Color;
    }
    FragColor = c;
}
