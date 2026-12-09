struct EngineModelVertexInput
{
	float3 position : POSITION0;
	float3 normal : NORMAL0;
	float4 color : COLOR0;
	float2 uv : TEXCOORD0;
	float3 tangent : TEXCOORD1;
};

struct EngineModelVertexOutput
{
	float4 position : SV_Position;
	float4 color : COLOR0;
	float2 uv : TEXCOORD0;
	float3 normal : TEXCOORD1;
};

struct EngineModelBasicConstants
{
	float4x4 world;
	float4x4 normalTransform;
	float4x4 view;
	float4x4 projection;
	float4x4 lightViewProjection;
	float4 diffuse;
	float4 ambient;
	float4 lightDirection;
	float4 lightColor;
	float alphaCutoff;
	float3 padding;
};

#if defined(RENDERER_VULKAN)
[[vk::combinedImageSampler]][[vk::binding(0, 0)]] Texture2D<float4> diffuseTexture : register(t0);
[[vk::combinedImageSampler]][[vk::binding(0, 0)]] SamplerState diffuseSampler : register(s0);
[[vk::binding(7, 0)]] ConstantBuffer<EngineModelBasicConstants> modelConstants;
#else
Texture2D<float4> diffuseTexture : register(t0);
SamplerState diffuseSampler : register(s0);
cbuffer EngineModelBasicConstantsBuffer : register(b1)
{
	EngineModelBasicConstants modelConstants;
};
#endif

EngineModelVertexOutput VSMain(EngineModelVertexInput input)
{
	EngineModelVertexOutput output;
#if defined(RENDERER_VULKAN)
	float4 worldPosition = mul(modelConstants.world, float4(input.position, 1.0));
	float3 worldNormal = mul((float3x3)modelConstants.normalTransform, input.normal);
	float4 viewPosition = mul(modelConstants.view, worldPosition);
	output.position = mul(modelConstants.projection, viewPosition);
#else
	float4 worldPosition = mul(float4(input.position, 1.0), modelConstants.world);
	float3 worldNormal = mul(input.normal, (float3x3)modelConstants.normalTransform);
	float4 viewPosition = mul(worldPosition, modelConstants.view);
	output.position = mul(viewPosition, modelConstants.projection);
#endif
	output.normal = normalize(worldNormal);
	output.color = input.color * modelConstants.diffuse;
	output.uv = input.uv;
	return output;
}

struct EngineModelShadowVertexOutput
{
	float4 position : SV_Position;
	float4 color : COLOR0;
	float2 uv : TEXCOORD0;
};

EngineModelShadowVertexOutput ShadowVS(EngineModelVertexInput input)
{
	EngineModelShadowVertexOutput output;
#if defined(RENDERER_VULKAN)
	float4 worldPosition = mul(modelConstants.world, float4(input.position, 1.0));
	output.position = mul(modelConstants.lightViewProjection, worldPosition);
#else
	float4 worldPosition = mul(float4(input.position, 1.0), modelConstants.world);
	output.position = mul(worldPosition, modelConstants.lightViewProjection);
#endif
	output.color = input.color * modelConstants.diffuse;
	output.uv = input.uv;
	return output;
}

void ShadowPS(EngineModelShadowVertexOutput input)
{
	float alpha = diffuseTexture.Sample(diffuseSampler, input.uv).a * input.color.a;
	clip(alpha - modelConstants.alphaCutoff);
}

float4 PSMain(EngineModelVertexOutput input) : SV_Target0
{
	float4 texel = diffuseTexture.Sample(diffuseSampler, input.uv);
	float alpha = texel.a * input.color.a;
	clip(alpha - modelConstants.alphaCutoff);
	float3 normal = normalize(input.normal);
	float diffuseAmount = saturate(dot(normal, normalize(-modelConstants.lightDirection.xyz)));
	float3 lighting = modelConstants.ambient.rgb + modelConstants.lightColor.rgb * diffuseAmount;
	return float4(texel.rgb * input.color.rgb * lighting, alpha);
}
