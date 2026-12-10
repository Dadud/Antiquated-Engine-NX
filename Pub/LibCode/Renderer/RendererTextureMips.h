#ifndef PUB_RENDERER_RENDERERTEXTUREMIPS_H
#define PUB_RENDERER_RENDERERTEXTUREMIPS_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

inline uint32_t RendererGetMaximumMipLevelCount(uint32_t ulWidth, uint32_t ulHeight)
{
	uint32_t ulMipLevels = 1;
	while (ulWidth > 1 || ulHeight > 1)
	{
		ulWidth = ulWidth > 1 ? ulWidth / 2 : 1;
		ulHeight = ulHeight > 1 ? ulHeight / 2 : 1;
		++ulMipLevels;
	}
	return ulMipLevels;
}

inline bool RendererBuildRgba8MipChain(const void* pBaseLevel, uint32_t ulWidth, uint32_t ulHeight,
	uint32_t ulMipLevels, std::vector<std::vector<unsigned char> >* pMipData)
{
	if (pBaseLevel == NULL || pMipData == NULL || ulWidth == 0 || ulHeight == 0 || ulMipLevels == 0 ||
		ulMipLevels > RendererGetMaximumMipLevelCount(ulWidth, ulHeight) ||
		static_cast<uint64_t>(ulWidth) * ulHeight > (std::numeric_limits<size_t>::max)() / 4) return false;

	pMipData->clear();
	pMipData->resize(ulMipLevels);
	uint32_t ulSourceWidth = ulWidth;
	uint32_t ulSourceHeight = ulHeight;
	const size_t sourceBytes = static_cast<size_t>(ulWidth) * ulHeight * 4;
	(*pMipData)[0].resize(sourceBytes);
	const unsigned char* pBaseBytes = static_cast<const unsigned char*>(pBaseLevel);
	std::copy(pBaseBytes, pBaseBytes + sourceBytes, (*pMipData)[0].begin());

	for (uint32_t mip = 1; mip < ulMipLevels; ++mip)
	{
		const uint32_t ulTargetWidth = ulSourceWidth > 1 ? ulSourceWidth / 2 : 1;
		const uint32_t ulTargetHeight = ulSourceHeight > 1 ? ulSourceHeight / 2 : 1;
		if (static_cast<uint64_t>(ulTargetWidth) * ulTargetHeight > (std::numeric_limits<size_t>::max)() / 4) return false;
		std::vector<unsigned char>& target = (*pMipData)[mip];
		target.resize(static_cast<size_t>(ulTargetWidth) * ulTargetHeight * 4);
		const std::vector<unsigned char>& source = (*pMipData)[mip - 1];
		for (uint32_t y = 0; y < ulTargetHeight; ++y)
		{
			const double top = static_cast<double>(y) * ulSourceHeight / ulTargetHeight;
			const double bottom = static_cast<double>(y + 1) * ulSourceHeight / ulTargetHeight;
			for (uint32_t x = 0; x < ulTargetWidth; ++x)
			{
				const double left = static_cast<double>(x) * ulSourceWidth / ulTargetWidth;
				const double right = static_cast<double>(x + 1) * ulSourceWidth / ulTargetWidth;
				double channels[4] = { 0.0, 0.0, 0.0, 0.0 };
				double totalWeight = 0.0;
				for (uint32_t sourceY = static_cast<uint32_t>(std::floor(top)); sourceY < static_cast<uint32_t>(std::ceil(bottom)); ++sourceY)
				{
					const double weightY = (bottom < sourceY + 1 ? bottom : sourceY + 1) -
						(top > sourceY ? top : sourceY);
					for (uint32_t sourceX = static_cast<uint32_t>(std::floor(left)); sourceX < static_cast<uint32_t>(std::ceil(right)); ++sourceX)
					{
						const double weightX = (right < sourceX + 1 ? right : sourceX + 1) -
							(left > sourceX ? left : sourceX);
						const double weight = weightX * weightY;
						const size_t sourceOffset = (static_cast<size_t>(sourceY) * ulSourceWidth + sourceX) * 4;
						for (uint32_t channel = 0; channel < 4; ++channel)
							channels[channel] += source[sourceOffset + channel] * weight;
						totalWeight += weight;
					}
				}
				const size_t targetOffset = (static_cast<size_t>(y) * ulTargetWidth + x) * 4;
				for (uint32_t channel = 0; channel < 4; ++channel)
					target[targetOffset + channel] = static_cast<unsigned char>(channels[channel] / totalWeight + 0.5);
			}
		}
		ulSourceWidth = ulTargetWidth;
		ulSourceHeight = ulTargetHeight;
	}
	return true;
}

#endif // PUB_RENDERER_RENDERERTEXTUREMIPS_H
