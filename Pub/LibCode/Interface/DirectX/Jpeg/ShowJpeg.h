#ifndef SHOW_JPEG_H
#define SHOW_JPEG_H


#ifdef __cplusplus
extern "C"				// All interfaces use a C-linkage
{
#endif
	

extern void ClearBufferedJpegs( void );
extern void	DrawBufferedJpegs( int layer );
extern void DrawPrimaryJpeg( void );

#ifdef __cplusplus
}
#endif

// Internal renderer integration helper; queues a surface at the requested Interface layer.
void DrawJpegDirect( int nLayer, IGRAPHICSSURFACE* pxTexture, int nX, int nY, int nWidth, int nHeight, int nFlags );

#endif
