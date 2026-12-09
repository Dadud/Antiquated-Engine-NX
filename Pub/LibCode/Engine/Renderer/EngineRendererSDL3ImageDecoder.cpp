#include "EngineRendererSDL3ImageDecoder.h"

#ifdef ENGINE_RENDERER_USE_SDL3_IMAGE
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#endif
#ifdef ENGINE_RENDERER_USE_ENGINE_FILE_IO
#include <System.h>
#endif

#include <cstring>
#include <limits>

EngineRendererSDL3ImageDecoder::EngineRendererSDL3ImageDecoder()
	: m_pFileReadCallback( NULL )
	, m_pFileReadContext( NULL )
{
}

void EngineRendererSDL3ImageDecoder::SetFileReadCallback(FileReadCallback pCallback, void* pContext)
{
	m_pFileReadCallback = pCallback;
	m_pFileReadContext = pContext;
}

bool EngineRendererSDL3ImageDecoder::DecodeRGBA8(const byte* pbEncodedData, uint32_t ulEncodedSize,
	const char* szFilename, uint32_t* pulWidth, uint32_t* pulHeight, std::vector<unsigned char>* pPixels)
{
#ifdef ENGINE_RENDERER_USE_SDL3_IMAGE
SDL_IOStream* pInput;
SDL_Surface* pLoadedSurface;
SDL_Surface* pRGBASurface;
const unsigned char* pucSource;
unsigned char* pucDestination;
uint64_t ullBytesPerRow;
uint64_t ullRequiredBytes;
uint32_t ulRow;
std::vector<unsigned char> xFileData;
#ifdef ENGINE_RENDERER_USE_ENGINE_FILE_IO
BYTE* pbFileData;
int nFileSize;
#endif

	if ( pulWidth == NULL || pulHeight == NULL || pPixels == NULL )
	{
		return( false );
	}
	pInput = NULL;
#ifdef ENGINE_RENDERER_USE_ENGINE_FILE_IO
	pbFileData = NULL;
#endif
	if ( pbEncodedData != NULL )
	{
		if ( ulEncodedSize == 0 )	return( false );
		pInput = SDL_IOFromConstMem( pbEncodedData, ulEncodedSize );
	}
	else if ( szFilename != NULL && szFilename[0] != 0 )
	{
		if ( m_pFileReadCallback != NULL )
		{
			if ( !m_pFileReadCallback( m_pFileReadContext, szFilename, &xFileData ) || xFileData.empty() )	return( false );
			pInput = SDL_IOFromConstMem( xFileData.data(), xFileData.size() );
		}
		else
		{
#ifdef ENGINE_RENDERER_USE_ENGINE_FILE_IO
		pbFileData = SysFileAllocateAndLoad( szFilename, &nFileSize );
		if ( pbFileData != NULL && nFileSize > 0 )
		{
			pInput = SDL_IOFromConstMem( pbFileData, static_cast<size_t>( nFileSize ) );
		}
#else
		pInput = SDL_IOFromFile( szFilename, "rb" );
#endif
		}
	}
	if ( pInput == NULL )
	{
#ifdef ENGINE_RENDERER_USE_ENGINE_FILE_IO
		if ( szFilename != NULL )	SystemFree( pbFileData );
#endif
		return( false );
	}

	pLoadedSurface = IMG_Load_IO( pInput, true );
#ifdef ENGINE_RENDERER_USE_ENGINE_FILE_IO
	if ( szFilename != NULL )	SystemFree( pbFileData );
#endif
	if ( pLoadedSurface == NULL )	return( false );
	pRGBASurface = SDL_ConvertSurface( pLoadedSurface, SDL_PIXELFORMAT_RGBA32 );
	SDL_DestroySurface( pLoadedSurface );
	if ( pRGBASurface == NULL )	return( false );

	if ( pRGBASurface->w <= 0 || pRGBASurface->h <= 0 || pRGBASurface->pitch < 0 || pRGBASurface->pixels == NULL )
	{
		SDL_DestroySurface( pRGBASurface );
		return( false );
	}
	ullBytesPerRow = static_cast<uint64_t>( pRGBASurface->w ) * 4;
	ullRequiredBytes = ullBytesPerRow * static_cast<uint64_t>( pRGBASurface->h );
	if ( static_cast<uint64_t>( pRGBASurface->pitch ) < ullBytesPerRow ||
		ullRequiredBytes > static_cast<uint64_t>( (std::numeric_limits<size_t>::max)() ) )
	{
		SDL_DestroySurface( pRGBASurface );
		return( false );
	}
	pPixels->resize( static_cast<size_t>( ullRequiredBytes ) );
	pucSource = static_cast<const unsigned char*>( pRGBASurface->pixels );
	pucDestination = pPixels->data();
	for ( ulRow = 0; ulRow < static_cast<uint32_t>( pRGBASurface->h ); ulRow++ )
	{
		std::memcpy( pucDestination + ( static_cast<size_t>( ulRow ) * static_cast<size_t>( ullBytesPerRow ) ),
			pucSource + ( static_cast<size_t>( ulRow ) * static_cast<size_t>( pRGBASurface->pitch ) ),
			static_cast<size_t>( ullBytesPerRow ) );
	}
	*pulWidth = static_cast<uint32_t>( pRGBASurface->w );
	*pulHeight = static_cast<uint32_t>( pRGBASurface->h );
	SDL_DestroySurface( pRGBASurface );
	return( true );
#else
	(void)pbEncodedData;
	(void)ulEncodedSize;
	(void)szFilename;
	(void)pulWidth;
	(void)pulHeight;
	(void)pPixels;
	return( false );
#endif
}
