#version 450 core

layout (location = 0) in vec3 pos;
layout (location = 1) in vec2 txc;
layout (location = 2) in vec4 clr;

layout( location = 0 ) out vec2 TexCoord;
layout( location = 1 ) out vec4 Color;

// All four view components drive the ortho box left, right, top, bottom.
layout( push_constant ) uniform PushConstants {
    vec4 view;
    ivec4 textureFlag;
} constants;

void main() {
    float left     = -constants.view.x;
    float right    =  constants.view.y;
    float top      =  constants.view.z;
    float bottom   = -constants.view.w;

    float Znear    = -1;
    float Zfar     =  1;

    mat4 orthomatrix;
   
    orthomatrix[0][0] = 2.0/(right-left);
    orthomatrix[1][0] = 0;
    orthomatrix[2][0] = 0;
    orthomatrix[3][0] = -(right+left)/(right-left);

    orthomatrix[0][1] = 0;
    orthomatrix[1][1] = 2.0/(top-bottom);
    orthomatrix[2][1] = 0;
    orthomatrix[3][1] = -(top+bottom)/(top-bottom);

    orthomatrix[0][2] = 0;
    orthomatrix[1][2] = 0;
    orthomatrix[2][2] = 2.0/(Zfar-Znear);
    orthomatrix[3][2] = -(Zfar+Znear)/(Zfar-Znear);

    orthomatrix[0][3] = 0;
    orthomatrix[1][3] = 0;
    orthomatrix[2][3] = 0;
    orthomatrix[3][3] = 1;
   
    gl_Position = orthomatrix*vec4(pos, 1.0);
    TexCoord = txc;
    Color = clr;
    // Color = vec4(1.0, 0.0 ,0.0 , 0.5);
}
