#version 450
layout(set=0,binding=0) uniform Parameters { float iTime; float uExposure; vec2 iResolution; vec4 uTint; } params;
// uExposure @range(0.1,4.0)
// uTint @color
layout(location=0) out vec4 color;
void main() { vec2 uv=gl_FragCoord.xy/params.iResolution; color=vec4((0.5+0.5*cos(params.iTime+uv.xyx+vec3(0,2,4)))*params.uTint.rgb*params.uExposure,1); }
