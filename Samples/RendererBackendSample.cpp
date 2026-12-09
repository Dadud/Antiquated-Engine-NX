#include <SDL3/SDL.h>

#include "../Pub/LibCode/Renderer/IRendererBackend.h"

#include <cstdio>
#include <cstring>

int main(int argc, char** argv)
{
	RendererBackendType backendType = RENDERER_BACKEND_VULKAN;
	if (argc > 1 && std::strcmp(argv[1], "dx12") == 0)
	{
		backendType = RENDERER_BACKEND_DX12;
	}
	else if (argc > 1 && std::strcmp(argv[1], "vulkan") != 0)
	{
		std::fprintf(stderr, "Usage: RendererBackendSample [vulkan|dx12]\n");
		return 2;
	}

	if (backendType == RENDERER_BACKEND_DX12)
	{
#if !defined(_WIN32)
		std::fprintf(stderr, "DX12 is only available on Windows.\n");
		return 2;
#endif
	}
	if (!SDL_Init(SDL_INIT_VIDEO))
	{
		std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
		return 1;
	}
	SDL_WindowFlags windowFlags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
	if (backendType == RENDERER_BACKEND_VULKAN) windowFlags |= SDL_WINDOW_VULKAN;
	SDL_Window* window = SDL_CreateWindow("Antiquated Engine Renderer", 960, 540, windowFlags);
	if (window == NULL)
	{
		std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
		SDL_Quit();
		return 1;
	}
	int width = 0;
	int height = 0;
	if (!SDL_GetWindowSizeInPixels(window, &width, &height) || width <= 0 || height <= 0)
	{
		std::fprintf(stderr, "SDL_GetWindowSizeInPixels failed: %s\n", SDL_GetError());
		SDL_DestroyWindow(window);
		SDL_Quit();
		return 1;
	}

	RendererDeviceCreateInfo createInfo = {};
	createInfo.ulWidth = static_cast<uint32_t>(width);
	createInfo.ulHeight = static_cast<uint32_t>(height);
	if (backendType == RENDERER_BACKEND_VULKAN)
	{
		createInfo.pNativeWindow = window;
	}
#if defined(_WIN32)
	else
	{
		SDL_PropertiesID properties = SDL_GetWindowProperties(window);
		createInfo.pNativeWindow = SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
	}
#endif
	IRendererBackend* renderer = RendererBackendCreate(backendType);
	if (renderer == NULL || createInfo.pNativeWindow == NULL || !renderer->Initialise(createInfo))
	{
		std::fprintf(stderr, "Renderer initialization failed: %s\n", SDL_GetError());
		RendererBackendDestroy(renderer);
		SDL_DestroyWindow(window);
		SDL_Quit();
		return 1;
	}

	bool running = true;
	while (running)
	{
		SDL_Event event;
		while (SDL_PollEvent(&event))
		{
			if (event.type == SDL_EVENT_QUIT ||
				(event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == SDL_GetWindowID(window)))
			{
				running = false;
			}
			else if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED &&
				event.window.windowID == SDL_GetWindowID(window))
			{
				if (SDL_GetWindowSizeInPixels(window, &width, &height) && width > 0 && height > 0)
				{
					renderer->ResizeRenderSurface(static_cast<uint32_t>(width), static_cast<uint32_t>(height));
				}
			}
		}
		if (!running) break;
		if (renderer->BeginRenderFrame(0.035f, 0.055f, 0.085f, 1.0f))
		{
			if (!renderer->EndRenderFrame())
			{
				std::fprintf(stderr, "Renderer frame submission failed.\n");
				running = false;
			}
		}
		SDL_Delay(1);
	}

	renderer->Shutdown();
	RendererBackendDestroy(renderer);
	SDL_DestroyWindow(window);
	SDL_Quit();
	return 0;
}
