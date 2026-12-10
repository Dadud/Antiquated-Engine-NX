#ifndef BASICENGINE_RENDERER_INTEGRATION_H
#define BASICENGINE_RENDERER_INTEGRATION_H

#include "../../Pub/LibCode/Renderer/IRendererBackend.h"

bool RendererIntegrationInitialise(void* window, RendererBackendType backendType, const char* modelPath);
void RendererIntegrationShutdown();
void RendererIntegrationResize(uint32_t width, uint32_t height);
bool RendererIntegrationDraw();
bool RendererIntegrationDrawLegacyInterfaceFixture();

#endif // BASICENGINE_RENDERER_INTEGRATION_H
