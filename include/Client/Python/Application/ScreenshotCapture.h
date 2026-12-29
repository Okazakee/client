#pragma once

#include <cstdint>
#include <string>

namespace OMT2Client::Screenshot
{
	// E07 testroom capture confinement (design D3).
	//
	// app.Screenshot takes a relative ".tga" basename only and writes it under
	// <run_directory>/captures, where run_directory is the harness-provided
	// OPENMT2_TESTROOM_RUN_DIR. The containment is enforced at the actual
	// deferred open/write (trusted directory fds, O_NOFOLLOW, create-exclusive),
	// never by pre-checking a path that may not exist yet: a symlink or an
	// existing file can neither be followed nor overwritten.
	//
	// This confines the E06 testroom hook only; the legacy grp.SaveScreenShot*
	// normal APIs are untouched and are not covered by this rule.
	extern const char* const CaptureDirectoryName; // "captures"

	// The syntactic contract of the app.Screenshot argument: a relative ".tga"
	// basename (no path separator, not "." or "..", non-empty stem, no control
	// characters). No filesystem access.
	bool IsValidCaptureName(const char* name, std::string* error);

	// Writes the frame as TGA `name` inside <runDirectory>/captures, with the
	// same writer and channel order as Platform_SaveImageTGA. Returns false
	// with a diagnostic in *error on any refusal or write failure; a refusal
	// has no side effect outside the capture directory.
	bool WriteCapture(const char* runDirectory, const char* name,
					  uint32_t width, uint32_t height, const void* bgraPixels,
					  std::string* error);
}
