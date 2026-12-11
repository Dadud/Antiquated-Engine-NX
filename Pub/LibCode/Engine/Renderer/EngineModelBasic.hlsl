#include "RendererShadowSampling.hlsli"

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
	float3 tangent : TEXCOORD2;
	float3 viewPosition : TEXCOORD3;
	float3 lightDirection : TEXCOORD4;
	float4 shadowPosition : TEXCOORD5;
	float3 worldPosition : TEXCOORD6;
	float3 worldNormal : TEXCOORD7;
	float3 worldTangent : TEXCOORD8;
};

struct EngineModelBasicConstants
{
	row_major float4x4 world;
	row_major float4x4 normalTransform;
	row_major float4x4 view;
	row_major float4x4 projection;
	row_major float4x4 lightViewProjection;
	float4 diffuse;
	float4 ambient;
	float4 lightDirection;
	float4 lightColor;
	float4 specular;
	float4 emissive;
	float alphaCutoff;
	float specularPower;
	float reliefDepth;
	float reliefEnabled;
	float4 shadowAtlas;
	float4 shadowParams;
	float lightingEnabled;
	float pointLightCount;
	float spotLightCount;
	float padding;
	float4 pointLightPositions[16];
	float4 pointLightColors[16];
	float4 pointLightRanges[4];
	float4 spotLightPositions[8];
	float4 spotLightDirections[8];
	float4 spotLightColors[8];
	float4 spotLightRanges[2];
};

#if defined(RENDERER_VULKAN)
[[vk::combinedImageSampler]][[vk::binding(0, 0)]] Texture2D<float4> diffuseTexture : register(t0);
[[vk::combinedImageSampler]][[vk::binding(0, 0)]] SamplerState diffuseSampler : register(s0);
[[vk::combinedImageSampler]][[vk::binding(2, 0)]] Texture2D<float4> normalTexture : register(t2);
[[vk::combinedImageSampler]][[vk::binding(2, 0)]] SamplerState normalSampler : register(s2);
[[vk::combinedImageSampler]][[vk::binding(3, 0)]] Texture2D<float4> specularTexture : register(t3);
[[vk::combinedImageSampler]][[vk::binding(3, 0)]] SamplerState specularSampler : register(s3);
[[vk::combinedImageSampler]][[vk::binding(6, 0)]] Texture2D<float4> reliefTexture : register(t6);
[[vk::combinedImageSampler]][[vk::binding(6, 0)]] SamplerState reliefSampler : register(s6);
[[vk::combinedImageSampler]][[vk::binding(5, 0)]] Texture2D<float> shadowDepthTexture : register(t5);
[[vk::combinedImageSampler]][[vk::binding(5, 0)]] SamplerState shadowDepthSampler : register(s5);
[[vk::binding(7, 0)]] ConstantBuffer<EngineModelBasicConstants> modelConstants;
#else
Texture2D<float4> diffuseTexture : register(t0);
SamplerState diffuseSampler : register(s0);
Texture2D<float4> normalTexture : register(t2);
SamplerState normalSampler : register(s2);
Texture2D<float4> specularTexture : register(t3);
SamplerState specularSampler : register(s3);
Texture2D<float4> reliefTexture : register(t6);
SamplerState reliefSampler : register(s6);
Texture2D<float> shadowDepthTexture : register(t5);
SamplerState shadowDepthSampler : register(s5);
cbuffer EngineModelBasicConstantsBuffer : register(b1)
{
	EngineModelBasicConstants modelConstants;
};
#endif

EngineModelVertexOutput VSMain(EngineModelVertexInput input)
{
	EngineModelVertexOutput output;
	float4 worldPosition = mul(float4(input.position, 1.0), modelConstants.world);
	float3 worldNormal = mul(input.normal, (float3x3)modelConstants.normalTransform);
	output.tangent = mul(mul(input.tangent, (float3x3)modelConstants.world), (float3x3)modelConstants.view);
	float4 viewPosition = mul(worldPosition, modelConstants.view);
	output.position = mul(viewPosition, modelConstants.projection);
	output.viewPosition = viewPosition.xyz;
	output.normal = normalize(mul(worldNormal, (float3x3)modelConstants.view));
	output.worldNormal = normalize(worldNormal);
	output.worldTangent = mul(input.tangent, (float3x3)modelConstants.world);
	output.lightDirection = normalize(mul(-modelConstants.lightDirection.xyz, (float3x3)modelConstants.view));
#if defined(RENDERER_VULKAN)
	output.position.y = -output.position.y;
#endif
	output.shadowPosition = mul(worldPosition, modelConstants.lightViewProjection);
	output.worldPosition = worldPosition.xyz;
	float3 materialColor = lerp(1.0.xxx, modelConstants.diffuse.rgb, modelConstants.lightingEnabled);
	output.color = input.color * float4(materialColor, modelConstants.diffuse.a);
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
	float4 worldPosition = mul(float4(input.position, 1.0), modelConstants.world);
	output.position = mul(worldPosition, modelConstants.lightViewProjection);
#if defined(RENDERER_VULKAN)
	output.position.y = -output.position.y;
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
	float3 normal = normalize(input.normal);
	float3 tangent = normalize(input.tangent - normal * dot(normal, input.tangent));
	float3 bitangent = normalize(cross(normal, tangent));
	float3 localNormal = normalize(input.worldNormal);
	float3 localTangent = normalize(input.worldTangent - localNormal * dot(localNormal, input.worldTangent));
	float3 localBitangent = normalize(cross(localNormal, localTangent));
	float3 viewDirection = normalize(-input.viewPosition);
	float2 uv = input.uv;
	if (modelConstants.reliefEnabled > 0.5 && modelConstants.reliefDepth > 0.0)
	{
		float3 tangentViewDirection = float3(dot(viewDirection, tangent), dot(viewDirection, bitangent),
			dot(viewDirection, normal));
		float layerStep = 1.0 / 12.0;
		float2 uvStep = tangentViewDirection.xy / max(tangentViewDirection.z, 0.15) *
			modelConstants.reliefDepth * layerStep;
		float layerDepth = 0.0;
		for (uint layer = 0; layer < 12; ++layer)
		{
			float height = 1.0 - reliefTexture.Sample(reliefSampler, uv).r;
			if (layerDepth >= height) break;
			uv -= uvStep;
			layerDepth += layerStep;
		}
	}
	float4 texel = diffuseTexture.Sample(diffuseSampler, uv);
	float alpha = texel.a * input.color.a;
	clip(alpha - modelConstants.alphaCutoff);
	float3 mappedNormal = normalTexture.Sample(normalSampler, uv).xyz * 2.0 - 1.0;
	normal = normalize(tangent * mappedNormal.x + bitangent * mappedNormal.y + normal * mappedNormal.z);
	localNormal = normalize(localTangent * mappedNormal.x + localBitangent * mappedNormal.y + localNormal * mappedNormal.z);
	float3 lightDirection = normalize(input.lightDirection);
	float diffuseAmount = saturate(dot(normal, lightDirection));
	float3 directLighting = modelConstants.lightColor.rgb * diffuseAmount * modelConstants.lightingEnabled;
	float3 localDiffuse = 0.0.xxx;
	if (modelConstants.lightingEnabled > 0.5)
	{
		[loop]
		for (int lightIndex = 0; lightIndex < (int)modelConstants.pointLightCount; ++lightIndex)
		{
			float3 lightToPoint = modelConstants.pointLightPositions[lightIndex].xyz - input.worldPosition;
			float distanceSquared = dot(lightToPoint, lightToPoint);
			float3 lightColor = modelConstants.pointLightColors[lightIndex].xyz;
			float brightness = (lightColor.x + lightColor.y + lightColor.z) / 3.0;
			float rangeSquared = modelConstants.pointLightRanges[lightIndex / 4][lightIndex % 4];
			float rangeMod = brightness > 1.0 ? 12.0 * brightness : 12.0;
			if (brightness > 0.0 && distanceSquared < rangeSquared * rangeMod)
			{
				float lambert = saturate(dot(localNormal, normalize(lightToPoint)));
				localDiffuse += lightColor * lambert * saturate(rangeSquared / max(distanceSquared, 1.0e-8));
			}
		}
		[loop]
		for (int lightIndex = 0; lightIndex < (int)modelConstants.spotLightCount; ++lightIndex)
		{
			float3 lightToPixel = modelConstants.spotLightPositions[lightIndex].xyz - input.worldPosition;
			float distanceSquared = dot(lightToPixel, lightToPixel);
			float range = modelConstants.spotLightRanges[lightIndex / 4][lightIndex % 4];
			float distance = sqrt(distanceSquared);
			if (distanceSquared < range * range && distance > 1.0e-8)
			{
				float3 lightToPixelDirection = lightToPixel / distance;
				float facing = dot(lightToPixelDirection, localNormal);
				if (facing > -0.2)
				{
					float spotAmount = (0.2 + saturate(facing)) / (0.2 * distance);
					float cone = pow(max(dot(-lightToPixelDirection,
						modelConstants.spotLightDirections[lightIndex].xyz), 0.0), 10.0);
					float edgeFade = saturate((range - distance) / (range * 0.25));
					localDiffuse += modelConstants.spotLightColors[lightIndex].xyz * spotAmount * cone * edgeFade;
				}
			}
		}
	}
	float3 halfDirection = normalize(viewDirection + lightDirection);
	float specularAmount = pow(saturate(dot(normal, halfDirection)), max(modelConstants.specularPower, 1.0));
	float3 specularMap = specularTexture.Sample(specularSampler, uv).rgb;
	float3 specularLight = modelConstants.specular.rgb * specularMap * modelConstants.lightColor.rgb * specularAmount *
		modelConstants.lightingEnabled;
	float shadowVisibility = 1.0;
	if (modelConstants.shadowParams.z > 0.5 && input.shadowPosition.w > 0.0)
	{
		float3 shadowNdc = input.shadowPosition.xyz / input.shadowPosition.w;
		float2 atlasOffset = modelConstants.shadowAtlas.xy;
		float2 atlasScale = modelConstants.shadowAtlas.zw;
		float2 shadowUv = RendererShadowCoordinate(input.shadowPosition, atlasOffset, atlasScale);
		if (shadowNdc.z >= 0.0 && shadowNdc.z <= 1.0 &&
			all(shadowUv >= atlasOffset) && all(shadowUv <= atlasOffset + atlasScale))
		{
			uint shadowWidth;
			uint shadowHeight;
			shadowDepthTexture.GetDimensions(shadowWidth, shadowHeight);
			float2 texel = float2(1.0 / shadowWidth, 1.0 / shadowHeight);
			float visibilitySum = 0.0;
			[unroll]
			for (int y = -1; y <= 1; ++y)
			{
				[unroll]
				for (int x = -1; x <= 1; ++x)
				{
					float2 tap = RendererShadowClampAtlasTap(shadowUv + float2((float)x, (float)y) * texel,
						atlasOffset, atlasScale, texel);
					float storedDepth = shadowDepthTexture.Sample(shadowDepthSampler, tap);
					visibilitySum += RendererShadowCompare(shadowNdc.z, storedDepth,
						modelConstants.shadowParams.x, modelConstants.shadowParams.w);
				}
			}
			shadowVisibility = lerp(1.0, visibilitySum / 9.0, saturate(modelConstants.shadowParams.y));
		}
	}
	float3 emissiveLight = texel.rgb * modelConstants.emissive.rgb;
	float3 ambientLight = texel.rgb * input.color.rgb * lerp(1.0.xxx, modelConstants.ambient.rgb,
		modelConstants.lightingEnabled);
	float3 localMaterialDiffuse = saturate(localDiffuse * modelConstants.diffuse.rgb);
	float3 directLight = (texel.rgb * input.color.rgb * directLighting + specularLight) * shadowVisibility +
		texel.rgb * input.color.rgb * localMaterialDiffuse;
	return float4(ambientLight + directLight + emissiveLight, alpha);
}
