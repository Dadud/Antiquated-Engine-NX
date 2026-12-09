struct VertexInput
{
	float2 position : POSITION0;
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
struct Renderer2DProjection
{
	float2 size;
};
[[vk::push_constant]] Renderer2DProjection projection;
[[vk::combinedImageSampler]][[vk::binding(0, 0)]] Texture2D<float4> imageTexture : register(t0);
[[vk::combinedImageSampler]][[vk::binding(0, 0)]] SamplerState imageSampler : register(s0);
#else
cbuffer Renderer2DProjection : register(b0)
{
	float2 size;
};
Texture2D<float4> imageTexture : register(t0);
SamplerState imageSampler : register(s0);
#endif

VertexOutput VSMain(VertexInput input)
{
	VertexOutput output;
#if defined(RENDERER_VULKAN)
	float2 screenSize = projection.size;
	float2 clipPosition = float2(input.position.x * 2.0 / screenSize.x - 1.0,
		input.position.y * 2.0 / screenSize.y - 1.0);
#else
	float2 clipPosition = float2(input.position.x * 2.0 / size.x - 1.0,
		1.0 - input.position.y * 2.0 / size.y);
#endif
	output.position = float4(clipPosition, 0.0, 1.0);
	output.color = input.color;
	output.uv = input.uv;
	return output;
}

float4 PSMain(VertexOutput input) : SV_Target0
{
	return imageTexture.Sample(imageSampler, input.uv) * input.color;
}
