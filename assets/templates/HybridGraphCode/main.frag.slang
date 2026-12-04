#include "Surface.gen.slang"
[shader("fragment")]
float4 main() : SV_Target { GraphInput input=(GraphInput)0; GraphOutput result=EvalGraph(input); return result.OutColor; }
