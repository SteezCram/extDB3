/*
 * extDB3
 * © 2016 Declan Ireland <https://bitbucket.org/torndeco/extdb3>
 */

#include "ext.h"

#include <cstring>
#include <filesystem>

#ifdef _MSC_VER
#pragma warning(disable : 4996)
#endif


Ext *extension = nullptr;
ExtensionCallbackFn pending_callback = nullptr;

namespace
{
	inline void copyExtensionOutput(char *output, int outputSize, const char *src)
	{
		if (!output || outputSize <= 0)
		{
			return;
		}
		if (!src)
		{
			output[0] = '\0';
			return;
		}
		std::strncpy(output, src, static_cast<std::size_t>(outputSize - 1));
		output[outputSize - 1] = '\0';
	}
}


#ifdef __GNUC__
	#include <dlfcn.h>

	#define EXTDB3_EXPORT __attribute__((visibility("default")))

	static void __attribute__((constructor))
	extension_init(void)
	{
		Dl_info dl_info = {};
		std::string lib_path;
		if (dladdr((void*)extension_init, &dl_info) && dl_info.dli_fname)
		{
			lib_path = std::filesystem::path(dl_info.dli_fname).string();
		}
		extension = new Ext(lib_path);
		if (pending_callback)
		{
			extension->registerCallback(pending_callback);
		}
	}

	static void __attribute__((destructor))
	extension_destroy(void)
	{
		pending_callback = nullptr;
		if (extension)
		{
			extension->registerCallback(nullptr);
			delete extension;
			extension = nullptr;
		}
	}

	extern "C"
	{
		EXTDB3_EXPORT void RVExtension(char *output, int outputSize, const char *function);
		EXTDB3_EXPORT void RVExtensionVersion(char* output, int outputSize);
		EXTDB3_EXPORT int RVExtensionArgs(char* output, int outputSize, const char* function, const char** argv, int argc);
		EXTDB3_EXPORT void RVExtensionRegisterCallback(ExtensionCallbackFn func);
	}

	EXTDB3_EXPORT void RVExtensionRegisterCallback(ExtensionCallbackFn func)
	{
		pending_callback = func;
		if (extension)
		{
			extension->registerCallback(func);
		}
	}

	EXTDB3_EXPORT void RVExtension(char *output, int outputSize, const char *function)
	{
		if (!output || outputSize <= 0)
		{
			return;
		}
		if (!extension)
		{
			copyExtensionOutput(output, outputSize, "[0,\"extDB3 not initialized\"]");
			return;
		}
		outputSize -= 1;
		extension->callExtension(output, outputSize, function ? function : "");
	}

	EXTDB3_EXPORT int RVExtensionArgs(char* output, int outputSize, const char* function, const char** argv, int argc)
	{
		if (!output || outputSize <= 0)
		{
			return 1;
		}
		if (!extension)
		{
			copyExtensionOutput(output, outputSize, "[0,\"extDB3 not initialized\"]");
			return 1;
		}
		outputSize -= 1;
		return extension->callExtensionArgs(output, outputSize, function ? function : "", argv, argc);
	}

	EXTDB3_EXPORT void RVExtensionVersion(char* output, int outputSize)
	{
		copyExtensionOutput(output, outputSize, "extDB3 v1035 Linux");
	}


#elif _MSC_VER
	#include <windows.h>

	EXTERN_C IMAGE_DOS_HEADER __ImageBase;

	BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
	{
		(void)hModule;
		(void)lpReserved;
		switch (ul_reason_for_call)
		{
			case DLL_PROCESS_ATTACH:
				{
					WCHAR path[MAX_PATH + 1] = { 0 };
					GetModuleFileNameW((HINSTANCE)&__ImageBase, path, MAX_PATH);
					extension = new Ext(std::filesystem::path(path).string());
					if (pending_callback)
					{
						extension->registerCallback(pending_callback);
					}
				}
				break;
			case DLL_PROCESS_DETACH:
				pending_callback = nullptr;
				if (extension)
				{
					extension->registerCallback(nullptr);
					extension->stop();
					delete extension;
					extension = nullptr;
				}
				break;
			case DLL_THREAD_ATTACH:
			case DLL_THREAD_DETACH:
				break;
		}
		return TRUE;
	}

	extern "C"
	{
		__declspec(dllexport) void __stdcall RVExtension(char *output, int outputSize, const char *function);
		__declspec(dllexport) int __stdcall RVExtensionArgs(char* output, int outputSize, const char* function, const char** argv, int argc);
		__declspec(dllexport) void __stdcall RVExtensionVersion(char* output, int outputSize);
		__declspec(dllexport) void __stdcall RVExtensionRegisterCallback(ExtensionCallbackFn func);
	}

	void __stdcall RVExtensionRegisterCallback(ExtensionCallbackFn func)
	{
		pending_callback = func;
		if (extension)
		{
			extension->registerCallback(func);
		}
	}

	void __stdcall RVExtension(char *output, int outputSize, const char *function)
	{
		if (!output || outputSize <= 0)
		{
			return;
		}
		if (!extension)
		{
			copyExtensionOutput(output, outputSize, "[0,\"extDB3 not initialized\"]");
			return;
		}
		outputSize -= 1;
		extension->callExtension(output, outputSize, function ? function : "");
	}

	int __stdcall RVExtensionArgs(char* output, int outputSize, const char* function, const char** argv, int argc)
	{
		if (!output || outputSize <= 0)
		{
			return 1;
		}
		if (!extension)
		{
			copyExtensionOutput(output, outputSize, "[0,\"extDB3 not initialized\"]");
			return 1;
		}
		outputSize -= 1;
		return extension->callExtensionArgs(output, outputSize, function ? function : "", argv, argc);
	}

	void __stdcall RVExtensionVersion(char* output, int outputSize)
	{
		copyExtensionOutput(output, outputSize, "extDB3 v1035 Windows");
	}
#endif
