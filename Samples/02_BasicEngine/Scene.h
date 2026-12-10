#ifndef BASICENGINE_SAMPLE_SCENE_H
#define BASICENGINE_SAMPLE_SCENE_H

#ifdef BASICENGINE_RENDERER_INTEGRATION
#include "RendererIntegration.h"
#endif

extern bool gbRendererParityMode;
extern bool gbRendererParity3DOnly;
extern bool gbRendererParityInterface;
extern bool gbRendererParityInterfaceOnly;
extern bool gbRendererParityShadowReceiver;
extern char gszRendererParityModelPath[512];
extern float gfRendererParityCameraDistanceScale;
extern int gnRendererParityLODLevel;
#ifdef BASICENGINE_RENDERER_INTEGRATION
extern bool gbRendererBackendMode;
extern RendererBackendType geRendererBackendType;
#endif


extern void		SceneInitialise( void );

extern void		SceneUpdate( void );

extern void		SceneFree( void );


#endif // #ifndef BASICENGINE_SAMPLE_SCENE_H
