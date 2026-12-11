#include "EngineRendererModel.h"

#include <EngineMaths.h>
#include "../../Renderer/RendererTextureMips.h"
#include "../ModelRendering.h"
#ifndef ANTIQUE_RENDERER_SAMPLE
#include "../Skeleton/ModelSkeleton.h"
#endif
#include <algorithm>
#include <cstring>
#include <limits>
#include <new>

static_assert(sizeof(EngineRendererBasicMaterialConstants) == 1472, "EngineModelBasic.hlsl constant layout changed");

bool EngineRendererTextureResolver::ResolveMaterialTexture(ModelMaterialData* pMaterial, int nTextureChannel,
	bool bRelief, RendererTextureHandle* pRendererTexture)
{
	if ( pMaterial == NULL || pRendererTexture == NULL ||
		(!bRelief && (nTextureChannel < 0 || nTextureChannel >= MAX_NUM_TEX_CHANNELS)) ) return false;
	const TEXTURE_HANDLE hTexture = bRelief ? pMaterial->GetReliefTextureHandle() : pMaterial->GetTexture(nTextureChannel);
	return hTexture != NOTFOUND && ResolveTexture(hTexture, pRendererTexture);
}

bool EngineRendererTextureSource::ReadMaterialRGBA8(ModelMaterialData* pMaterial, int nTextureChannel, bool bRelief,
	uint32_t* pulWidth, uint32_t* pulHeight, std::vector<unsigned char>* pPixels)
{
	(void)pMaterial;
	(void)nTextureChannel;
	(void)bRelief;
	(void)pulWidth;
	(void)pulHeight;
	(void)pPixels;
	return false;
}

static bool EngineRendererMaterialHasTextureAsset(ModelMaterialData* pMaterial, int nTextureChannel)
{
int nSourceSize = 0;
byte* pbSourceData;
const char* szFilename;
	if ( pMaterial->GetTexture(nTextureChannel) != NOTFOUND ) return true;
	pbSourceData = pMaterial->GetSourceData(nTextureChannel, &nSourceSize);
	if ( pbSourceData != NULL && nSourceSize > 0 ) return true;
	szFilename = pMaterial->GetFilename(nTextureChannel);
	return szFilename != NULL && szFilename[0] != 0;
}

static ModelMaterialData* FindRendererModelMaterial(MODEL_RENDER_DATA* pModelData, int nMaterialId)
{
ModelMaterialData* pMaterial;

	if ( pModelData == NULL ) return NULL;
	for ( pMaterial = pModelData->pMaterialData; pMaterial != NULL; pMaterial = pMaterial->GetNext() )
	{
		if ( pMaterial->GetAttrib() == nMaterialId ) return pMaterial;
	}
	return NULL;
}

bool EngineRendererBuildBasicMaterialConstants(ModelMaterialData* pMaterial, const ENGINEMATRIX* pWorld,
	const ENGINEMATRIX* pNormalTransform, const ENGINEMATRIX* pView, const ENGINEMATRIX* pProjection,
	const ENGINEMATRIX* pLightViewProjection,
	const float* pfAmbient, const float* pfLightDirection, const float* pfLightColor, float fAlphaCutoff,
	EngineRendererBasicMaterialConstants* pConstants)
{
	if (pMaterial == NULL || pWorld == NULL || pNormalTransform == NULL || pView == NULL || pProjection == NULL || pLightViewProjection == NULL ||
		pfAmbient == NULL || pfLightDirection == NULL || pfLightColor == NULL || pConstants == NULL) return false;
	std::memset(pConstants, 0, sizeof(*pConstants));
	std::memcpy(pConstants->world, pWorld, sizeof(*pWorld));
	std::memcpy(pConstants->normalTransform, pNormalTransform, sizeof(*pNormalTransform));
	std::memcpy(pConstants->view, pView, sizeof(*pView));
	std::memcpy(pConstants->projection, pProjection, sizeof(*pProjection));
	std::memcpy(pConstants->lightViewProjection, pLightViewProjection, sizeof(*pLightViewProjection));
	const MATERIAL_COLOUR diffuse = pMaterial->GetColour(ModelMaterialData::DIFFUSE);
	const MATERIAL_COLOUR specular = pMaterial->GetColour(ModelMaterialData::SPECULAR);
	const MATERIAL_COLOUR emissive = pMaterial->GetColour(ModelMaterialData::EMISSIVE);
	pConstants->diffuse[0] = diffuse.fRed;
	pConstants->diffuse[1] = diffuse.fGreen;
	pConstants->diffuse[2] = diffuse.fBlue;
	pConstants->diffuse[3] = diffuse.fAlpha;
	pConstants->specular[0] = specular.fRed;
	pConstants->specular[1] = specular.fGreen;
	pConstants->specular[2] = specular.fBlue;
	pConstants->specular[3] = specular.fAlpha;
	pConstants->emissive[0] = emissive.fRed;
	pConstants->emissive[1] = emissive.fGreen;
	pConstants->emissive[2] = emissive.fBlue;
	pConstants->emissive[3] = emissive.fAlpha;
	pConstants->specularPower = pMaterial->GetSpecularPower();
	std::memcpy(pConstants->ambient, pfAmbient, sizeof(pConstants->ambient));
	std::memcpy(pConstants->lightDirection, pfLightDirection, sizeof(pConstants->lightDirection));
	std::memcpy(pConstants->lightColor, pfLightColor, sizeof(pConstants->lightColor));
	pConstants->alphaCutoff = fAlphaCutoff;
	return true;
}

EngineRendererATMTextureSource::EngineRendererATMTextureSource()
	: m_pDecoder(NULL)
{
}

void EngineRendererATMTextureSource::Initialise(EngineRendererImageDecoder* pDecoder)
{
	m_xModels.clear();
	m_pDecoder = pDecoder;
}

bool EngineRendererATMTextureSource::RegisterModel(MODEL_RENDER_DATA* pModelData)
{
std::vector<MODEL_RENDER_DATA*>::const_iterator it;

	if ( pModelData == NULL )
	{
		return( false );
	}
	for ( it = m_xModels.begin(); it != m_xModels.end(); ++it )
	{
		if ( *it == pModelData )
		{
			return( true );
		}
	}
	m_xModels.push_back( pModelData );
	return( true );
}

void EngineRendererATMTextureSource::UnregisterModel(MODEL_RENDER_DATA* pModelData)
{
std::vector<MODEL_RENDER_DATA*>::iterator it;

	for ( it = m_xModels.begin(); it != m_xModels.end(); ++it )
	{
		if ( *it == pModelData )
		{
			m_xModels.erase( it );
			return;
		}
	}
}

void EngineRendererATMTextureSource::Shutdown()
{
	m_xModels.clear();
	m_pDecoder = NULL;
}

bool EngineRendererATMTextureSource::ReadRGBA8(TEXTURE_HANDLE hEngineTexture, uint32_t* pulWidth,
	uint32_t* pulHeight, std::vector<unsigned char>* pPixels)
{
ModelMaterialData* pMaterial;
MODEL_RENDER_DATA* pModelData;
int nSourceSize;
byte* pbSourceData;
const char* szFilename;
int nTexture;
std::vector<MODEL_RENDER_DATA*>::const_iterator it;

	if ( m_xModels.empty() || m_pDecoder == NULL || pulWidth == NULL || pulHeight == NULL || pPixels == NULL )
	{
		return( false );
	}

	for ( it = m_xModels.begin(); it != m_xModels.end(); ++it )
	{
		pModelData = *it;
		for ( pMaterial = pModelData->pMaterialData; pMaterial != NULL; pMaterial = pMaterial->GetNext() )
		{
			for ( nTexture = 0; nTexture < MAX_NUM_TEX_CHANNELS; nTexture++ )
			{
				if ( pMaterial->GetTexture( nTexture ) != hEngineTexture )
				{
					continue;
				}
				pbSourceData = pMaterial->GetSourceData( nTexture, &nSourceSize );
				szFilename = pMaterial->GetFilename( nTexture );
				if ( ( pbSourceData != NULL ) && ( nSourceSize > 0 ) )
				{
					pPixels->clear();
					if ( m_pDecoder->DecodeRGBA8( pbSourceData, static_cast<uint32_t>( nSourceSize ), szFilename,
						pulWidth, pulHeight, pPixels ) )
					{
						return( true );
					}
				}
				if ( ( szFilename != NULL ) && ( szFilename[0] != 0 ) )
				{
					pPixels->clear();
					if ( m_pDecoder->DecodeRGBA8( NULL, 0, szFilename, pulWidth, pulHeight, pPixels ) )
					{
						return( true );
					}
				}
			}

			if ( pMaterial->GetReliefTextureHandle() == hEngineTexture )
			{
				pbSourceData = pMaterial->GetReliefSource( &nSourceSize );
				if ( ( pbSourceData != NULL ) && ( nSourceSize > 0 ) )
				{
					pPixels->clear();
					if ( m_pDecoder->DecodeRGBA8( pbSourceData, static_cast<uint32_t>( nSourceSize ), NULL,
						pulWidth, pulHeight, pPixels ) )
					{
						return( true );
					}
				}
			}
		}
	}
	return( false );
}

bool EngineRendererATMTextureSource::ReadMaterialRGBA8(ModelMaterialData* pRequestedMaterial, int nTextureChannel,
	bool bRelief, uint32_t* pulWidth, uint32_t* pulHeight, std::vector<unsigned char>* pPixels)
{
ModelMaterialData* pMaterial;
byte* pbSourceData;
int nSourceSize;
const char* szFilename;
std::vector<MODEL_RENDER_DATA*>::const_iterator it;
bool bRegisteredMaterial = false;

	if ( pRequestedMaterial == NULL || m_pDecoder == NULL || pulWidth == NULL || pulHeight == NULL || pPixels == NULL )
	{
		return( false );
	}
	for ( it = m_xModels.begin(); it != m_xModels.end() && !bRegisteredMaterial; ++it )
	{
		for ( pMaterial = (*it)->pMaterialData; pMaterial != NULL; pMaterial = pMaterial->GetNext() )
		{
			if ( pMaterial == pRequestedMaterial )
			{
				bRegisteredMaterial = true;
				break;
			}
		}
	}
	if ( !bRegisteredMaterial ) return( false );

	if ( bRelief )
	{
		pbSourceData = pRequestedMaterial->GetReliefSource( &nSourceSize );
		szFilename = NULL;
	}
	else
	{
		if ( nTextureChannel < 0 || nTextureChannel >= MAX_NUM_TEX_CHANNELS ) return( false );
		pbSourceData = pRequestedMaterial->GetSourceData( nTextureChannel, &nSourceSize );
		szFilename = pRequestedMaterial->GetFilename( nTextureChannel );
	}
	if ( pbSourceData != NULL && nSourceSize > 0 )
	{
		pPixels->clear();
		if ( m_pDecoder->DecodeRGBA8( pbSourceData, static_cast<uint32_t>( nSourceSize ), szFilename,
			pulWidth, pulHeight, pPixels ) ) return( true );
	}
	if ( szFilename != NULL && szFilename[0] != 0 )
	{
		pPixels->clear();
		if ( m_pDecoder->DecodeRGBA8( NULL, 0, szFilename, pulWidth, pulHeight, pPixels ) ) return( true );
	}
	return( false );
}

EngineRendererTextureCache::EngineRendererTextureCache()
	: m_pRenderer(NULL)
	, m_pSource(NULL)
{
}

EngineRendererTextureCache::~EngineRendererTextureCache()
{
	Shutdown();
}

bool EngineRendererTextureCache::Initialise(IRendererBackend* pRenderer, EngineRendererTextureSource* pSource)
{
	Shutdown();
	if (pRenderer == NULL || pSource == NULL) return false;
	m_pRenderer = pRenderer;
	m_pSource = pSource;
	return true;
}

void EngineRendererTextureCache::Shutdown()
{
	if (m_pRenderer != NULL)
	{
		for (std::map<TEXTURE_HANDLE, RendererTextureHandle>::const_iterator it = m_xTextures.begin();
			it != m_xTextures.end(); ++it)
			m_pRenderer->DestroyTexture(it->second);
		for (std::map<std::pair<ModelMaterialData*, int>, RendererTextureHandle>::const_iterator it = m_xMaterialTextures.begin();
			it != m_xMaterialTextures.end(); ++it)
			m_pRenderer->DestroyTexture(it->second);
	}
	m_xTextures.clear();
	m_xMaterialTextures.clear();
	m_pRenderer = NULL;
	m_pSource = NULL;
}

bool EngineRendererTextureCache::ResolveTexture(TEXTURE_HANDLE hEngineTexture,
	RendererTextureHandle* pRendererTexture)
{
	if (m_pRenderer == NULL || m_pSource == NULL || pRendererTexture == NULL || hEngineTexture == NOTFOUND) return false;
	std::map<TEXTURE_HANDLE, RendererTextureHandle>::const_iterator existing = m_xTextures.find(hEngineTexture);
	if (existing != m_xTextures.end())
	{
		*pRendererTexture = existing->second;
		return true;
	}
	uint32_t width = 0;
	uint32_t height = 0;
	std::vector<unsigned char> pixels;
	if (!m_pSource->ReadRGBA8(hEngineTexture, &width, &height, &pixels) || width == 0 || height == 0 ||
		static_cast<uint64_t>(width) > (std::numeric_limits<uint64_t>::max)() / height / 4) return false;
	const uint64_t byteCount = static_cast<uint64_t>(width) * height * 4;
	if (byteCount > (std::numeric_limits<size_t>::max)() || pixels.size() != static_cast<size_t>(byteCount)) return false;
	RendererTextureCreateInfo createInfo = {};
	createInfo.ulWidth = width;
	createInfo.ulHeight = height;
	createInfo.ullInitialDataSizeBytes = byteCount;
	createInfo.pInitialData = pixels.data();
	// DX9's default texture loader builds mipmaps; preserve them for the renderer copy.
	createInfo.ulMipLevels = RendererGetMaximumMipLevelCount(width, height);
	RendererTextureHandle rendererTexture = {};
	if (!m_pRenderer->CreateTexture(createInfo, &rendererTexture)) return false;
	m_xTextures.insert(std::make_pair(hEngineTexture, rendererTexture));
	*pRendererTexture = rendererTexture;
	return true;
}

bool EngineRendererTextureCache::ResolveMaterialTexture(ModelMaterialData* pMaterial, int nTextureChannel,
	bool bRelief, RendererTextureHandle* pRendererTexture)
{
	if ( pMaterial == NULL || pRendererTexture == NULL || m_pRenderer == NULL || m_pSource == NULL ||
		(!bRelief && (nTextureChannel < 0 || nTextureChannel >= MAX_NUM_TEX_CHANNELS)) ) return false;
	const int nCacheChannel = bRelief ? MAX_NUM_TEX_CHANNELS : nTextureChannel;
	const std::pair<ModelMaterialData*, int> key(pMaterial, nCacheChannel);
	std::map<std::pair<ModelMaterialData*, int>, RendererTextureHandle>::const_iterator existing = m_xMaterialTextures.find(key);
	if ( existing != m_xMaterialTextures.end() )
	{
		*pRendererTexture = existing->second;
		return true;
	}
	uint32_t width = 0;
	uint32_t height = 0;
	std::vector<unsigned char> pixels;
	if ( !m_pSource->ReadMaterialRGBA8(pMaterial, nTextureChannel, bRelief, &width, &height, &pixels) )
	{
		return EngineRendererTextureResolver::ResolveMaterialTexture(pMaterial, nTextureChannel, bRelief, pRendererTexture);
	}
	if ( width == 0 || height == 0 || static_cast<uint64_t>(width) > (std::numeric_limits<uint64_t>::max)() / height / 4 ) return false;
	const uint64_t byteCount = static_cast<uint64_t>(width) * height * 4;
	if ( byteCount > (std::numeric_limits<size_t>::max)() || pixels.size() != static_cast<size_t>(byteCount) ) return false;
	RendererTextureCreateInfo createInfo = {};
	createInfo.ulWidth = width;
	createInfo.ulHeight = height;
	createInfo.ullInitialDataSizeBytes = byteCount;
	createInfo.pInitialData = pixels.data();
	// ATM material textures use DX9's default mipmapped load and linear mip filtering.
	createInfo.ulMipLevels = RendererGetMaximumMipLevelCount(width, height);
	RendererTextureHandle rendererTexture = {};
	if ( !m_pRenderer->CreateTexture(createInfo, &rendererTexture) ) return false;
	m_xMaterialTextures.insert(std::make_pair(key, rendererTexture));
	*pRendererTexture = rendererTexture;
	return true;
}

bool EngineRendererTextureCache::PrewarmModel(MODEL_RENDER_DATA* pModelData)
{
ModelMaterialData* pMaterial;
RendererTextureHandle texture = {};
int nReliefSourceSize;
byte* pbReliefSource;
	if ( pModelData == NULL ) return false;
	for ( pMaterial = pModelData->pMaterialData; pMaterial != NULL; pMaterial = pMaterial->GetNext() )
	{
		for ( int nTexture = 0; nTexture < MAX_NUM_TEX_CHANNELS; ++nTexture )
		{
			if ( EngineRendererMaterialHasTextureAsset(pMaterial, nTexture) &&
				!ResolveMaterialTexture(pMaterial, nTexture, false, &texture) ) return false;
		}
		pbReliefSource = pMaterial->GetReliefSource(&nReliefSourceSize);
		if ( ( pMaterial->HasRelief() || (pbReliefSource != NULL && nReliefSourceSize > 0) ) &&
			!ResolveMaterialTexture(pMaterial, 0, true, &texture) ) return false;
	}
	return true;
}

void EngineRendererTextureCache::InvalidateTexture(TEXTURE_HANDLE hEngineTexture)
{
	if ( hEngineTexture == NOTFOUND ) return;
	std::map<TEXTURE_HANDLE, RendererTextureHandle>::iterator it = m_xTextures.find(hEngineTexture);
	if ( it != m_xTextures.end() )
	{
		if ( m_pRenderer != NULL ) m_pRenderer->DestroyTexture(it->second);
		m_xTextures.erase(it);
	}
	std::map<std::pair<ModelMaterialData*, int>, RendererTextureHandle>::iterator materialIt = m_xMaterialTextures.begin();
	while ( materialIt != m_xMaterialTextures.end() )
	{
		ModelMaterialData* pMaterial = materialIt->first.first;
		const int nCacheChannel = materialIt->first.second;
		const TEXTURE_HANDLE hMaterialTexture = nCacheChannel == MAX_NUM_TEX_CHANNELS ?
			pMaterial->GetReliefTextureHandle() : pMaterial->GetTexture(nCacheChannel);
		if ( hMaterialTexture == hEngineTexture )
		{
			if ( m_pRenderer != NULL ) m_pRenderer->DestroyTexture(materialIt->second);
			materialIt = m_xMaterialTextures.erase(materialIt);
		}
		else
		{
			++materialIt;
		}
	}
}

void EngineRendererTextureCache::InvalidateMaterialTexture(ModelMaterialData* pMaterial, int nTextureChannel, bool bRelief)
{
	if ( pMaterial == NULL ) return;
	const int nCacheChannel = bRelief ? MAX_NUM_TEX_CHANNELS : nTextureChannel;
	std::map<std::pair<ModelMaterialData*, int>, RendererTextureHandle>::iterator it =
		m_xMaterialTextures.find(std::make_pair(pMaterial, nCacheChannel));
	if ( it == m_xMaterialTextures.end() ) return;
	if ( m_pRenderer != NULL ) m_pRenderer->DestroyTexture(it->second);
	m_xMaterialTextures.erase(it);
}

void EngineRendererTextureCache::InvalidateModel(MODEL_RENDER_DATA* pModelData)
{
ModelMaterialData* pMaterial;
	if ( pModelData == NULL ) return;
	for ( pMaterial = pModelData->pMaterialData; pMaterial != NULL; pMaterial = pMaterial->GetNext() )
	{
		for ( int nTexture = 0; nTexture < MAX_NUM_TEX_CHANNELS; ++nTexture )
		{
			InvalidateMaterialTexture(pMaterial, nTexture, false);
		}
		InvalidateMaterialTexture(pMaterial, 0, true);
	}
}

EngineRendererATMAssetBridge::EngineRendererATMAssetBridge()
	: m_bInitialized(false)
{
}

EngineRendererATMAssetBridge::~EngineRendererATMAssetBridge()
{
	Shutdown();
}

bool EngineRendererATMAssetBridge::Initialise(IRendererBackend* pRenderer, EngineRendererImageDecoder* pDecoder)
{
	Shutdown();
	if (pRenderer == NULL || pDecoder == NULL) return false;
	m_xTextureSource.Initialise(pDecoder);
	if (!m_xTextureCache.Initialise(pRenderer, &m_xTextureSource))
	{
		m_xTextureSource.Shutdown();
		return false;
	}
	m_bInitialized = true;
	return true;
}

void EngineRendererATMAssetBridge::Shutdown()
{
	// GPU textures must be released before source registrations can point at stale model/material data.
	m_xTextureCache.Shutdown();
	m_xTextureSource.Shutdown();
	m_bInitialized = false;
}

bool EngineRendererATMAssetBridge::RegisterModel(MODEL_RENDER_DATA* pModelData)
{
	if (!m_bInitialized || !m_xTextureSource.RegisterModel(pModelData)) return false;
	if (m_xTextureCache.PrewarmModel(pModelData)) return true;
	m_xTextureCache.InvalidateModel(pModelData);
	m_xTextureSource.UnregisterModel(pModelData);
	return false;
}

void EngineRendererATMAssetBridge::UnregisterModel(MODEL_RENDER_DATA* pModelData)
{
	m_xTextureCache.InvalidateModel(pModelData);
	m_xTextureSource.UnregisterModel(pModelData);
}

void EngineRendererATMAssetBridge::InvalidateModel(MODEL_RENDER_DATA* pModelData)
{
	m_xTextureCache.InvalidateModel(pModelData);
}

EngineRendererTextureResolver* EngineRendererATMAssetBridge::GetTextureResolver()
{
	return m_bInitialized ? &m_xTextureCache : NULL;
}

EngineRendererBasicMaterialProvider::EngineRendererBasicMaterialProvider()
	: m_pRenderer(NULL)
	, m_pTextureResolver(NULL)
	, m_ullConstantsCapacity(0)
	, m_ullConstantsOffset(0)
	, m_ullUniformAlignment(0)
{
	std::memset(&m_xConstantsBuffer, 0, sizeof(m_xConstantsBuffer));
	std::memset(&m_xWhiteTexture, 0, sizeof(m_xWhiteTexture));
	std::memset(&m_xFlatNormalTexture, 0, sizeof(m_xFlatNormalTexture));
	std::memset(m_axPipelines, 0, sizeof(m_axPipelines));
}

EngineRendererBasicMaterialProvider::~EngineRendererBasicMaterialProvider()
{
	Shutdown();
}

bool EngineRendererBasicMaterialProvider::Initialise(IRendererBackend* pRenderer, const void* pVertexShader,
	uint64_t ullVertexShaderSizeBytes, const void* pShadowVertexShader, uint64_t ullShadowVertexShaderSizeBytes,
	const void* pShadowPixelShader, uint64_t ullShadowPixelShaderSizeBytes,
	const void* pPixelShader, uint64_t ullPixelShaderSizeBytes,
	EngineRendererTextureResolver* pTextureResolver)
{
	Shutdown();
	if (pRenderer == NULL || pVertexShader == NULL || ullVertexShaderSizeBytes == 0 || pPixelShader == NULL ||
		ullPixelShaderSizeBytes == 0 || pShadowVertexShader == NULL || ullShadowVertexShaderSizeBytes == 0 ||
		pShadowPixelShader == NULL || ullShadowPixelShaderSizeBytes == 0 || pTextureResolver == NULL) return false;
	m_pRenderer = pRenderer;
	m_pTextureResolver = pTextureResolver;
	const unsigned char whitePixel[4] = { 255, 255, 255, 255 };
	RendererTextureCreateInfo textureInfo = {};
	textureInfo.ulWidth = 1;
	textureInfo.ulHeight = 1;
	textureInfo.ullInitialDataSizeBytes = sizeof(whitePixel);
	textureInfo.pInitialData = whitePixel;
	if (!m_pRenderer->CreateTexture(textureInfo, &m_xWhiteTexture))
	{
		Shutdown();
		return false;
	}
	const unsigned char flatNormalPixel[4] = { 128, 128, 255, 255 };
	textureInfo.pInitialData = flatNormalPixel;
	if (!m_pRenderer->CreateTexture(textureInfo, &m_xFlatNormalTexture))
	{
		Shutdown();
		return false;
	}
	RendererBufferCreateInfo bufferInfo = {};
	m_ullUniformAlignment = m_pRenderer->GetUniformBufferOffsetAlignment();
	if (m_ullUniformAlignment == 0)
	{
		Shutdown();
		return false;
	}
	m_ullConstantsCapacity = 4 * 1024 * 1024;
	bufferInfo.ullSizeBytes = m_ullConstantsCapacity;
	bufferInfo.ulUsageFlags = RENDERER_BUFFER_USAGE_UNIFORM | RENDERER_BUFFER_USAGE_DYNAMIC;
	if (!m_pRenderer->CreateBuffer(bufferInfo, &m_xConstantsBuffer))
	{
		Shutdown();
		return false;
	}
	RendererVertexAttribute attributes[5] = {};
	EngineRendererMesh::GetVertexAttributes(attributes, 5);
	for (uint32_t blend = 0; blend < 7; ++blend)
	{
		for (uint32_t cull = 0; cull < 2; ++cull)
		{
			RendererGraphicsPipelineCreateInfo pipelineInfo = {};
			pipelineInfo.pVertexShader = pVertexShader;
			pipelineInfo.ullVertexShaderSizeBytes = ullVertexShaderSizeBytes;
			pipelineInfo.pPixelShader = pPixelShader;
			pipelineInfo.ullPixelShaderSizeBytes = ullPixelShaderSizeBytes;
			pipelineInfo.pVertexAttributes = attributes;
			pipelineInfo.ulVertexAttributeCount = 5;
			pipelineInfo.ulVertexStrideBytes = EngineRendererMesh::GetVertexStrideBytes();
			pipelineInfo.eTopology = RENDERER_TOPOLOGY_TRIANGLE_LIST;
			pipelineInfo.ulDepthFlags = RENDERER_DEPTH_TEST | (blend == 0 ? RENDERER_DEPTH_WRITE : 0);
			pipelineInfo.eCullMode = cull == 0 ? RENDERER_CULL_BACK : RENDERER_CULL_NONE;
			pipelineInfo.eBlendMode = static_cast<RendererBlendMode>(blend);
			if (!m_pRenderer->CreateGraphicsPipeline(pipelineInfo, &m_axPipelines[blend * 2 + cull]))
			{
				Shutdown();
				return false;
			}
		}
	}
	for (uint32_t cull = 0; cull < 2; ++cull)
	{
		RendererGraphicsPipelineCreateInfo pipelineInfo = {};
		pipelineInfo.pVertexShader = pShadowVertexShader;
		pipelineInfo.ullVertexShaderSizeBytes = ullShadowVertexShaderSizeBytes;
		pipelineInfo.pPixelShader = pShadowPixelShader;
		pipelineInfo.ullPixelShaderSizeBytes = ullShadowPixelShaderSizeBytes;
		pipelineInfo.pVertexAttributes = attributes;
		pipelineInfo.ulVertexAttributeCount = 5;
		pipelineInfo.ulVertexStrideBytes = EngineRendererMesh::GetVertexStrideBytes();
		pipelineInfo.eTopology = RENDERER_TOPOLOGY_TRIANGLE_LIST;
		pipelineInfo.ulDepthFlags = RENDERER_DEPTH_TEST | RENDERER_DEPTH_WRITE;
		pipelineInfo.bDepthOnly = 1;
		pipelineInfo.eCullMode = cull == 0 ? RENDERER_CULL_BACK : RENDERER_CULL_NONE;
		if (!m_pRenderer->CreateGraphicsPipeline(pipelineInfo, &m_axPipelines[14 + cull]))
		{
			Shutdown();
			return false;
		}
	}
	return true;
}

bool EngineRendererBasicMaterialProvider::BeginRenderFrame()
{
	if (m_pRenderer == NULL || m_xConstantsBuffer.ulGeneration == 0 || m_ullUniformAlignment == 0) return false;
	m_ullConstantsOffset = 0;
	return true;
}

void EngineRendererBasicMaterialProvider::Shutdown()
{
	if (m_pRenderer != NULL)
	{
		for (uint32_t i = 0; i < 16; ++i)
		{
			if (m_axPipelines[i].ulGeneration != 0) m_pRenderer->DestroyGraphicsPipeline(m_axPipelines[i]);
			std::memset(&m_axPipelines[i], 0, sizeof(m_axPipelines[i]));
		}
		if (m_xConstantsBuffer.ulGeneration != 0) m_pRenderer->DestroyBuffer(m_xConstantsBuffer);
		if (m_xWhiteTexture.ulGeneration != 0) m_pRenderer->DestroyTexture(m_xWhiteTexture);
		if (m_xFlatNormalTexture.ulGeneration != 0) m_pRenderer->DestroyTexture(m_xFlatNormalTexture);
	}
	std::memset(&m_xConstantsBuffer, 0, sizeof(m_xConstantsBuffer));
	m_ullConstantsCapacity = 0;
	m_ullConstantsOffset = 0;
	m_ullUniformAlignment = 0;
	std::memset(&m_xWhiteTexture, 0, sizeof(m_xWhiteTexture));
	std::memset(&m_xFlatNormalTexture, 0, sizeof(m_xFlatNormalTexture));
	m_pTextureResolver = NULL;
	m_pRenderer = NULL;
}

bool EngineRendererBasicMaterialProvider::GetMaterialSortInfo(MODEL_RENDER_DATA* pModelData,
	ModelMaterialData* pMaterial, const float afLocalCenter[3], void* pDrawContext, bool bShadowPass,
	bool* pbTransparent, float* pfViewDepth)
{
	if (pMaterial == NULL || afLocalCenter == NULL || pDrawContext == NULL || pbTransparent == NULL || pfViewDepth == NULL)
		return false;
	if (pModelData == NULL || pModelData->pSkeleton != NULL ||
		pModelData->bModelType == ASSETTYPE_KEYFRAME_ANIMATION) return false;
	*pbTransparent = false;
	*pfViewDepth = 0.0f;
	if (bShadowPass) return true;
	const EngineRendererBasicMaterialDrawContext* pContext =
		static_cast<const EngineRendererBasicMaterialDrawContext*>(pDrawContext);
	if (pContext->pWorld == NULL || pContext->pView == NULL) return false;
	const ENGINEMATRIX& world = *pContext->pWorld;
	const ENGINEMATRIX& view = *pContext->pView;
	const float worldX = afLocalCenter[0] * world._11 + afLocalCenter[1] * world._21 + afLocalCenter[2] * world._31 + world._41;
	const float worldY = afLocalCenter[0] * world._12 + afLocalCenter[1] * world._22 + afLocalCenter[2] * world._32 + world._42;
	const float worldZ = afLocalCenter[0] * world._13 + afLocalCenter[1] * world._23 + afLocalCenter[2] * world._33 + world._43;
	*pfViewDepth = worldX * view._13 + worldY * view._23 + worldZ * view._33 + view._43;
	*pbTransparent = pMaterial->GetBlendType() != ModelMaterialData::NONE;
	return true;
}

bool EngineRendererBasicMaterialProvider::ResolvePipeline(MODEL_RENDER_DATA* pModelData, ModelMaterialData* pMaterial,
	uint32_t ulMaterialId, bool bShadowPass, RendererPipelineHandle* pPipeline, bool* pbSkip)
{
	(void)pModelData;
	(void)ulMaterialId;
	if (pPipeline == NULL || pbSkip == NULL || m_pRenderer == NULL) return false;
	*pbSkip = false;
	if (pMaterial == NULL) return false;
	if (bShadowPass)
	{
		if (pMaterial->IsActiveGlass() || (pMaterial->GetBlendType() != ModelMaterialData::NONE &&
			pMaterial->GetBlendType() != ModelMaterialData::ALPHABLEND &&
			pMaterial->GetBlendType() != ModelMaterialData::ALPHABLEND_NOCUTOFF))
		{
			*pbSkip = true;
			return true;
		}
		const uint32_t cull = pMaterial->IsDoubledSided() ? 1 : 0;
		*pPipeline = m_axPipelines[14 + cull];
		return pPipeline->ulGeneration != 0;
	}
	uint32_t blend = 0;
	switch (pMaterial->GetBlendType())
	{
	case ModelMaterialData::NONE:
		blend = 0;
		break;
	case ModelMaterialData::ALPHABLEND:
	case ModelMaterialData::ALPHABLEND_NOCUTOFF:
		blend = 1;
		break;
	case ModelMaterialData::ADDITIVE_ALPHA:
		blend = 2;
		break;
	case ModelMaterialData::SUBTRACTIVE_ALPHA:
		blend = 3;
		break;
	case ModelMaterialData::COLOURBLEND:
		blend = 4;
		break;
	case ModelMaterialData::ADDITIVE_COLOUR:
		blend = 5;
		break;
	case ModelMaterialData::SUBTRACTIVE_COLOUR:
		blend = 6;
		break;
	default:
		return false;
	}
	const uint32_t cull = pMaterial->IsDoubledSided() ? 1 : 0;
	*pPipeline = m_axPipelines[blend * 2 + cull];
	return pPipeline->ulGeneration != 0;
}

bool EngineRendererBasicMaterialProvider::BindMaterial(IRendererBackend* pRenderer, MODEL_RENDER_DATA* pModelData,
	ModelMaterialData* pMaterial, uint32_t ulMaterialId, void* pDrawContext)
{
	(void)pModelData;
	(void)ulMaterialId;
	if (pRenderer == NULL || pRenderer != m_pRenderer || pMaterial == NULL || pDrawContext == NULL ||
		m_pTextureResolver == NULL || m_xConstantsBuffer.ulGeneration == 0) return false;
	const EngineRendererBasicMaterialDrawContext* pContext =
		static_cast<const EngineRendererBasicMaterialDrawContext*>(pDrawContext);
	EngineRendererBasicMaterialConstants constants = {};
	const uint64_t remainder = m_ullConstantsOffset % m_ullUniformAlignment;
	const uint64_t constantsOffset = remainder == 0 ? m_ullConstantsOffset :
		m_ullConstantsOffset + (m_ullUniformAlignment - remainder);
	if (constantsOffset > m_ullConstantsCapacity || sizeof(constants) > m_ullConstantsCapacity - constantsOffset)
		return false;
	float fAlphaCutoff = pContext->fAlphaCutoff;
	if (pMaterial->GetBlendType() == ModelMaterialData::NONE) fAlphaCutoff = -1.0f;
	else if (pMaterial->GetBlendType() == ModelMaterialData::ALPHABLEND_NOCUTOFF) fAlphaCutoff = 1.0f / 255.0f;
	if (pContext->bShadowPass)
	{
		fAlphaCutoff = pMaterial->GetBlendType() == ModelMaterialData::NONE ? -1.0f :
			(pMaterial->GetBlendType() == ModelMaterialData::ALPHABLEND_NOCUTOFF ? 1.0f / 255.0f : 0.5f);
	}
	if (!EngineRendererBuildBasicMaterialConstants(pMaterial, pContext->pWorld, pContext->pNormalTransform,
		pContext->pView, pContext->pProjection, pContext->pLightViewProjection, pContext->pfAmbient, pContext->pfLightDirection,
		pContext->pfLightColor, fAlphaCutoff, &constants)) return false;
	constants.lightingEnabled = pContext->bEnableLighting ? 1.0f : 0.0f;
	constants.pointLightCount = static_cast<float>(pContext->ulPointLightCount < ENGINE_RENDERER_MAX_POINT_LIGHTS ?
		pContext->ulPointLightCount : ENGINE_RENDERER_MAX_POINT_LIGHTS);
	constants.spotLightCount = static_cast<float>(pContext->ulSpotLightCount < ENGINE_RENDERER_MAX_SPOT_LIGHTS ?
		pContext->ulSpotLightCount : ENGINE_RENDERER_MAX_SPOT_LIGHTS);
	for (uint32_t i = 0; pContext->pPointLights != NULL && i < static_cast<uint32_t>(constants.pointLightCount); ++i)
	{
		for (int axis = 0; axis < 3; ++axis)
		{
			constants.pointLightPositions[i][axis] = pContext->pPointLights[i].position[axis];
			constants.pointLightColors[i][axis] = pContext->pPointLights[i].color[axis];
		}
		constants.pointLightRanges[i / 4][i % 4] = pContext->pPointLights[i].rangeSquared;
	}
	for (uint32_t i = 0; pContext->pSpotLights != NULL && i < static_cast<uint32_t>(constants.spotLightCount); ++i)
	{
		for (int axis = 0; axis < 3; ++axis)
		{
			constants.spotLightPositions[i][axis] = pContext->pSpotLights[i].position[axis];
			constants.spotLightDirections[i][axis] = pContext->pSpotLights[i].direction[axis];
			constants.spotLightColors[i][axis] = pContext->pSpotLights[i].color[axis];
		}
		constants.spotLightRanges[i / 4][i % 4] = pContext->pSpotLights[i].range;
	}
	if (!pContext->bShadowPass)
	{
		for (int channel = 0; channel < 3; ++channel) constants.emissive[channel] += pContext->afEmissiveBoost[channel];
	}
	int nReliefSourceSize = 0;
	byte* pbReliefSource = pMaterial->GetReliefSource(&nReliefSourceSize);
	const bool hasReliefAsset = pMaterial->HasRelief() || (pbReliefSource != NULL && nReliefSourceSize > 0);
	const bool reliefEnabled = !pContext->bShadowPass && pContext->bEnableRelief && hasReliefAsset;
	if (reliefEnabled)
	{
		constants.reliefDepth = pMaterial->GetReliefDepth() * pContext->fReliefDepthScale;
		constants.reliefEnabled = 1.0f;
	}
	std::memcpy(constants.shadowAtlas, pContext->afShadowAtlas, sizeof(constants.shadowAtlas));
	constants.shadowParams[0] = pContext->fShadowDepthBias;
	constants.shadowParams[1] = pContext->fShadowStrength;
	constants.shadowParams[2] = !pContext->bShadowPass && pContext->bEnableShadows &&
		pContext->hShadowMapTarget.ulGeneration != 0 ? 1.0f : 0.0f;
	constants.shadowParams[3] = pContext->fShadowFloor;
	if (!m_pRenderer->UpdateBuffer(m_xConstantsBuffer, constantsOffset, &constants, sizeof(constants)) ||
		!m_pRenderer->SetUniformBuffer(m_xConstantsBuffer, constantsOffset, sizeof(constants))) return false;
	m_ullConstantsOffset = constantsOffset + sizeof(constants);
	RendererTextureHandle textures[RENDERER_TEXTURE_SLOT_COUNT];
	for (uint32_t slot = 0; slot < RENDERER_TEXTURE_SLOT_COUNT; ++slot) textures[slot] = m_xWhiteTexture;
	textures[2] = m_xFlatNormalTexture;
	const uint32_t engineSlots[] = { 0, 2, 3 };
	const int materialSlots[] = { DIFFUSEMAP, NORMALMAP, SPECULARMAP };
	for (uint32_t i = 0; i < 3; ++i)
	{
		if ( EngineRendererMaterialHasTextureAsset(pMaterial, materialSlots[i]) &&
			!m_pTextureResolver->ResolveMaterialTexture(pMaterial, materialSlots[i], false, &textures[engineSlots[i]]) ) return false;
	}
	if (reliefEnabled)
	{
		if ( !m_pTextureResolver->ResolveMaterialTexture(pMaterial, 0, true, &textures[6]) ) return false;
	}
	const RendererTextureFilter textureFilter = pModelData->xGlobalProperties.bNoFiltering == 1 ?
		RENDERER_TEXTURE_FILTER_POINT : RENDERER_TEXTURE_FILTER_LINEAR;
	for (uint32_t slot = 0; slot < RENDERER_TEXTURE_SLOT_COUNT; ++slot)
		if (!m_pRenderer->SetTexture(textures[slot], slot, textureFilter, RENDERER_TEXTURE_ADDRESS_WRAP)) return false;
	if (!pContext->bShadowPass && pContext->bEnableShadows && pContext->hShadowMapTarget.ulGeneration != 0 &&
		!m_pRenderer->SetRenderTargetDepthTexture(pContext->hShadowMapTarget, 5,
			RENDERER_TEXTURE_FILTER_POINT, RENDERER_TEXTURE_ADDRESS_CLAMP)) return false;
	return true;
}

EngineRendererModel::EngineRendererModel()
	: m_pRenderer(NULL)
	, m_pSourceMesh(NULL)
{
}

EngineRendererModel::~EngineRendererModel()
{
	Shutdown();
}

bool EngineRendererModel::Initialise(IRendererBackend* pRenderer, MODEL_RENDER_DATA* pModelData)
{
	Shutdown();
	if (pRenderer == NULL || pModelData == NULL || pModelData->pxBaseMesh == NULL ||
		pModelData->pSkinnedModel != NULL ||
		(pModelData->bModelType != ASSETTYPE_STATIC_MESH && pModelData->bModelType != ASSETTYPE_KEYFRAME_ANIMATION)) return false;
	if (!m_xMesh.Initialise(pRenderer, pModelData->pxBaseMesh)) return false;
	m_pRenderer = pRenderer;
	m_pSourceMesh = pModelData->pxBaseMesh;
	return true;
}

void EngineRendererModel::Shutdown()
{
	m_xMesh.Shutdown();
	m_pRenderer = NULL;
	m_pSourceMesh = NULL;
}

bool EngineRendererModel::Draw(MODEL_RENDER_DATA* pModelData,
	EngineRendererMaterialProvider* pMaterialProvider, void* pDrawContext, bool bShadowPass, bool bRefreshVertices)
{
	if (pMaterialProvider == NULL || !Prepare(pModelData, bRefreshVertices)) return false;
	struct SubsetDrawOrder
	{
		uint32_t ulSubset;
		bool bTransparent;
		float fViewDepth;
	};
	std::vector<SubsetDrawOrder> drawOrder;
	drawOrder.reserve(GetSubsetCount());
	bool canSortMaterials = true;
	for (uint32_t subset = 0; subset < GetSubsetCount(); ++subset)
	{
		SubsetDrawOrder item = { subset, false, 0.0f };
		if (!GetSubsetSortInfo(pModelData, pMaterialProvider, subset, pDrawContext, bShadowPass,
			&item.bTransparent, &item.fViewDepth)) canSortMaterials = false;
		drawOrder.push_back(item);
	}
	if (canSortMaterials && !bShadowPass)
	{
		std::stable_sort(drawOrder.begin(), drawOrder.end(), [](const SubsetDrawOrder& left, const SubsetDrawOrder& right)
		{
			if (left.bTransparent != right.bTransparent) return !left.bTransparent;
			if (left.bTransparent && left.fViewDepth != right.fViewDepth) return left.fViewDepth > right.fViewDepth;
			return left.ulSubset < right.ulSubset;
		});
	}
	for (std::vector<SubsetDrawOrder>::const_iterator it = drawOrder.begin(); it != drawOrder.end(); ++it)
	{
		if (!DrawSubset(pModelData, pMaterialProvider, it->ulSubset, pDrawContext, bShadowPass)) return false;
	}
	return true;
}

bool EngineRendererModel::Prepare(MODEL_RENDER_DATA* pModelData, bool bRefreshVertices)
{
	if (m_pRenderer == NULL || pModelData == NULL || pModelData->pxBaseMesh != m_pSourceMesh ||
		pModelData->pSkinnedModel != NULL) return false;
#ifdef ANTIQUE_RENDERER_SAMPLE
	return !bRefreshVertices || m_xMesh.UpdateVertices(pModelData->pxBaseMesh);
#else
	if (pModelData->pSkeleton != NULL) pModelData->pSkeleton->UpdateAndSkin(pModelData, mulLastRenderingTick);
	if (pModelData->bModelType == ASSETTYPE_KEYFRAME_ANIMATION)
	{
		if (pModelData->xAnimationState.ulLastFrameTick == 0)
		{
			pModelData->xAnimationState.ulLastFrameTick = mulLastRenderingTick;
			pModelData->xAnimationState.ulNextFrameTick = mulLastRenderingTick + 300;
			pModelData->xAnimationState.uwAnimNextFrame = 1;
		}
		ModelRenderKeyframeAnimationGenerateBaseMesh(pModelData, mulLastRenderingTick);
		return m_xMesh.UpdateVertices(pModelData->pxBaseMesh);
	}
	if (pModelData->pSkeleton != NULL) return m_xMesh.UpdateVertices(pModelData->pxBaseMesh);
	return !bRefreshVertices || m_xMesh.UpdateVertices(pModelData->pxBaseMesh);
#endif
}

uint32_t EngineRendererModel::GetSubsetCount() const
{
	return m_pRenderer != NULL ? m_xMesh.GetSubsetCount() : 0;
}

uint32_t EngineRendererModel::GetSubsetMaterialId(uint32_t ulSubset) const
{
	return m_pRenderer != NULL ? m_xMesh.GetSubsetMaterialId(ulSubset) : (std::numeric_limits<uint32_t>::max)();
}

bool EngineRendererModel::GetSubsetSortInfo(MODEL_RENDER_DATA* pModelData,
	EngineRendererMaterialProvider* pMaterialProvider, uint32_t ulSubset, void* pDrawContext,
	bool bShadowPass, bool* pbTransparent, float* pfViewDepth) const
{
	if (m_pRenderer == NULL || pModelData == NULL || pMaterialProvider == NULL ||
		ulSubset >= m_xMesh.GetSubsetCount() || pbTransparent == NULL || pfViewDepth == NULL) return false;
	const uint32_t materialId = m_xMesh.GetSubsetMaterialId(ulSubset);
	ModelMaterialData* material = FindRendererModelMaterial(pModelData, static_cast<int>(materialId));
	float center[3];
	return m_xMesh.GetSubsetCenter(ulSubset, center) &&
		pMaterialProvider->GetMaterialSortInfo(pModelData, material, center, pDrawContext,
			bShadowPass, pbTransparent, pfViewDepth);
}

bool EngineRendererModel::DrawSubset(MODEL_RENDER_DATA* pModelData,
	EngineRendererMaterialProvider* pMaterialProvider, uint32_t ulSubset, void* pDrawContext, bool bShadowPass)
{
	if (m_pRenderer == NULL || pModelData == NULL || pMaterialProvider == NULL ||
		ulSubset >= m_xMesh.GetSubsetCount() || pDrawContext == NULL) return false;
	const uint32_t materialId = m_xMesh.GetSubsetMaterialId(ulSubset);
	ModelMaterialData* material = FindRendererModelMaterial(pModelData, static_cast<int>(materialId));
	RendererPipelineHandle pipeline = {};
	bool skip = false;
	if (!pMaterialProvider->ResolvePipeline(pModelData, material, materialId, bShadowPass, &pipeline, &skip)) return false;
	if (skip) return true;
	return m_xMesh.BindSubset(pipeline, ulSubset) &&
		pMaterialProvider->BindMaterial(m_pRenderer, pModelData, material, materialId, pDrawContext) &&
		m_xMesh.DrawSubset(ulSubset);
}

EngineRendererSceneAdapter::EngineRendererSceneAdapter()
	: m_pRenderer(NULL)
	, m_pMaterialProvider(NULL)
{
}

EngineRendererSceneAdapter::~EngineRendererSceneAdapter()
{
	Shutdown();
}

bool EngineRendererSceneAdapter::Initialise(IRendererBackend* pRenderer,
	EngineRendererMaterialProvider* pMaterialProvider)
{
	Shutdown();
	if (pRenderer == NULL || pMaterialProvider == NULL) return false;
	m_pRenderer = pRenderer;
	m_pMaterialProvider = pMaterialProvider;
	return true;
}

void EngineRendererSceneAdapter::Shutdown()
{
	for (std::map<MODEL_RENDER_DATA*, EngineRendererModel*>::iterator it = m_xModels.begin();
		it != m_xModels.end(); ++it) delete it->second;
	m_xModels.clear();
	m_pRenderer = NULL;
	m_pMaterialProvider = NULL;
}

bool EngineRendererSceneAdapter::RegisterModel(MODEL_RENDER_DATA* pModelData)
{
	if (m_pRenderer == NULL || pModelData == NULL) return false;
	if (m_xModels.find(pModelData) != m_xModels.end()) return true;
	EngineRendererModel* pModel = new (std::nothrow) EngineRendererModel();
	if (pModel == NULL) return false;
	if (!pModel->Initialise(m_pRenderer, pModelData))
	{
		delete pModel;
		return false;
	}
	m_xModels.insert(std::make_pair(pModelData, pModel));
	return true;
}

void EngineRendererSceneAdapter::UnregisterModel(MODEL_RENDER_DATA* pModelData)
{
	std::map<MODEL_RENDER_DATA*, EngineRendererModel*>::iterator it = m_xModels.find(pModelData);
	if (it == m_xModels.end()) return;
	delete it->second;
	m_xModels.erase(it);
}

#ifndef ANTIQUE_RENDERER_SAMPLE
static MODEL_RENDER_DATA* EngineRendererSelectSceneLOD(const EngineRendererSceneModelDraw& draw,
	uint32_t* pulLODLevel)
{
	MODEL_RENDER_DATA* pModelData;
	MODEL_RENDER_DATA* pSelectedModelData;
	int nLODToUse;
	float fDistance;
	int nSelectedHandle = NOTFOUND;

	if (pulLODLevel != NULL) *pulLODLevel = 0;
	if (draw.nModelHandle < 0 || draw.nModelHandle >= MAX_MODELS_LOADED) return NULL;
	pModelData = &maxModelRenderData[draw.nModelHandle];
	pModelData->xStats.bLODUsed = 0;
	if (pModelData->pxBaseMesh == NULL || pModelData->xLodData.fHighDist == 0.0f ||
		draw.pWorldPosition == NULL || draw.pCameraPosition == NULL) return pModelData;

	nLODToUse = pModelData->bLODOverride;
	if (nLODToUse == 0)
	{
		fDistance = VectDist(draw.pWorldPosition, draw.pCameraPosition);
		if (fDistance > pModelData->xLodData.fHighDist)
			nLODToUse = fDistance > pModelData->xLodData.fMedDist ? 3 : 2;
		else
			nLODToUse = 1;
	}
	if (nLODToUse == 1) return pModelData;
	if (nLODToUse == 3)
	{
		if (pModelData->xLowLODAttachData.nModelHandle != NOTFOUND)
		{
			nSelectedHandle = pModelData->xLowLODAttachData.nModelHandle;
			pModelData->xStats.bLODUsed = 2;
			if (pulLODLevel != NULL) *pulLODLevel = 2;
			if (nSelectedHandle >= 0 && nSelectedHandle < MAX_MODELS_LOADED)
				maxModelRenderData[nSelectedHandle].xGlobalProperties.bNoFiltering = 1;
		}
		else if (pModelData->xMedLODAttachData.nModelHandle != NOTFOUND)
		{
			nSelectedHandle = pModelData->xMedLODAttachData.nModelHandle;
			pModelData->xStats.bLODUsed = 1;
			if (pulLODLevel != NULL) *pulLODLevel = 1;
		}
	}
	else if (nLODToUse == 2)
	{
		if (pModelData->xMedLODAttachData.nModelHandle != NOTFOUND)
		{
			nSelectedHandle = pModelData->xMedLODAttachData.nModelHandle;
			pModelData->xStats.bLODUsed = 1;
			if (pulLODLevel != NULL) *pulLODLevel = 1;
		}
		else if (pModelData->xLowLODAttachData.nModelHandle != NOTFOUND)
		{
			nSelectedHandle = pModelData->xLowLODAttachData.nModelHandle;
			pModelData->xStats.bLODUsed = 2;
			if (pulLODLevel != NULL) *pulLODLevel = 2;
			if (nSelectedHandle >= 0 && nSelectedHandle < MAX_MODELS_LOADED)
				maxModelRenderData[nSelectedHandle].xGlobalProperties.bNoFiltering = 1;
		}
	}
	if (nSelectedHandle == NOTFOUND || nSelectedHandle < 0 || nSelectedHandle >= MAX_MODELS_LOADED)
	{
		pModelData->xStats.bLODUsed = 0;
		if (pulLODLevel != NULL) *pulLODLevel = 0;
		return pModelData;
	}
	pSelectedModelData = &maxModelRenderData[nSelectedHandle];
	if (pSelectedModelData->pxBaseMesh != NULL) return pSelectedModelData;
	pModelData->xStats.bLODUsed = 0;
	if (pulLODLevel != NULL) *pulLODLevel = 0;
	return pModelData;
}
#endif

static int EngineRendererGetMaterialOnlySubset(uint32_t ulRenderFlags)
{
	if ((ulRenderFlags & RENDER_FLAGS_MATERIAL1_ONLY) != 0) return 0;
	if ((ulRenderFlags & RENDER_FLAGS_MATERIAL2_ONLY) != 0) return 1;
	if ((ulRenderFlags & RENDER_FLAGS_MATERIAL3_ONLY) != 0) return 2;
	if ((ulRenderFlags & RENDER_FLAGS_MATERIAL4_ONLY) != 0) return 3;
	return -1;
}

bool EngineRendererSceneAdapter::DrawModel(MODEL_RENDER_DATA* pModelData, void* pDrawContext,
	bool bShadowPass, bool bRefreshVertices)
{
	std::map<MODEL_RENDER_DATA*, EngineRendererModel*>::iterator it = m_xModels.find(pModelData);
	return m_pMaterialProvider != NULL && pDrawContext != NULL && it != m_xModels.end() &&
		it->second->Draw(pModelData, m_pMaterialProvider, pDrawContext, bShadowPass, bRefreshVertices);
}

bool EngineRendererSceneAdapter::DrawModels(const EngineRendererSceneModelDraw* pDraws,
	uint32_t ulDrawCount, bool bShadowPass, EngineRendererSceneDrawStats* pStats)
{
#ifdef ANTIQUE_RENDERER_SAMPLE
	(void)pDraws;
	(void)ulDrawCount;
	(void)bShadowPass;
	(void)pStats;
	return false;
#else
	if (m_pRenderer == NULL || m_pMaterialProvider == NULL || (ulDrawCount > 0 && pDraws == NULL)) return false;
	EngineRendererSceneDrawStats stats = {};
	stats.nLastOpaqueModelHandle = NOTFOUND;
	stats.nFirstTransparentModelHandle = NOTFOUND;
	stats.nLastTransparentModelHandle = NOTFOUND;
	stats.nLastSelectedLODModelHandle = NOTFOUND;
	struct SceneSubsetDraw
	{
		EngineRendererModel* pModel;
		MODEL_RENDER_DATA* pModelData;
		void* pDrawContext;
		uint32_t ulSubset;
		uint32_t ulModelOrder;
		int nRootModelHandle;
		bool bTransparent;
		float fViewDepth;
	};
	std::vector<SceneSubsetDraw> drawOrder;
	bool canSortScene = true;
	for (uint32_t modelOrder = 0; modelOrder < ulDrawCount; ++modelOrder)
	{
		const EngineRendererSceneModelDraw& draw = pDraws[modelOrder];
		if (draw.nModelHandle < 0 || draw.nModelHandle >= MAX_MODELS_LOADED || draw.pDrawContext == NULL) return false;
		uint32_t lodLevel = 0;
		MODEL_RENDER_DATA* modelData = EngineRendererSelectSceneLOD(draw, &lodLevel);
		if (modelData == NULL) return false;
		stats.nLastSelectedLODModelHandle = static_cast<int>(modelData - maxModelRenderData);
		if (lodLevel == 0) ++stats.ulHighLODModelCount;
		else if (lodLevel == 1) ++stats.ulMediumLODModelCount;
		else ++stats.ulLowLODModelCount;
		std::map<MODEL_RENDER_DATA*, EngineRendererModel*>::iterator found = m_xModels.find(modelData);
		if (found == m_xModels.end() || !found->second->Prepare(modelData, draw.bRefreshVertices)) return false;
		const int materialOnlySubset = EngineRendererGetMaterialOnlySubset(draw.ulRenderFlags);
		for (uint32_t subset = 0; subset < found->second->GetSubsetCount(); ++subset)
		{
			if (materialOnlySubset >= 0 && found->second->GetSubsetMaterialId(subset) !=
				static_cast<uint32_t>(materialOnlySubset)) continue;
			SceneSubsetDraw item = {};
			item.pModel = found->second;
			item.pModelData = modelData;
			item.pDrawContext = draw.pDrawContext;
			item.ulSubset = subset;
			item.ulModelOrder = modelOrder;
			item.nRootModelHandle = draw.nModelHandle;
			if (!found->second->GetSubsetSortInfo(modelData, m_pMaterialProvider, subset, draw.pDrawContext,
				bShadowPass, &item.bTransparent, &item.fViewDepth)) canSortScene = false;
			drawOrder.push_back(item);
		}
	}
	for (std::vector<SceneSubsetDraw>::const_iterator it = drawOrder.begin(); it != drawOrder.end(); ++it)
	{
		if (it->bTransparent) ++stats.ulTransparentSubsetCount;
		else ++stats.ulOpaqueSubsetCount;
	}
	if (canSortScene && !bShadowPass)
	{
		std::stable_sort(drawOrder.begin(), drawOrder.end(), [](const SceneSubsetDraw& left, const SceneSubsetDraw& right)
		{
			if (left.bTransparent != right.bTransparent) return !left.bTransparent;
			if (left.bTransparent && left.fViewDepth != right.fViewDepth) return left.fViewDepth > right.fViewDepth;
			if (left.ulModelOrder != right.ulModelOrder) return left.ulModelOrder < right.ulModelOrder;
			return left.ulSubset < right.ulSubset;
		});
		stats.bGlobalBlendOrderApplied = true;
	}
	else
	{
		std::stable_sort(drawOrder.begin(), drawOrder.end(), [](const SceneSubsetDraw& left, const SceneSubsetDraw& right)
		{
			if (left.ulModelOrder != right.ulModelOrder) return left.ulModelOrder < right.ulModelOrder;
			return left.ulSubset < right.ulSubset;
		});
	}
	for (std::vector<SceneSubsetDraw>::const_iterator it = drawOrder.begin(); it != drawOrder.end(); ++it)
	{
		if (it->bTransparent)
		{
			if (stats.nFirstTransparentModelHandle == NOTFOUND) stats.nFirstTransparentModelHandle = it->nRootModelHandle;
			stats.nLastTransparentModelHandle = it->nRootModelHandle;
		}
		else
		{
			stats.nLastOpaqueModelHandle = it->nRootModelHandle;
		}
		if (!it->pModel->DrawSubset(it->pModelData, m_pMaterialProvider, it->ulSubset,
			it->pDrawContext, bShadowPass)) return false;
	}
	if (pStats != NULL) *pStats = stats;
	return true;
#endif
}
