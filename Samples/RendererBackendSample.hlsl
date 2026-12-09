struct VertexInput
{
	float3 position : POSITION0;
	float4 color : COLOR0;
	float2 uv : TEXCOORD0;
};

struct VertexOutput
{
	float4 position : SV_Position;
	float4 color : COLOR0;
	float2 uv : TEXCOORD0;
};

#if defined(RENDERER_VULKAN)
struct SampleConstants
{
	float4x4 transform;
};
[[vk::push_constant]] ConstantBuffer<SampleConstants> sampleConstants;
[[vk::combinedImageSampler]][[vk::binding(0, 0)]] Texture2D<float4> sampleTexture : register(t0);
[[vk::combinedImageSampler]][[vk::binding(0, 0)]] SamplerState sampleSampler : register(s0);
#else
cbuffer SampleConstants : register(b0)
{
	float4x4 transform;
};
Texture2D<float4> sampleTexture : register(t0);
SamplerState sampleSampler : register(s0);
#endif

VertexOutput VSMain(VertexInput input)
{
	VertexOutput output;
#if defined(RENDERER_VULKAN)
	output.position = mul(sampleConstants.transform, float4(input.position, 1.0));
#else
	output.position = mul(transform, float4(input.position, 1.0));
#endif
	output.color = input.color;
	output.uv = input.uv;
	return output;
}

float4 PSMain(VertexOutput input) : SV_Target0
{
	return input.color * sampleTexture.Sample(sampleSampler, input.uv);
}
