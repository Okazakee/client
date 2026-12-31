#pragma once

namespace OMT2Client::Bench
{
	// P3-5a benchmark instrumentation: two environment gates, read once at
	// native startup (Application::Run) and frozen for the lifetime of the
	// process.  Both are independent of OPENMT2_TESTROOM and both default to
	// off: with neither variable set the frame loop and every other code path
	// behave exactly as before, no file is opened and no log line is written.
	//
	// OPENMT2_BENCH_NOLIMIT: parsed like the other environment switches
	// ("1", "true", "yes", "on", case-insensitive, surrounding ASCII
	// whitespace trimmed = on; unset, empty, "0"/"false"/"no"/"off" or any
	// other value = off).  When on, the client loop skips the frame pacing
	// sleep so the process runs as fast as the backend allows; the frame-skip
	// logic and the rest of the loop stay untouched.
	//
	// OPENMT2_BENCH_FPS_LOG=<path>: when set and non-empty, every rendered
	// frame appends one line "<elapsed_ms> <frame_ms>" to <path>:
	//   elapsed_ms  steady-clock milliseconds from the start of the first
	//               logged rendered frame to the start of this frame (the
	//               first line is 0.000; line-to-line deltas are the real
	//               frame intervals)
	//   frame_ms    steady-clock milliseconds of this frame's render phase,
	//               from render start to the return of the present call
	// The file is written through the C stdio buffer and flushed and closed
	// at process exit and by Shutdown().  No script API is exposed.
	void InitializeFromEnvironment();

	// Latched values.  False / "" before InitializeFromEnvironment() ran and
	// whenever the corresponding variable is off.
	bool NoLimit();
	const char* FpsLogPath();
	bool FpsLogEnabled();

	// Monotonic milliseconds (std::chrono::steady_clock).
	double NowMs();

	// One call per rendered frame; frameStartMs comes from NowMs() at the
	// start of that frame's render phase.  No-op while the log is off.
	void RecordFrame(double frameStartMs);

	// Flush and close the log file; safe to call more than once (atexit too).
	void Shutdown();

	// Explicit switch parser shared with the latched read (exposed for tests).
	bool ParseEnvSwitch(const char* value);
}
