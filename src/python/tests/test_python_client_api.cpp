#include <Client/UI/StdAfx.h>
#include <Client/Application/TestroomMode.h>
#include <Client/Application/BenchMode.h>
#include <Client/Script/Bindings.h>
#include <Neoeter/Python/Host/PythonLauncher.h>
#include <Neoeter/Python/Bindings/TestroomMode.h>
#include <Neoeter/Python/Bindings/PythonWindowManager.h>

#include <support/PythonApiSnapshot.h>
#include <support/TestAssert.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

// Defined by Context.cpp for the client executable, which is not linked
// into this library-only test.  The shipping client initialises it to false.
bool __IS_TEST_SERVER_MODE__ = false;

namespace
{

	// Every module the client registers, in the order the script host receives
	// them from the module table.  A new module is added to the table, not here.
	void RegisterClientModules()
	{
		const OMT2Client::Script::ModuleTable& modules = OMT2Client::Script::ClientModules();
		for (uint32_t i = 0; i < modules.count; ++i)
			modules.entries[i].register_module();
	}

	// Every module the client registers, in alphabetical order so the snapshot is
	// easy to review.  grpThing is registered by EterPythonLib's own test but not
	// by the client module table, so it is deliberately absent here.
	const char* kClientModules[] = {
		"ServerStateChecker",
		"app",
		"background",
		"chat",
		"chr",
		"chrmgr",
		"dbg",
		"effect",
		"event",
		"eventMgr",
		"exchange",
		"fly",
		"grp",
		"grpImage",
		"grpText",
		"guild",
		"ime",
		"item",
		"math",
		"messenger",
		"miniMap",
		"net",
		"nonplayer",
		"pack",
		"player",
		"profiler",
		"quest",
		"safebox",
		"shop",
		"skill",
		"snd",
		"systemSetting",
		"textTail",
		"time",
		"wndMgr",
	};

	// The gated entry points: app.Screenshot, the wndMgr.Run* dispatch and the
	// native animation readback on chr (P3-1/R10 S3b).
	const char* kGatedAppAttributes[] = {"Screenshot"};
	const char* kGatedChrAttributes[] = {
		"GetMotionState", "GetMotionTime", "GetBonePosition"};
	const char* kGatedWindowManagerAttributes[] = {
		"RunKeyDown", "RunKeyUp", "RunMouseMove",
		"RunMouseLeftButtonDown", "RunMouseLeftButtonUp", "RunFocusLost"};

	void CheckSurface(const char* moduleName, const char* const* names, std::size_t count,
					  bool present)
	{
		PyObject* module = PyImport_ImportModule(moduleName);
		TEST_ASSERT_MSG(module != NULL, "module did not import");
		for (std::size_t i = 0; i < count; ++i)
		{
			PyObject* attribute = PyObject_GetAttrString(module, names[i]);
			if (present)
			{
				TEST_ASSERT_MSG(attribute != NULL,
								"testroom mode must expose the gated attribute");
				Py_DECREF(attribute);
			}
			else
			{
				// Absent from the method table: the lookup itself fails with a
				// real AttributeError, exactly as a pack script sees it.
				TEST_ASSERT_MSG(attribute == NULL &&
									PyErr_ExceptionMatches(PyExc_AttributeError),
								"normal mode must not expose the gated attribute");
				PyErr_Clear();
			}
		}
		Py_DECREF(module);
	}

} // namespace

namespace
{

	// N-08 env probe: a fresh process latches the testroom mode and the two
	// native flags from its own environment.  argv[2]/argv[3] carry the
	// FIXED_STEP / MUTATE values (the literal "<unset>" unsets the variable).
	int RunEnvProbe(int argc, char** argv)
	{
		if (argc != 4)
			return 2;
		setenv("OPENMT2_TESTROOM", "1", 1);
		const char* names[2] = {"OPENMT2_TESTROOM_FIXED_STEP", "OPENMT2_TESTROOM_MUTATE"};
		for (int i = 0; i < 2; ++i)
		{
			if (std::strcmp(argv[2 + i], "<unset>") == 0)
				unsetenv(names[i]);
			else
				setenv(names[i], argv[2 + i], 1);
		}
		OMT2Client::Testroom::InitializeFromEnvironment();
		const int fixed = OMT2Client::Testroom::NativeFixedStep() ? 1 : 0;
		const int frozen = OMT2Client::Testroom::NativeFrozenClip() ? 1 : 0;
		// post-start modification must not flip the latched flags
		setenv("OPENMT2_TESTROOM_FIXED_STEP", fixed ? "0" : "1", 1);
		setenv("OPENMT2_TESTROOM_MUTATE", frozen ? "0" : "1", 1);
		OMT2Client::Testroom::InitializeFromEnvironment();
		const int fixed2 = OMT2Client::Testroom::NativeFixedStep() ? 1 : 0;
		const int frozen2 = OMT2Client::Testroom::NativeFrozenClip() ? 1 : 0;
		std::printf("ENVPROBE fixed=%d frozen=%d after_fixed=%d after_frozen=%d\n",
					fixed, frozen, fixed2, frozen2);
		return 0;
	}

	std::string SelfPath()
	{
		char buffer[4096];
		const ssize_t size = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
		if (size <= 0)
			return std::string();
		buffer[size] = 0;
		return std::string(buffer);
	}

	// N-08: the self-spawn never goes through a shell.  fork + execv passes
	// the flag values verbatim as argv, so a build path containing quotes,
	// spaces or shell metacharacters cannot break the probe.
	bool RunEnvProbeChild(const std::string& selfPath, const char* fixed,
						  const char* mutate, std::string* output)
	{
		int fds[2];
		if (pipe(fds) != 0)
			return false;
		const pid_t pid = fork();
		if (pid < 0)
		{
			close(fds[0]);
			close(fds[1]);
			return false;
		}
		if (pid == 0)
		{
			close(fds[0]);
			if (dup2(fds[1], STDOUT_FILENO) < 0)
				_exit(126);
			close(fds[1]);
			char* const argv[] = {
				const_cast<char*>(selfPath.c_str()),
				const_cast<char*>("--env-probe"),
				const_cast<char*>(fixed),
				const_cast<char*>(mutate),
				NULL};
			execv(selfPath.c_str(), argv);
			_exit(127);
		}
		close(fds[1]);
		char buffer[512];
		std::string text;
		ssize_t got = 0;
		while ((got = read(fds[0], buffer, sizeof(buffer))) > 0)
			text.append(buffer, static_cast<std::size_t>(got));
		close(fds[0]);
		int status = 0;
		bool ok = false;
		if (waitpid(pid, &status, 0) == pid && WIFEXITED(status)
			&& WEXITSTATUS(status) == 0)
			ok = true;
		if (ok)
			*output = text;
		return ok;
	}

	void CheckEnvProbe(const std::string& selfPath)
	{
		struct Case { const char* fixed; const char* mutate; int wantFixed; int wantFrozen; };
		const Case cases[] = {
			{"<unset>", "<unset>", 0, 0},
			{"", "", 0, 0},
			{"0", "0", 0, 0},
			{"false", "false", 0, 0},
			{"   ", "   ", 0, 0},
			// N-08: the full ASCII whitespace set (VT 0x0b, FF 0x0c) is
			// trimmed exactly like Python's str.strip().
			{"\v\f", "\v\f", 0, 0},
			{"\v1\f", "\vtrue\f", 1, 1},
			{"1", "0", 1, 0},
			{"1", "1", 1, 1},
			{"1", "bogus", 1, 0},
			{" true ", "TRUE", 1, 1},
			{"off", "on", 0, 0},
		};
		for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
		{
			std::string output;
			TEST_ASSERT_MSG(RunEnvProbeChild(selfPath, cases[i].fixed, cases[i].mutate,
							&output),
							"the env probe did not run");
			int fixed = -1, frozen = -1, afterFixed = -1, afterFrozen = -1;
			TEST_ASSERT_MSG(std::sscanf(output.c_str(),
							"ENVPROBE fixed=%d frozen=%d after_fixed=%d after_frozen=%d",
							&fixed, &frozen, &afterFixed, &afterFrozen) == 4,
							"unexpected env probe output");
			TEST_ASSERT_MSG(fixed == cases[i].wantFixed && frozen == cases[i].wantFrozen,
							"env flag parsing is wrong for this value pair");
			TEST_ASSERT_MSG(afterFixed == fixed && afterFrozen == frozen,
							"the fixed-step/mutate flags changed after startup");
		}
		TEST_PASS("fixed-step/mutate env parsing is explicit and latched at startup");
	}

	// P3-5a bench env probe: a fresh process latches OPENMT2_BENCH_NOLIMIT and
	// OPENMT2_BENCH_FPS_LOG from its own environment; argv[2]/argv[3] carry
	// the two values (the literal "<unset>" unsets the variable).
	int RunBenchProbe(int argc, char** argv)
	{
		if (argc != 4)
			return 2;
		const char* names[2] = {"OPENMT2_BENCH_NOLIMIT", "OPENMT2_BENCH_FPS_LOG"};
		for (int i = 0; i < 2; ++i)
		{
			if (std::strcmp(argv[2 + i], "<unset>") == 0)
				unsetenv(names[i]);
			else
				setenv(names[i], argv[2 + i], 1);
		}
		OMT2Client::Bench::InitializeFromEnvironment();
		const int nolimit = OMT2Client::Bench::NoLimit() ? 1 : 0;
		const std::string path = OMT2Client::Bench::FpsLogPath();
		const int enabled = OMT2Client::Bench::FpsLogEnabled() ? 1 : 0;
		// post-start modification must not flip the latched gates
		setenv("OPENMT2_BENCH_NOLIMIT", nolimit ? "0" : "1", 1);
		setenv("OPENMT2_BENCH_FPS_LOG", enabled ? "/nonexistent/bench-latched"
											   : "/nonexistent/bench-after-start", 1);
		OMT2Client::Bench::InitializeFromEnvironment();
		const int afterNolimit = OMT2Client::Bench::NoLimit() ? 1 : 0;
		const std::string afterPath = OMT2Client::Bench::FpsLogPath();
		const int afterEnabled = OMT2Client::Bench::FpsLogEnabled() ? 1 : 0;
		const std::string pathOut = path.empty() ? "<empty>" : path;
		const std::string afterPathOut = afterPath.empty() ? "<empty>" : afterPath;
		std::printf("BENCHPROBE nolimit=%d path=%s enabled=%d after_nolimit=%d after_path=%s after_enabled=%d\n",
					nolimit, pathOut.c_str(), enabled, afterNolimit, afterPathOut.c_str(), afterEnabled);
		if (afterEnabled)
		{
			// Two logged frames with synthetic render-start times 5 ms apart.
			// No Shutdown() call here: the atexit flush must deliver both lines.
			const double start = OMT2Client::Bench::NowMs();
			OMT2Client::Bench::RecordFrame(start);
			OMT2Client::Bench::RecordFrame(start + 5.0);
		}
		return 0;
	}

	bool RunBenchProbeChild(const std::string& selfPath, const char* nolimit,
							const char* logPath, std::string* output)
	{
		int fds[2];
		if (pipe(fds) != 0)
			return false;
		const pid_t pid = fork();
		if (pid < 0)
		{
			close(fds[0]);
			close(fds[1]);
			return false;
		}
		if (pid == 0)
		{
			close(fds[0]);
			if (dup2(fds[1], STDOUT_FILENO) < 0)
				_exit(126);
			close(fds[1]);
			char* const argv[] = {
				const_cast<char*>(selfPath.c_str()),
				const_cast<char*>("--bench-probe"),
				const_cast<char*>(nolimit),
				const_cast<char*>(logPath),
				NULL};
			execv(selfPath.c_str(), argv);
			_exit(127);
		}
		close(fds[1]);
		char buffer[512];
		std::string text;
		ssize_t got = 0;
		while ((got = read(fds[0], buffer, sizeof(buffer))) > 0)
			text.append(buffer, static_cast<std::size_t>(got));
		close(fds[0]);
		int status = 0;
		bool ok = false;
		if (waitpid(pid, &status, 0) == pid && WIFEXITED(status)
			&& WEXITSTATUS(status) == 0)
			ok = true;
		if (ok)
			*output = text;
		return ok;
	}

	bool ParseBenchProbe(const std::string& output, int* nolimit, std::string* path,
						 int* enabled, int* afterNolimit, std::string* afterPath,
						 int* afterEnabled)
	{
		char pathBuffer[512] = {0};
		char afterPathBuffer[512] = {0};
		int nolimitValue = -1, enabledValue = -1, afterNolimitValue = -1, afterEnabledValue = -1;
		if (std::sscanf(output.c_str(),
				"BENCHPROBE nolimit=%d path=%511s enabled=%d after_nolimit=%d after_path=%511s after_enabled=%d",
				&nolimitValue, pathBuffer, &enabledValue, &afterNolimitValue, afterPathBuffer,
				&afterEnabledValue) != 6)
			return false;
		*nolimit = nolimitValue;
		*path = std::strcmp(pathBuffer, "<empty>") == 0 ? "" : pathBuffer;
		*enabled = enabledValue;
		*afterNolimit = afterNolimitValue;
		*afterPath = std::strcmp(afterPathBuffer, "<empty>") == 0 ? "" : afterPathBuffer;
		*afterEnabled = afterEnabledValue;
		return true;
	}

	void CheckBenchProbe(const std::string& selfPath)
	{
		struct Case { const char* nolimit; int wantNoLimit; };
		const Case cases[] = {
			{"<unset>", 0},
			{"", 0},
			{"0", 0},
			{"false", 0},
			{"no", 0},
			{"off", 0},
			{"   ", 0},
			{"\v\f", 0},
			{"bogus", 0},
			{"1", 1},
			{" true ", 1},
			{"TRUE", 1},
			{"yes", 1},
			{"on", 1},
			{"\v1\f", 1},
		};
		for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
		{
			std::string output;
			TEST_ASSERT_MSG(RunBenchProbeChild(selfPath, cases[i].nolimit, "<unset>", &output),
							"the bench env probe did not run");
			int nolimit = -1, enabled = -1, afterNolimit = -1, afterEnabled = -1;
			std::string path, afterPath;
			TEST_ASSERT_MSG(ParseBenchProbe(output, &nolimit, &path, &enabled, &afterNolimit,
											&afterPath, &afterEnabled),
							"unexpected bench env probe output");
			TEST_ASSERT_MSG(nolimit == cases[i].wantNoLimit && afterNolimit == nolimit,
							"OPENMT2_BENCH_NOLIMIT parsing is wrong or not latched at startup");
			TEST_ASSERT_MSG(enabled == 0 && afterEnabled == 0 && path.empty(),
							"OPENMT2_BENCH_FPS_LOG must be off when unset");
		}

		char dirTemplate[] = "/tmp/omt2-bench-XXXXXX";
		char* dir = mkdtemp(dirTemplate);
		TEST_ASSERT_MSG(dir != NULL, "mkdtemp failed");
		const std::string logPath = std::string(dir) + "/fps.log";

		// an empty path is off, exactly like unset
		{
			std::string output;
			TEST_ASSERT_MSG(RunBenchProbeChild(selfPath, "0", "", &output),
							"the bench env probe did not run");
			int nolimit = -1, enabled = -1, afterNolimit = -1, afterEnabled = -1;
			std::string path, afterPath;
			TEST_ASSERT_MSG(ParseBenchProbe(output, &nolimit, &path, &enabled, &afterNolimit,
											&afterPath, &afterEnabled),
							"unexpected bench env probe output");
			TEST_ASSERT_MSG(enabled == 0 && afterEnabled == 0 && path.empty(),
							"an empty OPENMT2_BENCH_FPS_LOG must leave the log off");
		}

		// a real path opens the log, latches it and writes one line per frame
		{
			std::string output;
			TEST_ASSERT_MSG(RunBenchProbeChild(selfPath, "1", logPath.c_str(), &output),
							"the bench env probe did not run");
			int nolimit = -1, enabled = -1, afterNolimit = -1, afterEnabled = -1;
			std::string path, afterPath;
			TEST_ASSERT_MSG(ParseBenchProbe(output, &nolimit, &path, &enabled, &afterNolimit,
											&afterPath, &afterEnabled),
							"unexpected bench env probe output");
			TEST_ASSERT_MSG(nolimit == 1 && afterNolimit == 1,
							"OPENMT2_BENCH_NOLIMIT must stay latched");
			TEST_ASSERT_MSG(enabled == 1 && afterEnabled == 1 && path == logPath && afterPath == logPath,
							"OPENMT2_BENCH_FPS_LOG must open and latch the configured path");

			FILE* fp = std::fopen(logPath.c_str(), "r");
			TEST_ASSERT_MSG(fp != NULL, "the bench log file was not created");
			char line[256];
			double elapsed[2] = {-1.0, -1.0};
			double frame[2] = {-1.0, -1.0};
			int lines = 0;
			while (std::fgets(line, sizeof(line), fp) != NULL)
			{
				double firstValue = 0.0, secondValue = 0.0;
				if (lines >= 2 || std::sscanf(line, "%lf %lf", &firstValue, &secondValue) != 2
					|| std::strspn(line, "0123456789. \n") != std::strlen(line))
				{
					lines = -1;
					break;
				}
				elapsed[lines] = firstValue;
				frame[lines] = secondValue;
				++lines;
			}
			std::fclose(fp);
			TEST_ASSERT_MSG(lines == 2, "the bench log must hold one line per logged frame");
			TEST_ASSERT_MSG(elapsed[0] == 0.0 && elapsed[1] == 5.0,
							"elapsed_ms must be the steady-clock offset from the first logged frame");
			TEST_ASSERT_MSG(frame[0] >= 0.0 && frame[1] >= 0.0,
							"frame_ms must not be negative");
		}

		unlink(logPath.c_str());
		rmdir(dir);
		TEST_PASS("bench env flags are explicit, latched at startup and log per frame");
	}

} // namespace

// Boot the full client interpreter headless, register every module from
// the client module table and pin the exposed API surface.  The two surfaces
// are pinned in fresh processes:
//   test_python_client_api <golden>              normal mode (default)
//   test_python_client_api <golden> --testroom    testroom mode, frozen at startup
int main(int argc, char** argv)
{
	if (argc == 4 && std::strcmp(argv[1], "--env-probe") == 0)
		return RunEnvProbe(argc, argv);
	if (argc == 4 && std::strcmp(argv[1], "--bench-probe") == 0)
		return RunBenchProbe(argc, argv);
	TEST_ASSERT_MSG(argc == 2 || argc == 3,
					"usage: test_python_client_api <golden> [--testroom]");
	const bool testroom = argc == 3 && std::strcmp(argv[2], "--testroom") == 0;
	TEST_ASSERT_MSG(argc == 2 || testroom, "unknown option (only --testroom is accepted)");

	TEST_SECTION("UserInterface embedded interpreter");

	// The window manager singleton backs the wndMgr.Register/RunFocusLost
	// dispatch check in testroom mode (same setup as test_eterpythonlib).
	UI::CWindowManager windowManager;

	// E07 gating: the test entry point initializes the mode the same way the
	// client does at native startup, before any module registration.  The mode
	// is read once from the environment and frozen; the gated modules are
	// registered only afterwards.
	if (testroom)
		setenv("OPENMT2_TESTROOM", "1", 1);
	else
		unsetenv("OPENMT2_TESTROOM");
	// The fixed-step contract and the clip-freeze mutation are latched only
	// when the testroom mode is on; normal mode ignores them.
	setenv("OPENMT2_TESTROOM_FIXED_STEP", "1", 1);
	setenv("OPENMT2_TESTROOM_MUTATE", "1", 1);
	TEST_ASSERT_MSG(OMT2Client::Testroom::RunDirectory()[0] == '\0',
					"the run directory must be empty before startup");
	setenv("OPENMT2_TESTROOM_RUN_DIR", "/e07/startup-run-dir", 1);
	const bool frozen = OMT2Client::Testroom::InitializeFromEnvironment();
	TEST_ASSERT_MSG(frozen == testroom, "the mode did not follow OPENMT2_TESTROOM");
	TEST_ASSERT_MSG(TestroomMode_IsEnabled() == testroom,
					"the frozen mode was not propagated into the bindings");
	// Frozen: a later environment change cannot flip the mode or re-point the
	// capture root (R1-01: OPENMT2_TESTROOM_RUN_DIR is read once here too).
	if (testroom)
		unsetenv("OPENMT2_TESTROOM");
	else
		setenv("OPENMT2_TESTROOM", "1", 1);
	setenv("OPENMT2_TESTROOM_RUN_DIR", "/e07/changed-after-start", 1);
	TEST_ASSERT_MSG(OMT2Client::Testroom::InitializeFromEnvironment() == testroom &&
						OMT2Client::Testroom::Enabled() == testroom,
					"the mode changed after startup (second environment read)");
	TEST_ASSERT_MSG(std::strcmp(OMT2Client::Testroom::RunDirectory(), "/e07/startup-run-dir") == 0,
					"the run directory changed after startup (second environment read)");
	TEST_ASSERT_MSG(OMT2Client::Testroom::NativeFixedStep() == testroom &&
						OMT2Client::Testroom::NativeFrozenClip() == testroom,
					"the fixed-step contract must be latched only in testroom mode");
	// N-08: the two native flags are latched at startup too: flipping them in
	// the environment afterwards must not change the frozen values.
	setenv("OPENMT2_TESTROOM_FIXED_STEP", "0", 1);
	setenv("OPENMT2_TESTROOM_MUTATE", "0", 1);
	TEST_ASSERT_MSG(OMT2Client::Testroom::InitializeFromEnvironment() == testroom &&
						OMT2Client::Testroom::NativeFixedStep() == testroom &&
						OMT2Client::Testroom::NativeFrozenClip() == testroom,
					"the fixed-step/mutate flags changed after startup");
	CheckEnvProbe(SelfPath());
	CheckBenchProbe(SelfPath());
	TEST_PASS(testroom ? "testroom mode frozen and propagated at startup"
					   : "normal mode fixed flags latched and parsed at startup");

	CPythonLauncher launcher;
	TEST_ASSERT_MSG(launcher.Create("test.python.client"),
					"CPythonLauncher::Create failed");
	TEST_PASS("interpreter booted (Py_NoSiteFlag=1, no display)");

	RegisterClientModules();

	CheckSurface("app", kGatedAppAttributes,
				 sizeof(kGatedAppAttributes) / sizeof(kGatedAppAttributes[0]), testroom);
	CheckSurface("wndMgr", kGatedWindowManagerAttributes,
				 sizeof(kGatedWindowManagerAttributes) / sizeof(kGatedWindowManagerAttributes[0]),
				 testroom);
	CheckSurface("chr", kGatedChrAttributes,
				 sizeof(kGatedChrAttributes) / sizeof(kGatedChrAttributes[0]),
				 testroom);
	TEST_PASS(testroom ? "app.Screenshot, wndMgr.Run* and chr readback present in testroom mode"
					   : "app.Screenshot, wndMgr.Run* and chr readback absent (AttributeError) in normal mode");

	if (testroom)
	{
		// R1-02: app.Screenshot with no argument or a non-string must raise a
		// real TypeError (the old Py_BuildException() path returned None).
		const int rc = PyRun_SimpleString(
			"import app\n"
			"for args in ((), (7,)):\n"
			"    try:\n"
			"        app.Screenshot(*args)\n"
			"    except TypeError:\n"
			"        pass\n"
			"    else:\n"
			"        raise AssertionError('app.Screenshot%r did not raise TypeError' % (args,))\n");
		TEST_ASSERT_MSG(rc == 0,
						"app.Screenshot must raise TypeError for a missing/non-string name");
		TEST_PASS("app.Screenshot argument type check raises TypeError");

		// R1-06: a refused capture raises RuntimeError without leaking the
		// discarded Py_BuildException (Py_BuildNone) reference. Warm up first
		// (one-time interpreter exception machinery), then measure 200 calls.
		const int leakRc = PyRun_SimpleString(
			"import app, sys\n"
			"def refuse():\n"
			"    try:\n"
			"        app.Screenshot('../escape.tga')\n"
			"    except RuntimeError:\n"
			"        return 0\n"
			"    return 1\n"
			"for _ in range(8):\n"
			"    if refuse():\n"
			"        raise AssertionError('app.Screenshot refusal did not raise RuntimeError')\n"
			"before = sys.getrefcount(None)\n"
			"for _ in range(200):\n"
			"    if refuse():\n"
			"        raise AssertionError('app.Screenshot refusal did not raise RuntimeError')\n"
			"after = sys.getrefcount(None)\n"
			"if after != before:\n"
			"    raise AssertionError('None refcount changed: %d -> %d' % (before, after))\n");
		TEST_ASSERT_MSG(leakRc == 0,
						"app.Screenshot refusal leaked a reference or did not raise RuntimeError");
		TEST_PASS("app.Screenshot refusal raises RuntimeError without leaking None");

		// E07 D1: the gated focus-loss dispatch reaches the window callback
		// through the client module table (window script idiom, no setter).
		const int focusRc = PyRun_SimpleString(
			"import wndMgr\n"
			"class FocusWindow(object):\n"
			"    def __init__(self):\n"
			"        self.hWnd = wndMgr.Register(self, 'GAME')\n"
			"        wndMgr.Show(self.hWnd)\n"
			"        self.lost = 0\n"
			"    def OnFocusLost(self):\n"
			"        self.lost += 1\n"
			"focus_window = FocusWindow()\n"
			"wndMgr.RunFocusLost()\n"
			"if focus_window.lost != 1:\n"
			"    raise AssertionError('RunFocusLost did not reach OnFocusLost')\n");
		TEST_ASSERT_MSG(focusRc == 0,
						"wndMgr.RunFocusLost did not reach the window OnFocusLost callback");
		TEST_PASS("wndMgr.RunFocusLost reaches the window OnFocusLost callback");

	}

	const std::vector<const char*> modules(
		kClientModules,
		kClientModules + sizeof(kClientModules) / sizeof(kClientModules[0]));
	PythonApiSnapshot::Capture(testroom ? "UserInterface client testroom" : "UserInterface client",
							   modules, argv[1]);

	TEST_PASS("every client module imports");
	return 0;
}
