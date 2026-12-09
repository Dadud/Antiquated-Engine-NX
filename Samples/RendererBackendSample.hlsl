struct VertexInput
{
	float3 position : POSITION0;
	float4 color : COLOR0;
	float2 uv : TEXCOORD0;
};

#include "RendererShadowSampling.hlsli"

struct VertexOutput
{
	float4 position : SV_Position;
	float4 color : COLOR0;
	float2 uv : TEXCOORD0;
	float4 shadowPosition : TEXCOORD1;
};

#if defined(RENDERER_VULKAN)
struct SampleConstants
{
	row_major float4x4 transform;
};
[[vk::push_constant]] SampleConstants sampleConstants;
[[vk::combinedImageSampler]][[vk::binding(0, 0)]] Texture2D<float4> baseTexture : register(t0);
[[vk::combinedImageSampler]][[vk::binding(0, 0)]] SamplerState baseSampler : register(s0);
[[vk::combinedImageSampler]][[vk::binding(1, 0)]] Texture2D<float4> detailTexture : register(t1);
[[vk::combinedImageSampler]][[vk::binding(1, 0)]] SamplerState detailSampler : register(s1);
[[vk::combinedImageSampler]][[vk::binding(2, 0)]] Texture2D<float4> maskTexture : register(t2);
[[vk::combinedImageSampler]][[vk::binding(2, 0)]] SamplerState maskSampler : register(s2);
[[vk::combinedImageSampler]][[vk::binding(3, 0)]] Texture2D<float4> glowTexture : register(t3);
[[vk::combinedImageSampler]][[vk::binding(3, 0)]] SamplerState glowSampler : register(s3);
[[vk::combinedImageSampler]][[vk::binding(4, 0)]] Texture2D<float> colorShadowTexture : register(t4);
[[vk::combinedImageSampler]][[vk::binding(4, 0)]] SamplerState colorShadowSampler : register(s4);
[[vk::combinedImageSampler]][[vk::binding(5, 0)]] Texture2D<float> depthTexture : register(t5);
[[vk::combinedImageSampler]][[vk::binding(5, 0)]] SamplerState depthSampler : register(s5);
[[vk::combinedImageSampler]][[vk::binding(6, 0)]] Texture2D<float4> reliefTexture : register(t6);
[[vk::combinedImageSampler]][[vk::binding(6, 0)]] SamplerState reliefSampler : register(s6);
struct SampleMaterial
{
	row_major float4x4 lightTransform;
	float4 tint;
};
[[vk::binding(7, 0)]] ConstantBuffer<SampleMaterial> sampleMaterial;
#else
cbuffer SampleConstants : register(b0)
{
	row_major float4x4 transform;
};
Texture2D<float4> baseTexture : register(t0);
SamplerState baseSampler : register(s0);
Texture2D<float4> detailTexture : register(t1);
SamplerState detailSampler : register(s1);
Texture2D<float4> maskTexture : register(t2);
SamplerState maskSampler : register(s2);
Texture2D<float4> glowTexture : register(t3);
SamplerState glowSampler : register(s3);
Texture2D<float> colorShadowTexture : register(t4);
SamplerState colorShadowSampler : register(s4);
Texture2D<float> depthTexture : register(t5);
SamplerState depthSampler : register(s5);
Texture2D<float4> reliefTexture : register(t6);
SamplerState reliefSampler : register(s6);
cbuffer SampleMaterial : register(b1)
{
	row_major float4x4 lightTransform;
	float4 tint;
};
#endif

VertexOutput VSMain(VertexInput input)
{
	VertexOutput output;
#if defined(RENDERER_VULKAN)
	output.position = mul(float4(input.position, 1.0), sampleConstants.transform);
	output.position.y = -output.position.y;
#else
	output.position = mul(float4(input.position, 1.0), transform);
#endif
	output.color = input.color;
	output.uv = input.uv;
#if defined(RENDERER_VULKAN)
	output.shadowPosition = mul(float4(input.position, 1.0), sampleMaterial.lightTransform);
#else
	output.shadowPosition = mul(float4(input.position, 1.0), lightTransform);
#endif
	return output;
}

float4 PSMain(VertexOutput input) : SV_Target0
{
	float4 baseColor = baseTexture.Sample(baseSampler, input.uv);
	float4 detailColor = detailTexture.Sample(detailSampler, input.uv);
	float mask = maskTexture.Sample(maskSampler, input.uv).r;
	float4 glowColor = glowTexture.Sample(glowSampler, input.uv);
	const float2 shadowAtlasOffset = float2(0.0, 0.0);
	const float2 shadowAtlasScale = float2(1.0, 1.0);
	float2 shadowUV = RendererShadowCoordinate(input.shadowPosition, shadowAtlasOffset, shadowAtlasScale);
	uint shadowWidth;
	uint shadowHeight;
	depthTexture.GetDimensions(shadowWidth, shadowHeight);
	float2 shadowTexel = float2(1.0 / shadowWidth, 1.0 / shadowHeight);
	float receiverDepth = input.shadowPosition.z / input.shadowPosition.w;
	float visibility = 0.0;
	[unroll]
	for (int y = -1; y <= 1; ++y)
	{
		[unroll]
		for (int x = -1; x <= 1; ++x)
		{
			float2 sampleUv = RendererShadowClampAtlasTap(
				shadowUV + float2((float)x, (float)y) * shadowTexel,
				shadowAtlasOffset, shadowAtlasScale, shadowTexel);
			float colorShadowDepth = colorShadowTexture.Sample(colorShadowSampler, sampleUv);
			float depthShadowDepth = depthTexture.Sample(depthSampler, sampleUv);
			float shadowDepth = min(colorShadowDepth, depthShadowDepth);
			visibility += RendererShadowCompare(receiverDepth, shadowDepth, 0.005, 0.35);
		}
	}
	float lit = visibility / 9.0;
	float relief = reliefTexture.Sample(reliefSampler, input.uv).r;
#if defined(RENDERER_VULKAN)
	return (input.color * lerp(baseColor, detailColor, mask) * sampleMaterial.tint + glowColor * 0.1 + relief * 0.02) * lit;
#else
	return (input.color * lerp(baseColor, detailColor, mask) * tint + glowColor * 0.1 + relief * 0.02) * lit;
#endif
}

float ShadowDepthPS(VertexOutput input) : SV_Target0
{
	return input.shadowPosition.z / input.shadowPosition.w;
}
