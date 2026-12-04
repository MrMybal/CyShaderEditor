[[vk::binding(0,0)]] cbuffer Parameters : register(b0) { float iTime; float uExposure; float2 iResolution; float4 uTint; };
[[vk::binding(1,0)]] RWTexture2D<float4> outputImage : register(u1);
[[vk::binding(2,0)]] RWStructuredBuffer<float4> outputData : register(u2);
// uExposure @range(0.1,4.0)
[numthreads(8,8,1)]
void main(uint3 id : SV_DispatchThreadID) { if(any(id.xy >= uint2(iResolution))) return; float2 uv=(float2(id.xy)+0.5)/iResolution; float4 c=float4(uv,0.5+0.5*sin(iTime),1)*uExposure; outputImage[id.xy]=c; outputData[id.y*uint(iResolution.x)+id.x]=c; }
