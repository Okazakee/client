#include <Client/Application/TestroomMode.h>

#include <Neoeter/Python/Bindings/TestroomMode.h>

#include <cstdlib>
#include <cstring>
#include <string>

namespace OMT2Client::Testroom
{
	namespace
	{
		// 0 = not initialized yet, 1 = frozen off, 2 = frozen on.
		int gs_mode = 0;
		std::string gs_runDirectory;
		bool gs_nativeFixedStep = false;
		bool gs_nativeFrozenClip = false;

		bool ReadFlag(const char* name)
		{
			const char* value = std::getenv(name);
			return value != nullptr && value[0] != 0 && std::strcmp(value, "0") != 0;
		}

		bool ReadEnvironment()
		{
			const char* value = std::getenv("OPENMT2_TESTROOM");
			return value != nullptr && value[0] != '\0' && std::strcmp(value, "0") != 0;
		}

		std::string ReadRunDirectory()
		{
			const char* value = std::getenv("OPENMT2_TESTROOM_RUN_DIR");
			return value != nullptr ? std::string(value) : std::string();
		}
	}

	bool InitializeFromEnvironment()
	{
		if (gs_mode == 0)
		{
			const bool enabled = ReadEnvironment();
			gs_runDirectory = ReadRunDirectory();
			gs_nativeFixedStep = enabled && ReadFlag("OPENMT2_TESTROOM_FIXED_STEP");
			gs_nativeFrozenClip = gs_nativeFixedStep && ReadFlag("OPENMT2_TESTROOM_MUTATE");
			gs_mode = enabled ? 2 : 1;
			// Propagate the frozen value into the bindings before any module
			// registration: TestroomMode_Initialize latches it permanently.
			TestroomMode_Initialize(enabled);
		}
		return gs_mode == 2;
	}

	bool Enabled()
	{
		return gs_mode == 2;
	}

	const char* RunDirectory()
	{
		return gs_runDirectory.c_str();
	}

	bool NativeFixedStep()
	{
		return gs_nativeFixedStep;
	}

	bool NativeFrozenClip()
	{
		return gs_nativeFrozenClip;
	}
}
