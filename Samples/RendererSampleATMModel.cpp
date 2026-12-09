#include "RendererSampleATMModel.h"

#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include <zlib.h>

struct RendererSampleATMChunk
{
	const unsigned char* pbData;
	uint32_t ulCount;
	uint32_t ulElementSize;
};

static uint16_t RendererSampleATMReadU16(const unsigned char* pbData)
{
	return static_cast<uint16_t>(pbData[0] | (static_cast<uint16_t>(pbData[1]) << 8));
}

static uint32_t RendererSampleATMReadU32(const unsigned char* pbData)
{
	return static_cast<uint32_t>(pbData[0]) | (static_cast<uint32_t>(pbData[1]) << 8) |
		(static_cast<uint32_t>(pbData[2]) << 16) | (static_cast<uint32_t>(pbData[3]) << 24);
}

static float RendererSampleATMReadFloat(const unsigned char* pbData)
{
	const uint32_t value = RendererSampleATMReadU32(pbData);
	float result;
	std::memcpy(&result, &value, sizeof(result));
	return result;
}

static bool RendererSampleATMGetChunk(const RendererSampleATMChunk* pChunks, uint32_t ulId,
	RendererSampleATMChunk* pChunk)
{
	if ( ulId >= 0x23 || pChunks[ulId].pbData == NULL ) return false;
	*pChunk = pChunks[ulId];
	return true;
}

static void RendererSampleATMNormalise(VECT* pxVector, const VECT* pxFallback)
{
	const float length = std::sqrt(pxVector->x * pxVector->x + pxVector->y * pxVector->y + pxVector->z * pxVector->z);
	if ( length > 0.000001f )
	{
		pxVector->x /= length;
		pxVector->y /= length;
		pxVector->z /= length;
	}
	else
	{
		*pxVector = *pxFallback;
	}
}

bool RendererSampleLoadStaticATMModel(const unsigned char* pbFileData, size_t fileSize,
	EngineMesh* pMesh, MODEL_RENDER_DATA* pModelData, ModelMaterialData* pMaterials, uint32_t ulMaterialCapacity)
{
std::vector<unsigned char> uncompressedData;
const unsigned char* pbModelData;
size_t modelDataSize;
size_t offset;
uint32_t ulFileVersion;
uint32_t ulHeaderSize;
uint32_t ulChunkHeaderSize;
uint32_t ulUncompressedSize;
RendererSampleATMChunk chunks[0x23] = {};
uint64_t chunkBytes;
uint32_t ulChunkId;
uint32_t ulChunkCount;
uint32_t ulChunkElementSize;
RendererSampleATMChunk positionsChunk = {};
RendererSampleATMChunk normalsChunk = {};
RendererSampleATMChunk coloursChunk = {};
RendererSampleATMChunk uvChunk = {};
RendererSampleATMChunk indicesChunk = {};
RendererSampleATMChunk attributesChunk = {};
RendererSampleATMChunk compressedPositionsChunk = {};
RendererSampleATMChunk vertexKeyframesChunk = {};
RendererSampleATMChunk compressedUVChunk = {};
RendererSampleATMChunk materialChunk = {};
RendererSampleATMChunk basicChunk = {};
uint32_t ulVertexCount;
uint32_t ulFaceCount;
uint32_t ulMaterialCount;
uint32_t ulMaterialHeaderSize;
const unsigned char* pbMaterial;
ModelMaterialData* pMaterial;
uint32_t ulMaterialRecordSize = 92;
uint32_t ulMaterialTextures;
uint32_t ulIndexCount;
uint32_t ulVertex;
uint32_t ulFace;
uint32_t ulIndex;
uint32_t ulMaterialFlags;
uint32_t textureFilenameSizes[MAX_NUM_TEX_CHANNELS];
uint32_t textureDataSizes[MAX_NUM_TEX_CHANNELS];
uint32_t embeddedTextureCount;
const unsigned char* pbTexturePayload;
uint32_t ulMaterialIndex;
uint32_t ulMaterialPayloadOffset;
uint32_t ulMaterialAttrib;
uint32_t ulMaterialBlend;
float values[16];
MATERIAL_COLOUR colour;
std::vector<CUSTOMVERTEX> vertices;
std::vector<uint32_t> indices;
std::vector<uint32_t> attributes;
CUSTOMVERTEX* pMeshVertices;
unsigned char* pbMeshIndices;
unsigned char* pbMeshAttributes;
uint32_t value;
float range[3];
uint32_t ulPositionHeaderSize;
uint32_t ulCompressedVertexCount;
const unsigned char* pbCompressedVertex;
VECT fallbackNormal = { 0.0f, 0.0f, 1.0f };

	if ( pbFileData == NULL || pMesh == NULL || pModelData == NULL || pMaterials == NULL || ulMaterialCapacity == 0 || fileSize < 12 ) return false;
	if ( RendererSampleATMReadU16(pbFileData) != 0x923B ) return false;
	ulFileVersion = RendererSampleATMReadU16(pbFileData + 2);
	ulHeaderSize = pbFileData[4];
	ulChunkHeaderSize = pbFileData[5];
	if ( ( ulFileVersion != 1 && ulFileVersion != 2 ) || ulHeaderSize < 12 || ulHeaderSize > fileSize || ulChunkHeaderSize < 12 ) return false;
	ulUncompressedSize = RendererSampleATMReadU32(pbFileData + 8);
	if ( pbFileData[6] != 0 )
	{
		if ( ulUncompressedSize == 0 ) return false;
		uncompressedData.resize(ulUncompressedSize);
		uLongf outputSize = static_cast<uLongf>(ulUncompressedSize);
		if ( uncompress(uncompressedData.data(), &outputSize, pbFileData + ulHeaderSize,
			static_cast<uLong>(fileSize - ulHeaderSize)) != Z_OK || outputSize != ulUncompressedSize ) return false;
		pbModelData = uncompressedData.data();
		modelDataSize = uncompressedData.size();
	}
	else
	{
		pbModelData = pbFileData + ulHeaderSize;
		modelDataSize = fileSize - ulHeaderSize;
	}

	offset = 0;
	while ( offset + ulChunkHeaderSize <= modelDataSize )
	{
		const unsigned char* pbHeader = pbModelData + offset;
		if ( pbHeader[0] != 0x55 ) break;
		ulChunkId = RendererSampleATMReadU16(pbHeader + 2);
		if ( ulChunkId == 0xFF ) break;
		ulChunkCount = RendererSampleATMReadU32(pbHeader + 4);
		ulChunkElementSize = RendererSampleATMReadU32(pbHeader + 8);
		chunkBytes = static_cast<uint64_t>(ulChunkCount) * ulChunkElementSize;
		if ( chunkBytes > modelDataSize || offset + ulChunkHeaderSize > modelDataSize - static_cast<size_t>(chunkBytes) ) return false;
		if ( ulChunkId < 0x23 )
		{
			if ( chunks[ulChunkId].pbData != NULL ) return false;
			chunks[ulChunkId].pbData = pbHeader + ulChunkHeaderSize;
			chunks[ulChunkId].ulCount = ulChunkCount;
			chunks[ulChunkId].ulElementSize = ulChunkElementSize;
		}
		offset += ulChunkHeaderSize + static_cast<size_t>(chunkBytes);
		offset = (offset + 3) & ~static_cast<size_t>(3);
	}

	if ( !RendererSampleATMGetChunk(chunks, 0x06, &indicesChunk) ) return false;
	// This reader builds a static EngineMesh and must not silently drop production skinning data.
	if ( chunks[0x1C].pbData != NULL || chunks[0x1D].pbData != NULL || chunks[0x1E].pbData != NULL ) return false;
	const bool hasMaterialChunk = RendererSampleATMGetChunk(chunks, 0x19, &materialChunk);
	if ( !hasMaterialChunk && !RendererSampleATMGetChunk(chunks, 0x00, &basicChunk) ) return false;
	ulFaceCount = indicesChunk.ulCount;
	if ( ulFaceCount == 0 || indicesChunk.ulElementSize != 6 || ulFaceCount > (std::numeric_limits<uint32_t>::max)() / 3 ) return false;
	ulIndexCount = ulFaceCount * 3;
	if ( !RendererSampleATMGetChunk(chunks, 0x02, &positionsChunk) &&
		!RendererSampleATMGetChunk(chunks, 0x0C, &compressedPositionsChunk) &&
		!RendererSampleATMGetChunk(chunks, 0x09, &vertexKeyframesChunk) ) return false;
	if ( positionsChunk.pbData != NULL )
	{
		if ( positionsChunk.ulElementSize != 12 || positionsChunk.ulCount == 0 ) return false;
		ulVertexCount = positionsChunk.ulCount;
	}
	else if ( compressedPositionsChunk.pbData != NULL )
	{
		if ( compressedPositionsChunk.ulCount != 1 || compressedPositionsChunk.ulElementSize < 32 ) return false;
		ulPositionHeaderSize = RendererSampleATMReadU16(compressedPositionsChunk.pbData);
		ulCompressedVertexCount = RendererSampleATMReadU32(compressedPositionsChunk.pbData + 4);
		if ( ulPositionHeaderSize < 32 || ulPositionHeaderSize > compressedPositionsChunk.ulElementSize || ulCompressedVertexCount == 0 ||
			static_cast<uint64_t>(ulPositionHeaderSize) + static_cast<uint64_t>(ulCompressedVertexCount) * 6 > compressedPositionsChunk.ulElementSize ) return false;
		ulVertexCount = ulCompressedVertexCount;
	}
	else
	{
		if ( vertexKeyframesChunk.ulCount == 0 || vertexKeyframesChunk.ulElementSize < sizeof(float) * 3 ||
			vertexKeyframesChunk.ulElementSize % (sizeof(float) * 3) != 0 ) return false;
		ulVertexCount = vertexKeyframesChunk.ulCount;
	}
	if ( ulVertexCount >= 65536 ) return false;
	RendererSampleATMGetChunk(chunks, 0x03, &normalsChunk);
	RendererSampleATMGetChunk(chunks, 0x04, &coloursChunk);
	if ( !RendererSampleATMGetChunk(chunks, 0x05, &uvChunk) ) RendererSampleATMGetChunk(chunks, 0x0B, &compressedUVChunk);
	RendererSampleATMGetChunk(chunks, 0x1A, &attributesChunk);
	if ( normalsChunk.pbData != NULL && (normalsChunk.ulCount < ulVertexCount || normalsChunk.ulElementSize != 12) ) return false;
	if ( coloursChunk.pbData != NULL && (coloursChunk.ulCount < ulVertexCount || coloursChunk.ulElementSize != 4) ) return false;
	if ( uvChunk.pbData != NULL && (uvChunk.ulCount < ulVertexCount || uvChunk.ulElementSize != 8) ) return false;
	if ( compressedUVChunk.pbData != NULL && (compressedUVChunk.ulCount < ulVertexCount || compressedUVChunk.ulElementSize != 2) ) return false;
	if ( attributesChunk.pbData != NULL && (attributesChunk.ulCount < ulFaceCount || attributesChunk.ulElementSize != 1) ) return false;

	if ( hasMaterialChunk )
	{
		if ( materialChunk.ulCount != 1 || materialChunk.ulElementSize < 4 + ulMaterialRecordSize ) return false;
		ulMaterialCount = materialChunk.pbData[0];
		ulMaterialHeaderSize = materialChunk.pbData[1];
		if ( ulMaterialCount == 0 || ulMaterialCount > ulMaterialCapacity || ulMaterialHeaderSize < 4 ||
			static_cast<uint64_t>(ulMaterialHeaderSize) + static_cast<uint64_t>(ulMaterialCount) * ulMaterialRecordSize > materialChunk.ulElementSize ) return false;
	}
	else
	{
		if ( basicChunk.ulCount != 1 || basicChunk.ulElementSize < 2 ) return false;
		ulMaterialHeaderSize = 0;
		ulMaterialCount = basicChunk.pbData[1];
		if ( ulMaterialCount == 0 ) ulMaterialCount = 1;
		if ( ulMaterialCount > ulMaterialCapacity ) return false;
	}
	ulMaterialPayloadOffset = ulMaterialHeaderSize + ulMaterialCount * ulMaterialRecordSize;
	for ( ulMaterialIndex = 0; ulMaterialIndex < ulMaterialCount; ulMaterialIndex++ )
	{
		pMaterial = &pMaterials[ulMaterialIndex];
		for ( int channel = 0; channel < MAX_NUM_TEX_CHANNELS; channel++ ) pMaterial->RemoveTexture(channel);
		pMaterial->SetNext(ulMaterialIndex + 1 < ulMaterialCount ? &pMaterials[ulMaterialIndex + 1] : NULL);
		if ( hasMaterialChunk )
		{
			pbMaterial = materialChunk.pbData + ulMaterialHeaderSize + ulMaterialIndex * ulMaterialRecordSize;
			ulMaterialAttrib = pbMaterial[64];
			ulMaterialTextures = pbMaterial[65];
			ulMaterialBlend = pbMaterial[66];
			ulMaterialFlags = pbMaterial[67];
			if ( ulMaterialAttrib >= ulMaterialCount || ulMaterialTextures > MAX_NUM_TEX_CHANNELS || ulMaterialBlend >= ModelMaterialData::NUM_BLEND_TYPES ||
				pbMaterial[84] != 0 || pbMaterial[85] != 0 ) return false;
			for ( uint32_t previousMaterial = 0; previousMaterial < ulMaterialIndex; previousMaterial++ )
				if ( pMaterials[previousMaterial].GetAttrib() == static_cast<int>(ulMaterialAttrib) ) return false;
			for ( ulIndex = 0; ulIndex < 16; ulIndex++ ) values[ulIndex] = RendererSampleATMReadFloat(pbMaterial + ulIndex * 4);
			colour = { values[0], values[1], values[2], values[3] };
			pMaterial->SetColour(ModelMaterialData::DIFFUSE, &colour);
			colour = { values[4], values[5], values[6], values[7] };
			pMaterial->SetColour(ModelMaterialData::SPECULAR, &colour);
			colour = { values[8], values[9], values[10], values[11] };
			pMaterial->SetColour(ModelMaterialData::EMISSIVE, &colour);
			colour = { values[12], values[13], values[14], values[15] };
			pMaterial->SetColour(ModelMaterialData::AMBIENT, &colour);
			pMaterial->SetAttrib(static_cast<int>(ulMaterialAttrib));
			pMaterial->SetBlendType(static_cast<ModelMaterialData::eBLEND_TYPES>(ulMaterialBlend));
			pMaterial->SetActiveMaterialProperties((ulMaterialFlags & 0x1) != 0);
			pMaterial->SetDoubleSided((ulMaterialFlags & 0x2) != 0);
			pMaterial->SetMaterialPropertiesNightOnly((ulMaterialFlags & 0x4) != 0);
			pMaterial->SetSpecularPower(RendererSampleATMReadFloat(pbMaterial + 76));
			textureFilenameSizes[DIFFUSEMAP] = RendererSampleATMReadU32(pbMaterial + 68);
			textureDataSizes[DIFFUSEMAP] = RendererSampleATMReadU32(pbMaterial + 72);
			textureDataSizes[NORMALMAP] = RendererSampleATMReadU32(pbMaterial + 80);
			textureFilenameSizes[NORMALMAP] = pbMaterial[86];
			textureFilenameSizes[SPECULARMAP] = pbMaterial[87];
			textureDataSizes[SPECULARMAP] = RendererSampleATMReadU32(pbMaterial + 88);
			embeddedTextureCount = 0;
			for ( int channel = 0; channel < MAX_NUM_TEX_CHANNELS; ++channel )
			{
				if ( textureFilenameSizes[channel] == 0 && textureDataSizes[channel] == 0 ) continue;
				if ( textureFilenameSizes[channel] == 0 || textureDataSizes[channel] == 0 ||
					static_cast<uint64_t>(ulMaterialPayloadOffset) + textureFilenameSizes[channel] + textureDataSizes[channel] > materialChunk.ulElementSize ||
					textureDataSizes[channel] > static_cast<uint32_t>((std::numeric_limits<int>::max)()) ) return false;
				pbTexturePayload = materialChunk.pbData + ulMaterialPayloadOffset;
				std::string textureFilename(reinterpret_cast<const char*>(pbTexturePayload), textureFilenameSizes[channel]);
				const size_t filenameEnd = textureFilename.find('\0');
				if ( filenameEnd != std::string::npos ) textureFilename.resize(filenameEnd);
				if ( textureFilename.empty() ) return false;
				pMaterial->SetSourceData(channel, const_cast<unsigned char*>(pbTexturePayload + textureFilenameSizes[channel]),
					static_cast<int>(textureDataSizes[channel]));
				pMaterial->SetFilename(channel, textureFilename.c_str());
				pMaterial->SetIsEmbeddedTexture(channel, true);
				ulMaterialPayloadOffset += textureFilenameSizes[channel] + textureDataSizes[channel];
				embeddedTextureCount++;
			}
			if ( embeddedTextureCount != ulMaterialTextures ) return false;
		}
		else
		{
			pMaterial->SetAttrib(static_cast<int>(ulMaterialIndex));
			pMaterial->SetBlendType(ModelMaterialData::NONE);
		}
	}
	for ( ulFace = 0; ulFace < ulFaceCount; ulFace++ )
	{
		if ( attributesChunk.pbData != NULL && attributesChunk.pbData[ulFace] >= ulMaterialCount ) return false;
	}
	vertices.resize(ulVertexCount);
	indices.resize(ulIndexCount);
	attributes.resize(ulFaceCount, 0);
	for ( ulVertex = 0; ulVertex < ulVertexCount; ulVertex++ )
	{
		CUSTOMVERTEX& vertex = vertices[ulVertex];
		vertex = {};
		vertex.color = 0xFFFFFFFF;
		if ( positionsChunk.pbData != NULL )
		{
			vertex.position.x = RendererSampleATMReadFloat(positionsChunk.pbData + ulVertex * 12);
			vertex.position.y = RendererSampleATMReadFloat(positionsChunk.pbData + ulVertex * 12 + 4);
			vertex.position.z = RendererSampleATMReadFloat(positionsChunk.pbData + ulVertex * 12 + 8);
		}
		else
		{
			if ( compressedPositionsChunk.pbData != NULL )
			{
				const unsigned char* pbHeader = compressedPositionsChunk.pbData;
				pbCompressedVertex = pbHeader + ulPositionHeaderSize + ulVertex * 6;
				for ( int axis = 0; axis < 3; axis++ )
				{
					range[axis] = RendererSampleATMReadFloat(pbHeader + 20 + axis * 4) - RendererSampleATMReadFloat(pbHeader + 8 + axis * 4);
					const float fraction = static_cast<float>(RendererSampleATMReadU16(pbCompressedVertex + axis * 2)) / 65535.0f;
					(&vertex.position.x)[axis] = fraction * range[axis] + RendererSampleATMReadFloat(pbHeader + 8 + axis * 4);
				}
			}
			else
			{
				const unsigned char* pbFirstVertexFrame = vertexKeyframesChunk.pbData +
					static_cast<size_t>(ulVertex) * vertexKeyframesChunk.ulElementSize;
				vertex.position.x = RendererSampleATMReadFloat(pbFirstVertexFrame);
				vertex.position.y = RendererSampleATMReadFloat(pbFirstVertexFrame + 4);
				vertex.position.z = RendererSampleATMReadFloat(pbFirstVertexFrame + 8);
			}
		}
		if ( normalsChunk.pbData != NULL )
		{
			vertex.normal.x = RendererSampleATMReadFloat(normalsChunk.pbData + ulVertex * 12);
			vertex.normal.y = RendererSampleATMReadFloat(normalsChunk.pbData + ulVertex * 12 + 4);
			vertex.normal.z = RendererSampleATMReadFloat(normalsChunk.pbData + ulVertex * 12 + 8);
		}
		if ( coloursChunk.pbData != NULL ) vertex.color = RendererSampleATMReadU32(coloursChunk.pbData + ulVertex * 4);
		if ( uvChunk.pbData != NULL )
		{
			vertex.tu = RendererSampleATMReadFloat(uvChunk.pbData + ulVertex * 8);
			vertex.tv = RendererSampleATMReadFloat(uvChunk.pbData + ulVertex * 8 + 4);
		}
		else if ( compressedUVChunk.pbData != NULL )
		{
			vertex.tu = static_cast<float>(compressedUVChunk.pbData[ulVertex * 2]) / 255.0f;
			vertex.tv = static_cast<float>(compressedUVChunk.pbData[ulVertex * 2 + 1]) / 255.0f;
		}
	}
	for ( ulFace = 0; ulFace < ulFaceCount; ulFace++ )
	{
		for ( ulIndex = 0; ulIndex < 3; ulIndex++ )
		{
			value = RendererSampleATMReadU16(indicesChunk.pbData + ulFace * 6 + ulIndex * 2);
			if ( value >= ulVertexCount ) return false;
			indices[ulFace * 3 + ulIndex] = value;
		}
		if ( attributesChunk.pbData != NULL ) attributes[ulFace] = attributesChunk.pbData[ulFace];
	}
	for ( ulFace = 0; ulFace < ulFaceCount; ulFace++ )
	{
		CUSTOMVERTEX& a = vertices[indices[ulFace * 3]];
		CUSTOMVERTEX& b = vertices[indices[ulFace * 3 + 1]];
		CUSTOMVERTEX& c = vertices[indices[ulFace * 3 + 2]];
		const VECT edge1 = { b.position.x - a.position.x, b.position.y - a.position.y, b.position.z - a.position.z };
		const VECT edge2 = { c.position.x - a.position.x, c.position.y - a.position.y, c.position.z - a.position.z };
		const VECT faceNormal = { edge1.y * edge2.z - edge1.z * edge2.y, edge1.z * edge2.x - edge1.x * edge2.z,
			edge1.x * edge2.y - edge1.y * edge2.x };
		if ( normalsChunk.pbData == NULL )
		{
			for ( ulIndex = 0; ulIndex < 3; ulIndex++ )
			{
				CUSTOMVERTEX& vertex = vertices[indices[ulFace * 3 + ulIndex]];
				vertex.normal.x += faceNormal.x; vertex.normal.y += faceNormal.y; vertex.normal.z += faceNormal.z;
			}
		}
		const float du1 = b.tu - a.tu;
		const float dv1 = b.tv - a.tv;
		const float du2 = c.tu - a.tu;
		const float dv2 = c.tv - a.tv;
		const float determinant = du1 * dv2 - du2 * dv1;
		if ( std::fabs(determinant) > 0.000001f )
		{
			const float reciprocal = 1.0f / determinant;
			const VECT tangent = { (edge1.x * dv2 - edge2.x * dv1) * reciprocal,
				(edge1.y * dv2 - edge2.y * dv1) * reciprocal, (edge1.z * dv2 - edge2.z * dv1) * reciprocal };
			for ( ulIndex = 0; ulIndex < 3; ulIndex++ )
			{
				CUSTOMVERTEX& vertex = vertices[indices[ulFace * 3 + ulIndex]];
				vertex.tangent.x += tangent.x; vertex.tangent.y += tangent.y; vertex.tangent.z += tangent.z;
			}
		}
	}
	for ( ulVertex = 0; ulVertex < ulVertexCount; ulVertex++ )
	{
		CUSTOMVERTEX& vertex = vertices[ulVertex];
		RendererSampleATMNormalise(&vertex.normal, &fallbackNormal);
		const float projection = vertex.normal.x * vertex.tangent.x + vertex.normal.y * vertex.tangent.y + vertex.normal.z * vertex.tangent.z;
		vertex.tangent.x -= vertex.normal.x * projection;
		vertex.tangent.y -= vertex.normal.y * projection;
		vertex.tangent.z -= vertex.normal.z * projection;
		RendererSampleATMNormalise(&vertex.tangent, &fallbackNormal);
	}

	pMesh->Create(static_cast<int>(ulFaceCount), static_cast<int>(ulVertexCount), 0);
	pMeshVertices = NULL;
	pMesh->LockVertexBuffer(0, reinterpret_cast<unsigned char**>(&pMeshVertices));
	if ( pMeshVertices == NULL )
	{
		pMesh->Release();
		return false;
	}
	std::memcpy(pMeshVertices, vertices.data(), vertices.size() * sizeof(CUSTOMVERTEX));
	pMesh->UnlockVertexBuffer();
	pbMeshIndices = NULL;
	pMesh->LockIndexBuffer(0, &pbMeshIndices);
	if ( pbMeshIndices == NULL )
	{
		pMesh->Release();
		return false;
	}
	for ( ulIndex = 0; ulIndex < ulIndexCount; ulIndex++ )
	{
		const uint16_t index = static_cast<uint16_t>(indices[ulIndex]);
		std::memcpy(pbMeshIndices + ulIndex * sizeof(index), &index, sizeof(index));
	}
	pMesh->UnlockIndexBuffer();
	pbMeshAttributes = NULL;
	pMesh->LockAttributeBuffer(0, &pbMeshAttributes);
	if ( pbMeshAttributes == NULL )
	{
		pMesh->Release();
		return false;
	}
	std::memcpy(pbMeshAttributes, attributes.data(), attributes.size() * sizeof(uint32_t));
	pMesh->UnlockAttributeBuffer();

	pModelData->pxBaseMesh = pMesh;
	pModelData->pMaterialData = pMaterials;
	pModelData->bModelType = ASSETTYPE_STATIC_MESH;
	pModelData->xStats.nNumVertices = static_cast<int>(ulVertexCount);
	pModelData->xStats.nNumIndices = static_cast<int>(ulIndexCount);
	pModelData->xStats.nNumMaterials = static_cast<int>(ulMaterialCount);
	return true;
}

bool RendererSampleLoadEmbeddedATMTexture(const unsigned char* pbFileData, size_t fileSize,
	ModelMaterialData* pMaterial)
{
	std::vector<unsigned char> uncompressedData;
	const unsigned char* pbModelData;
	size_t modelDataSize;
	size_t offset;
	uint32_t ulHeaderSize;
	uint32_t ulChunkHeaderSize;
	uint32_t ulUncompressedSize;
	uint32_t ulChunkId;
	uint32_t ulChunkCount;
	uint32_t ulChunkElementSize;
	uint64_t chunkBytes;
	uint32_t ulMaterialCount;
	uint32_t ulMaterialHeaderSize;
	const unsigned char* pbMaterial;
	const unsigned char* pbPayload;
	uint32_t ulFilenameSize;
	uint32_t ulImageSize;
	std::string filename;

	if ( pbFileData == NULL || pMaterial == NULL || fileSize < 12 || RendererSampleATMReadU16(pbFileData) != 0x923B ) return false;
	if ( RendererSampleATMReadU16(pbFileData + 2) != 1 ) return false;
	ulHeaderSize = pbFileData[4];
	ulChunkHeaderSize = pbFileData[5];
	if ( ulHeaderSize < 12 || ulHeaderSize > fileSize || ulChunkHeaderSize < 12 ) return false;
	ulUncompressedSize = RendererSampleATMReadU32(pbFileData + 8);
	if ( pbFileData[6] != 0 )
	{
		if ( ulUncompressedSize == 0 ) return false;
		uncompressedData.resize(ulUncompressedSize);
		uLongf outputSize = static_cast<uLongf>(ulUncompressedSize);
		if ( uncompress(uncompressedData.data(), &outputSize, pbFileData + ulHeaderSize,
			static_cast<uLong>(fileSize - ulHeaderSize)) != Z_OK || outputSize != ulUncompressedSize ) return false;
		pbModelData = uncompressedData.data();
		modelDataSize = uncompressedData.size();
	}
	else
	{
		pbModelData = pbFileData + ulHeaderSize;
		modelDataSize = fileSize - ulHeaderSize;
	}

	for ( offset = 0; offset + ulChunkHeaderSize <= modelDataSize; )
	{
		const unsigned char* pbChunkHeader = pbModelData + offset;
		if ( pbChunkHeader[0] != 0x55 ) return false;
		ulChunkId = RendererSampleATMReadU16(pbChunkHeader + 2);
		ulChunkCount = RendererSampleATMReadU32(pbChunkHeader + 4);
		ulChunkElementSize = RendererSampleATMReadU32(pbChunkHeader + 8);
		chunkBytes = static_cast<uint64_t>(ulChunkCount) * ulChunkElementSize;
		if ( chunkBytes > modelDataSize || offset + ulChunkHeaderSize > modelDataSize - static_cast<size_t>(chunkBytes) ) return false;
		if ( ulChunkId == 0x19 && ulChunkCount == 1 && ulChunkElementSize >= 4 )
		{
			pbMaterial = pbChunkHeader + ulChunkHeaderSize;
			ulMaterialCount = pbMaterial[0];
			ulMaterialHeaderSize = pbMaterial[1];
			if ( ulMaterialCount == 0 || ulMaterialHeaderSize < 4 ||
				static_cast<uint64_t>(ulMaterialHeaderSize) + static_cast<uint64_t>(ulMaterialCount) * 92 > ulChunkElementSize ) return false;
			pbMaterial += ulMaterialHeaderSize;
			pbPayload = pbMaterial + ulMaterialCount * 92;
			ulFilenameSize = RendererSampleATMReadU32(pbMaterial + 68);
			ulImageSize = RendererSampleATMReadU32(pbMaterial + 72);
			if ( ulFilenameSize == 0 || ulImageSize == 0 || ulImageSize > (std::numeric_limits<int>::max)() ||
				static_cast<uint64_t>(ulMaterialHeaderSize) + static_cast<uint64_t>(ulMaterialCount) * 92 +
				ulFilenameSize + ulImageSize > ulChunkElementSize ) return false;
			filename.assign(reinterpret_cast<const char*>(pbPayload), ulFilenameSize);
			const size_t terminator = filename.find('\0');
			if ( terminator != std::string::npos ) filename.resize(terminator);
			pMaterial->SetSourceData(DIFFUSEMAP, const_cast<unsigned char*>(pbPayload + ulFilenameSize), static_cast<int>(ulImageSize));
			pMaterial->SetFilename(DIFFUSEMAP, filename.c_str());
			pMaterial->SetIsEmbeddedTexture(DIFFUSEMAP, true);
			return true;
		}
		offset += ulChunkHeaderSize + static_cast<size_t>(chunkBytes);
		offset = (offset + 3) & ~static_cast<size_t>(3);
	}
	return false;
}
