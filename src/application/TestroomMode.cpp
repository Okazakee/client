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

		// N-08: explicit env parsing.  Unset, empty, whitespace-only, "0",
		// "false", "no", "off" and any unrecognised value are OFF; only
		// "1", "true", "yes" and "on" (case-insensitive, surrounding
		// whitespace trimmed) are ON.  The trim set is the full ASCII
		// whitespace set Python's str.strip() removes (space, tab, LF, CR,
		// VT 0x0b, FF 0x0c), so pack and client parse the same strings.  The
		// two native flags are latched once at startup together with the
		// mode; a later env change is ignored.
		const char* const kAsciiWhitespace = " 	\r\n\v\f";

		bool ParseEnvSwitch(const char* value)
		{
			if (value == nullptr)
				return false;
			std::string text(value);
			const std::size_t first = text.find_first_not_of(kAsciiWhitespace);
			if (first == std::string::npos)
				return false;
			const std::size_t last = text.find_last_not_of(kAsciiWhitespace);
			text = text.substr(first, last - first + 1);
			for (std::size_t i = 0; i < text.size(); ++i)
			{
				const char c = text[i];
				if (c >= 'A' && c <= 'Z')
					text[i] = static_cast<char>(c - 'A' + 'a');
			}
			return text == "1" || text == "true" || text == "yes" || text == "on";
		}

		bool ReadFlag(const char* name)
		{
			return ParseEnvSwitch(std::getenv(name));
		}

		bool ReadEnvironment()
		{
			return ReadFlag("OPENMT2_TESTROOM");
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
