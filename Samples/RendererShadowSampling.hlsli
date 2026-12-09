// Shared sample helpers for mapping backend clip coordinates into shadow-map UVs and applying a biased depth test.
// Atlas offsets/scales are normalized to the full texture; PCF taps are clamped to their tile's texel centres.
float2 RendererShadowCoordinate(float4 shadowPosition, float2 atlasOffset, float2 atlasScale)
{
	float2 shadowNdc = shadowPosition.xy / shadowPosition.w;
#if defined(RENDERER_VULKAN)
	return atlasOffset + float2(shadowNdc.x * 0.5 + 0.5, 0.5 - shadowNdc.y * 0.5) * atlasScale;
#else
	return atlasOffset + float2(shadowNdc.x * 0.5 + 0.5, 0.5 - shadowNdc.y * 0.5) * atlasScale;
#endif
}

float2 RendererShadowClampAtlasTap(float2 sampleUv, float2 atlasOffset, float2 atlasScale, float2 inverseAtlasSize)
{
	float2 halfTexel = inverseAtlasSize * 0.5;
	return clamp(sampleUv, atlasOffset + halfTexel, atlasOffset + atlasScale - halfTexel);
}

float RendererShadowCompare(float receiverDepth, float storedDepth, float depthBias, float shadowFloor)
{
	return receiverDepth <= storedDepth + depthBias ? 1.0 : shadowFloor;
}
