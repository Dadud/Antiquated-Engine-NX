#include <StandardDef.h>
#include <Engine.h>
#include <Rendering.h>
#include "../Pub/LibCode/Engine/ModelMaterialData.h"

#include <cstdlib>
#include <cstring>

// Standalone renderer fixture: mirrors ModelMaterialData defaults and adds synthetic Engine texture IDs for the sample resolver.
ModelMaterialData::ModelMaterialData()
	: m_bMaterialPropertiesActive(false)
	, m_bMaterialPropertiesNightOnly(false)
	, m_nChannel(0)
	, m_xChannelEmissive({ 0.0f, 0.0f, 0.0f, 0.0f })
	, m_pNext(NULL)
	, m_nAttrib(0)
	, m_BlendType(NONE)
	, m_szMaterialName(NULL)
	, m_nCloneTextureMaterial(NOTFOUND)
	, m_specularPower(0.0f)
	, m_bDoubleSided(false)
	, m_nSurfaceType(SURFACE_NONE)
	, m_nPhysicsSurface(0)
	, m_hReliefTexture(106)
	, m_fReliefDepth(0.03f)
	, m_nReliefTextureWidth(2)
	, m_nReliefTextureHeight(2)
	, m_pReliefSource(NULL)
	, m_nReliefSourceSize(0)
{
	for (int i = 0; i < MAX_NUM_TEX_CHANNELS; ++i)
	{
		m_aTexChannels[i].mszFilename = NULL;
		m_aTexChannels[i].mhTexture = NOTFOUND;
		m_aTexChannels[i].m_nSizeOfSourceData = 0;
		m_aTexChannels[i].m_pSourceData = NULL;
		m_aTexChannels[i].m_bAllowOverrideTexture = true;
		m_aTexChannels[i].m_bEmbeddedTexture = false;
	}
	m_aTexChannels[DIFFUSEMAP].mhTexture = 100;
	m_aTexChannels[NORMALMAP].mhTexture = 102;
	m_aTexChannels[SPECULARMAP].mhTexture = 103;
	for (int i = 0; i < 7; ++i) m_afSurface[i] = 0.0f;
	for (int i = 0; i < NUM_COLOUR_CHANNELS; ++i)
		m_aColours[i] = { 0.0f, 0.0f, 0.0f, 0.0f };
	m_aColours[DIFFUSE] = { 1.0f, 1.0f, 1.0f, 1.0f };
	m_aColours[AMBIENT] = { 1.0f, 1.0f, 1.0f, 1.0f };
	m_aColours[SPECULAR].fAlpha = 1.0f;
	m_aColours[EMISSIVE].fAlpha = 1.0f;
}

ModelMaterialData::~ModelMaterialData()
{
	for (int i = 0; i < MAX_NUM_TEX_CHANNELS; ++i)
	{
		std::free(m_aTexChannels[i].mszFilename);
		std::free(m_aTexChannels[i].m_pSourceData);
	}
	std::free(m_pReliefSource);
}

MATERIAL_COLOUR ModelMaterialData::GetColour(eCOLOUR_CHANNELS channel)
{
	return m_aColours[channel];
}

void ModelMaterialData::SetColour(eCOLOUR_CHANNELS channel, const MATERIAL_COLOUR* pColor)
{
	if (pColor != NULL) m_aColours[channel] = *pColor;
}

bool ModelMaterialData::IsActiveGlass(void)
{
	return m_nSurfaceType == SURFACE_GLASS;
}

byte* ModelMaterialData::GetSourceData(int texnum, int* pnSize)
{
	if (pnSize != NULL) *pnSize = m_aTexChannels[texnum].m_nSizeOfSourceData;
	return m_aTexChannels[texnum].m_pSourceData;
}

void ModelMaterialData::SetSourceData(int texchannel, byte* pbData, int nDataSize)
{
	if (texchannel < 0 || texchannel >= MAX_NUM_TEX_CHANNELS || pbData == NULL || nDataSize <= 0) return;
	byte* pCopy = static_cast<byte*>(std::malloc(static_cast<size_t>(nDataSize)));
	if (pCopy == NULL) return;
	std::memcpy(pCopy, pbData, static_cast<size_t>(nDataSize));
	std::free(m_aTexChannels[texchannel].m_pSourceData);
	m_aTexChannels[texchannel].m_pSourceData = pCopy;
	m_aTexChannels[texchannel].m_nSizeOfSourceData = nDataSize;
}

void ModelMaterialData::SetFilename(int texnum, const char* szFilename)
{
	std::free(m_aTexChannels[texnum].mszFilename);
	m_aTexChannels[texnum].mszFilename = NULL;
	if (szFilename != NULL)
	{
		const size_t size = std::strlen(szFilename) + 1;
		m_aTexChannels[texnum].mszFilename = static_cast<char*>(std::malloc(size));
		if (m_aTexChannels[texnum].mszFilename != NULL)
			std::memcpy(m_aTexChannels[texnum].mszFilename, szFilename, size);
	}
}

void ModelMaterialData::RemoveTexture(int texnum)
{
	if (texnum < 0 || texnum >= MAX_NUM_TEX_CHANNELS) return;
	std::free(m_aTexChannels[texnum].mszFilename);
	std::free(m_aTexChannels[texnum].m_pSourceData);
	m_aTexChannels[texnum].mszFilename = NULL;
	m_aTexChannels[texnum].m_pSourceData = NULL;
	m_aTexChannels[texnum].m_nSizeOfSourceData = 0;
	m_aTexChannels[texnum].mhTexture = NOTFOUND;
	m_aTexChannels[texnum].m_bEmbeddedTexture = false;
	m_nCloneTextureMaterial = NOTFOUND;
}
