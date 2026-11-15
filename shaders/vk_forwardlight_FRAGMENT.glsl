#version 450

const int MAX_LIGHTS = 16;

layout( std140, binding = 0 ) uniform LightsUBO {
    vec4 lightsPosRadius[MAX_LIGHTS];
    vec4 lightsColorIntensity[MAX_LIGHTS];
    int lightsCount;
};

layout( location = 0 ) in vec3 worldPos;
layout( location = 1 ) in vec3 worldNrm;
layout( location = 2 ) in vec3 fragColor;

layout( location = 0 ) out vec4 outColor;

void main() {
    float ambient = 0.08;
    vec3 n        = normalize( worldNrm );
    vec3 sum      = vec3( 0.0, 0.0, 0.0 );

    for ( int i = 0; i < lightsCount; ++i ) {
        vec3 L  = lightsPosRadius[i].xyz - worldPos;
        float d = length( L );

        float att = clamp( 1.0 - d / lightsPosRadius[i].w, 0.0, 1.0 );
        att      *= att;

        float diffuse = max( dot( n, normalize( L ) ), 0.0 );

        sum += lightsColorIntensity[i].xyz * lightsColorIntensity[i].w * att * diffuse;
    }

    outColor = vec4( fragColor * ( ambient + sum ), 1.0 );
}
