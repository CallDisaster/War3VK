#ifndef WAR3_CINEMATIC_SAMPLER
#define WAR3_CINEMATIC_SAMPLER
#extension GL_EXT_nonuniform_qualifier : require
// DXVK remaps this heap to its global sampler set. The context writes the
// current sampler's 16-bit index at draw/dispatch and tracks GPU retirement.
layout(set=1,binding=15) uniform sampler cinemaSamplerHeap[];
layout(push_constant) uniform CinemaSamplerIndex { uint index; } cinemaSampling;
#define linearSampler cinemaSamplerHeap[cinemaSampling.index & 65535u]
#endif
