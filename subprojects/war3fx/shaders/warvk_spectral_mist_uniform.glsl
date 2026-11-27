struct MediumVolume { vec4 centerSigma, radiiShape, rotationFeather; };
layout(std140,row_major,binding=3) uniform Mist {
    mat4 lightView[4];
    MediumVolume volumes[8];
    vec4 medium,shadow;
} mist;
