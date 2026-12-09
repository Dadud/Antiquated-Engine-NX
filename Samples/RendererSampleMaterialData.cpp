#include <StandardDef.h>
#include <Engine.h>
#include <Rendering.h>
#include "../Pub/LibCode/Engine/ModelMaterialData.h"

// Standalone renderer target shim: mirrors ModelMaterialData's defaults without linking its D3D9-coupled implementation.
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
	, m_hReliefTexture(NOTFOUND)
	, m_fReliefDepth(0.0f)
	, m_nReliefTextureWidth(0)
	, m_nReliefTextureHeight(0)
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
}

MATERIAL_COLOUR ModelMaterialData::GetColour(eCOLOUR_CHANNELS channel)
{
	return m_aColours[channel];
}

bool ModelMaterialData::IsActiveGlass(void)
{
	return m_nSurfaceType == SURFACE_GLASS;
}
