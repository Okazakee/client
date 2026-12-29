#include <Client/Python/Application/ScreenshotCapture.h>

#include <support/TestAssert.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

// E07 screenshot write confinement (design D3): the capture is a relative .tga
// basename written under <run dir>/captures and the containment is enforced at
// the deferred open/write.  Positive capture plus every refusal, each checked
// for a missing outside side effect.
namespace
{
	const uint32_t kWidth = 4;
	const uint32_t kHeight = 3;

	std::vector<unsigned char> Pixels()
	{
		std::vector<unsigned char> pixels(kWidth * kHeight * 4);
		for (std::size_t i = 0; i < pixels.size(); ++i)
			pixels[i] = static_cast<unsigned char>(i * 7 + 3);
		return pixels;
	}

	bool Exists(const std::string& path)
	{
		struct stat st;
		return ::lstat(path.c_str(), &st) == 0;
	}

	bool MakeDir(const std::string& path)
	{
		return ::mkdir(path.c_str(), 0755) == 0 || errno == EEXIST;
	}

	bool ReadFile(const std::string& path, std::string* out)
	{
		std::ifstream in(path.c_str(), std::ios::binary);
		if (!in)
			return false;
		out->assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		return true;
	}

	void WriteFile(const std::string& path, const std::string& contents)
	{
		std::ofstream out(path.c_str(), std::ios::binary | std::ios::trunc);
		out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
	}

	bool Refused(const std::string& runDir, const char* name)
	{
		std::string error;
		return !OMT2Client::Screenshot::WriteCapture(runDir.c_str(), name, kWidth, kHeight,
													Pixels().data(), &error) &&
			   !error.empty();
	}
}

int main()
{
	TEST_SECTION("E07 screenshot write confinement");

	const std::vector<unsigned char> pixels = Pixels();

	// Scratch tree: <tmp>/e07-capture-XXXXXX/{run,out,other}
	char tmpTemplate[] = "/tmp/e07-capture-XXXXXX";
	char* tmpRoot = ::mkdtemp(tmpTemplate);
	TEST_ASSERT_MSG(tmpRoot != nullptr, "mkdtemp failed");
	const std::string root(tmpRoot);
	const std::string outDir = root + "/out";
	const std::string otherDir = root + "/other";
	TEST_ASSERT(MakeDir(outDir) && MakeDir(otherDir));

	// ---- name contract (no filesystem access) -------------------------------
	{
		std::string error;
		TEST_ASSERT(OMT2Client::Screenshot::IsValidCaptureName("frame.tga", &error));
		const char* badNames[] = {
			"", ".tga", "..", ".", "/tmp/abs.tga", "sub/dir.tga", "../escape.tga",
			"sub\\dir.tga", "frame.png", "frame.TGA", "frame", "a/b.tga",
			"frame.tga/", "  ", "fra\tme.tga"};
		for (std::size_t i = 0; i < sizeof(badNames) / sizeof(badNames[0]); ++i)
			TEST_ASSERT_MSG(!OMT2Client::Screenshot::IsValidCaptureName(badNames[i], &error),
							"a malformed capture name was accepted");
		std::string longName(300, 'a');
		longName += ".tga";
		TEST_ASSERT(!OMT2Client::Screenshot::IsValidCaptureName(longName.c_str(), &error));
		TEST_PASS("only a relative .tga basename is accepted");
	}

	// ---- positive capture ---------------------------------------------------
	const std::string runOk = root + "/run-ok";
	TEST_ASSERT(MakeDir(runOk));
	{
		std::string error;
		TEST_ASSERT_MSG(OMT2Client::Screenshot::WriteCapture(runOk.c_str(), "frame.tga",
															 kWidth, kHeight, pixels.data(), &error),
						error.c_str());
		const std::string captured = runOk + "/captures/frame.tga";
		TEST_ASSERT(Exists(captured));
		std::string bytes;
		TEST_ASSERT(ReadFile(captured, &bytes) && bytes.size() > 18);
		// TGA header: no image id, no colour map, true colour (2) or RLE true
		// colour (10) - the same writer Platform_SaveImageTGA uses.
		TEST_ASSERT(static_cast<unsigned char>(bytes[0]) == 0);
		TEST_ASSERT(static_cast<unsigned char>(bytes[1]) == 0);
		const unsigned char imageType = static_cast<unsigned char>(bytes[2]);
		TEST_ASSERT(imageType == 2 || imageType == 10);
		TEST_ASSERT(static_cast<unsigned char>(bytes[12]) == kWidth);
		TEST_ASSERT(static_cast<unsigned char>(bytes[14]) == kHeight);
		TEST_ASSERT(!Exists(runOk + "/frame.tga")); // never next to the run dir root
		TEST_ASSERT(!Exists(otherDir + "/frame.tga"));
		TEST_PASS("positive capture lands in <run dir>/captures");
	}

	// ---- name refusals: no file, no outside side effect ---------------------
	{
		const char* badNames[] = {
			"/tmp/e07-capture-abs.tga", "../escape.tga", "sub/dir.tga", "..",
			"frame.png", ""};
		for (std::size_t i = 0; i < sizeof(badNames) / sizeof(badNames[0]); ++i)
		{
			TEST_ASSERT_MSG(Refused(runOk, badNames[i]), "a malformed name was written");
		}
		TEST_ASSERT(!Exists("/tmp/e07-capture-abs.tga"));
		TEST_ASSERT(!Exists(root + "/escape.tga"));
		TEST_ASSERT(!Exists(runOk + "/captures/frame.png"));
		TEST_ASSERT(!Exists(otherDir + "/escape.tga"));
		TEST_PASS("absolute, .., separator and wrong-extension names are refused");
	}

	// ---- never overwrite an existing file -----------------------------------
	{
		const std::string existing = runOk + "/captures/frame.tga";
		std::string before;
		TEST_ASSERT(ReadFile(existing, &before));
		TEST_ASSERT(Refused(runOk, "frame.tga"));
		std::string after;
		TEST_ASSERT(ReadFile(existing, &after));
		TEST_ASSERT(after == before);
		TEST_PASS("an existing target is never overwritten");
	}

	// ---- missing / invalid roots --------------------------------------------
	TEST_ASSERT(Refused(root + "/does-not-exist", "frame.tga"));
	TEST_ASSERT(Refused("relative-run-dir", "frame.tga"));
	TEST_ASSERT(Refused("", "frame.tga"));
	TEST_ASSERT(Refused("/", "frame.tga"));
	TEST_ASSERT(!Exists(root + "/does-not-exist"));
	TEST_ASSERT(!Exists(root + "/captures"));
	// a plain file is not a run directory
	const std::string fileRoot = root + "/file-root";
	WriteFile(fileRoot, "not a directory");
	TEST_ASSERT(Refused(fileRoot, "frame.tga"));
	TEST_PASS("missing, relative, root and non-directory roots are refused");

	// ---- symlinked run directory --------------------------------------------
	{
		const std::string linkRun = root + "/run-link";
		TEST_ASSERT(::symlink(runOk.c_str(), linkRun.c_str()) == 0);
		TEST_ASSERT(Refused(linkRun, "frame.tga"));
		TEST_ASSERT(!Exists(runOk + "/frame.tga"));
		TEST_PASS("a symlinked run directory is refused");
	}

	// ---- symlinked capture directory ----------------------------------------
	{
		const std::string runLinkCap = root + "/run-link-cap";
		TEST_ASSERT(MakeDir(runLinkCap));
		TEST_ASSERT(::symlink(outDir.c_str(), (runLinkCap + "/captures").c_str()) == 0);
		TEST_ASSERT(Refused(runLinkCap, "frame.tga"));
		TEST_ASSERT(!Exists(outDir + "/frame.tga"));
		TEST_PASS("a symlinked capture directory is refused and not followed");
	}

	// ---- symlinked target name ----------------------------------------------
	{
		const std::string runLinkTarget = root + "/run-link-target";
		TEST_ASSERT(MakeDir(runLinkTarget));
		TEST_ASSERT(MakeDir(runLinkTarget + "/captures"));
		const std::string outsideTarget = outDir + "/target.tga";
		WriteFile(outsideTarget, "outside");
		TEST_ASSERT(::symlink(outsideTarget.c_str(),
							  (runLinkTarget + "/captures/frame.tga").c_str()) == 0);
		std::string error;
		TEST_ASSERT_MSG(!OMT2Client::Screenshot::WriteCapture(runLinkTarget.c_str(), "frame.tga",
															  kWidth, kHeight, pixels.data(), &error),
						"a symlinked target was written");
		std::string untouched;
		TEST_ASSERT(ReadFile(outsideTarget, &untouched) && untouched == "outside");
		TEST_PASS("a symlinked target is refused and the outside file is untouched");
	}

	// ---- a symlink swapped in place of the target does not leak --------------
	{
		const std::string swapped = outDir + "/swapped.tga";
		WriteFile(swapped, "original");
		const std::string runSwap = root + "/run-swap";
		TEST_ASSERT(MakeDir(runSwap));
		TEST_ASSERT(MakeDir(runSwap + "/captures"));
		TEST_ASSERT(::symlink(swapped.c_str(), (runSwap + "/captures/swap.tga").c_str()) == 0);
		TEST_ASSERT(Refused(runSwap, "swap.tga"));
		std::string untouched;
		TEST_ASSERT(ReadFile(swapped, &untouched) && untouched == "original");
		TEST_PASS("a swapped symlink never follows to the outside target");
	}

	// Nothing escaped the capture directories.
	{
		TEST_ASSERT(!Exists(outDir + "/frame.tga"));
		TEST_ASSERT(!Exists(otherDir + "/frame.tga"));
		TEST_ASSERT(!Exists(root + "/frame.tga"));
		TEST_PASS("no refusal produced a file outside the capture directory");
	}

	return 0;
}
