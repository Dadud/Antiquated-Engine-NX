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
[[vk::push_constant]] SampleConstants sampleConstants;
[[vk::combinedImageSampler]][[vk::binding(0, 0)]] Texture2D<float4> sampleTexture : register(t0);
[[vk::combinedImageSampler]][[vk::binding(0, 0)]] SamplerState sampleSampler : register(s0);
struct SampleMaterial
{
	float4 tint;
};
[[vk::binding(0, 1)]] ConstantBuffer<SampleMaterial> sampleMaterial;
#else
cbuffer SampleConstants : register(b0)
{
	float4x4 transform;
};
Texture2D<float4> sampleTexture : register(t0);
SamplerState sampleSampler : register(s0);
cbuffer SampleMaterial : register(b1)
{
	float4 tint;
};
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
#if defined(RENDERER_VULKAN)
	return input.color * sampleTexture.Sample(sampleSampler, input.uv) * sampleMaterial.tint;
#else
	return input.color * sampleTexture.Sample(sampleSampler, input.uv) * tint;
#endif
}
