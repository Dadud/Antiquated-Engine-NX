// Shared sample helpers for mapping backend clip coordinates into shadow-map UVs and applying a biased depth test.
float2 RendererShadowCoordinate(float4 shadowPosition)
{
	float2 shadowNdc = shadowPosition.xy / shadowPosition.w;
#if defined(RENDERER_VULKAN)
	return shadowNdc * 0.5 + 0.5;
#else
	return float2(shadowNdc.x * 0.5 + 0.5, 0.5 - shadowNdc.y * 0.5);
#endif
}

float RendererShadowCompare(float receiverDepth, float storedDepth, float depthBias, float shadowFloor)
{
	return receiverDepth <= storedDepth + depthBias ? 1.0 : shadowFloor;
}
