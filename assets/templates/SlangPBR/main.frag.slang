struct Parameters { float iTime; float uExposure; float2 iResolution; float4 uTint; float uRoughness; };
[[vk::binding(0,0)]] ConstantBuffer<Parameters> params;
// uExposure @range(0.1,4.0)
// uRoughness @range(0.02,1.0)
// uTint @color
[shader("fragment")]
float4 main(float3 normal : NORMAL, float2 uv : TEXCOORD0) : SV_Target { float3 n=normalize(normal); float3 l=normalize(float3(-0.4,0.7,1)); float d=max(dot(n,l),0); float spec=pow(max(dot(reflect(-l,n),float3(0,0,1)),0),2+126*(1-params.uRoughness)); return float4((params.uTint.rgb*(0.1+d*0.8)+spec*0.35)*params.uExposure,1); }
