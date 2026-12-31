#include <Client/Application/BenchMode.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace OMT2Client::Bench
{
	namespace
	{
		// N-08 parsing contract, shared with the testroom switches: only "1",
		// "true", "yes" and "on" (case-insensitive, full ASCII whitespace set
		// trimmed) are ON; unset, empty and anything else are OFF.
		const char* const kAsciiWhitespace = " \t\r\n\v\f";

		bool gs_initialized = false;
		bool gs_noLimit = false;
		std::string gs_logPath;
		FILE* gs_logFile = nullptr;
		bool gs_firstFrame = true;
		double gs_firstFrameStartMs = 0.0;

		void FlushAtExit()
		{
			Shutdown();
		}
	}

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

	void InitializeFromEnvironment()
	{
		if (gs_initialized)
			return;
		gs_initialized = true;

		gs_noLimit = ParseEnvSwitch(std::getenv("OPENMT2_BENCH_NOLIMIT"));

		const char* path = std::getenv("OPENMT2_BENCH_FPS_LOG");
		if (path != nullptr && path[0] != '\0')
		{
			gs_logPath = path;
			gs_logFile = std::fopen(gs_logPath.c_str(), "w");
			if (gs_logFile != nullptr)
			{
				static char s_buffer[64 * 1024];
				std::setvbuf(gs_logFile, s_buffer, _IOFBF, sizeof(s_buffer));
				std::atexit(FlushAtExit);
			}
			else
			{
				std::fprintf(stderr, "[bench] OPENMT2_BENCH_FPS_LOG: cannot open %s\n",
							 gs_logPath.c_str());
			}
		}
	}

	bool NoLimit()
	{
		return gs_noLimit;
	}

	const char* FpsLogPath()
	{
		return gs_logPath.c_str();
	}

	bool FpsLogEnabled()
	{
		return gs_logFile != nullptr;
	}

	double NowMs()
	{
		const std::chrono::steady_clock::duration elapsed =
			std::chrono::steady_clock::now().time_since_epoch();
		return std::chrono::duration<double, std::milli>(elapsed).count();
	}

	void RecordFrame(double frameStartMs)
	{
		if (gs_logFile == nullptr)
			return;
		const double endMs = NowMs();
		if (gs_firstFrame)
		{
			gs_firstFrame = false;
			gs_firstFrameStartMs = frameStartMs;
		}
		double frameMs = endMs - frameStartMs;
		if (frameMs < 0.0)
			frameMs = 0.0;
		std::fprintf(gs_logFile, "%.3f %.3f\n", frameStartMs - gs_firstFrameStartMs, frameMs);
	}

	void Shutdown()
	{
		if (gs_logFile == nullptr)
			return;
		std::fflush(gs_logFile);
		std::fclose(gs_logFile);
		gs_logFile = nullptr;
	}
}
