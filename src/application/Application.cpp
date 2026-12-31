#include "Client/Application/CLI.h"
#include "Client/Application/GameSession.h"
#include "Client/Application/PackFileSource.h"
#include "Client/Application/TestroomMode.h"
#include "Client/Application/BenchMode.h"
#include "Client/Game/MapActorFilter.h"
#include "Client/Python/Utils/PythonUtils.h"
#include "Client/UI/Widget/LoadingScreen.h"
#include "Neoeter/IO/EterPackManager.h"
#include "Client/Application/Application.h"
#include "Neoeter/Script/Script.h"

#include <cstdlib>

namespace OMT2Client::Application
{
	Application::Application() : context(), pythonApplication() {}
	Application::~Application() = default;

	int Application::Run(int argc, char** argv)
	{
		std::string command = ParseArgcArgv(argc, argv);
		return Run(command);
	}

	int Application::Run(const std::string& command)
	{
		// E07 gating: OPENMT2_TESTROOM is read once here, at native startup, and
		// frozen for the process (propagated into the script bindings before any
		// module is registered).
		Testroom::InitializeFromEnvironment();
		// P3-5a: bench env gates latched once here, before any script module exists.
		Bench::InitializeFromEnvironment();

		Initialize();

		CLI arguments(command);
		const CLI::Result command_result = arguments.Process();
		if (command_result == CLI::Result::ExitSuccess)
			return 0;

		if (command_result == CLI::Result::InvalidArguments)
		{
			TraceError("Invalid arguments");
			return 1;
		}

		const int result = RunGame(arguments);
		Shutdown();

		if (Context::ErrorString()[0] != '\0')
			LoadingScreen_ShowError(Context::ErrorString());

		return result;
	}

	void Application::Initialize()
	{
		SetDefaultCodePage(LocaleService_GetCodePage());

		if (Context::IsDebug() || Context::IsLinux())
			OpenConsoleWindow();

		OpenLogFile(true);
	}

	int Application::RunGame(const CLI& arguments)
	{
		static CLZO s_lzo;
		static CEterPackManager s_eterPackManager;
		static CPackFileSource s_packFileSource;

		SetGameDataFileSource(&s_packFileSource);
		Map::SetActorBlockerPredicate(&IsMapBuildingActor);

		pythonApplication.reset(new CPythonApplication);
		pythonApplication->Initialize(context.Instance());

		if (!pythonApplication->CreateStartupWindow())
		{
			LoadingScreen_ShowError("Could not create the game window.");
			return 1;
		}

		LoadingScreen_SetVersion((std::string("v") + Context::ClientVersion()).c_str());
		LoadingScreen_FadeIn(0.8f);

		if (!Utils::Python::CheckPythonLibraryFilenames())
		{
			LoadingScreen_ShowError("The CPython 2.7 standard library is missing.\n\nExpected the Python files in the 'lib' directory next to the client.");
			if (LoadingScreen_IsNonInteractive())
				TraceError("[testroom] startup error: the CPython 2.7 library is missing (expected 'lib' next to the client)");
			else
				LogBoxf("Python Library file not exist.");
			pythonApplication->CMSWindow::Destroy();
			return 1;
		}

		GameSession session(context, *pythonApplication);
		const GameSession::Result result = session.Run(arguments);

		if (result == GameSession::Result::Aborted)
		{
			pythonApplication->CMSWindow::Destroy();
			return 1;
		}

		pythonApplication->Destroy();

		// Testroom automation: a script callback that raised (a window OnRender
		// and friends, whose result the engine can only log) is a failed scenario
		// even when the script itself carried on and exited cleanly. Normal
		// gameplay keeps its exit code and only gets the diagnostic line.
		// The frozen startup value drives this path, the same value as the
		// loading-screen path.
		if (result == GameSession::Result::Success && Testroom::Enabled())
		{
			const unsigned long failed = Script_GetFailedCallCount();
			const bool captureFailed = pythonApplication->HasTestroomCaptureFailure();
			if (failed != 0 || captureFailed)
			{
				if (failed != 0)
					TraceError("[testroom] %lu script callback failure(s); the scenario is not successful", failed);
				if (captureFailed)
					TraceError("[testroom] a deferred frame capture was refused; the scenario is not successful");
				return 3;
			}
		}

		return result == GameSession::Result::Success ? 0 : 1;
	}

	void Application::Shutdown()
	{
		SetGameDataFileSource(NULL);
		pythonApplication.reset();
	}
}
