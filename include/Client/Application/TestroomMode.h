#pragma once

namespace OMT2Client::Testroom
{
	// E07 gating: one frozen testroom-mode flag for the whole process.
	//
	// OPENMT2_TESTROOM is read here, once, at native startup: the mode is on
	// iff the variable is set, non-empty and not "0". The value is frozen for
	// the lifetime of the process and propagated once into the script bindings
	// (TestroomMode_Initialize in neoeter-python), so the gated entry points
	// (app.Screenshot, wndMgr.Run*) are registered only in testroom mode and
	// the loading-screen path and the callback-exit path read the same value.
	//
	// Call InitializeFromEnvironment() once at native startup, before any
	// script module is registered (including test entry points). There is no
	// script setter and no other environment read.
	//
	// Not an authentication boundary: never launch untrusted packs with it.
	bool InitializeFromEnvironment();

	// The frozen value: false before InitializeFromEnvironment() ran and
	// whenever the mode is off.
	bool Enabled();

	// The OPENMT2_TESTROOM_RUN_DIR value latched by the same startup read
	// as the mode flag: empty before InitializeFromEnvironment() ran or when
	// the variable was unset. Script code can mutate os.environ after startup
	// (a pack can putenv it), so the deferred capture write keeps using this
	// frozen root instead of re-reading the environment.
	const char* RunDirectory();
}
