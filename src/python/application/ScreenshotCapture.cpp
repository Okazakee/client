#include <Client/Python/Application/ScreenshotCapture.h>

#include <Neoeter/Platform/stb_image_write.h>

#include <cerrno>
#include <cstring>
#include <vector>

#if !defined(_WIN32)
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace OMT2Client::Screenshot
{
	const char* const CaptureDirectoryName = "captures";

	bool IsValidCaptureName(const char* name, std::string* error)
	{
		std::string localError;
		std::string* err = error != nullptr ? error : &localError;
		err->clear();

		const std::string value = name != nullptr ? name : "";
		if (value.empty())
		{
			*err = "empty capture name";
			return false;
		}
		if (value.size() > 200)
		{
			*err = "capture name is too long";
			return false;
		}
		if (value.find('/') != std::string::npos || value.find('\\') != std::string::npos)
		{
			*err = "capture name must be a basename without path separators";
			return false;
		}
		if (value == "." || value == "..")
		{
			*err = "capture name must not be . or ..";
			return false;
		}
		for (std::size_t i = 0; i < value.size(); ++i)
		{
			const unsigned char c = static_cast<unsigned char>(value[i]);
			if (c < 0x20 || c == 0x7f)
			{
				*err = "capture name contains a control character";
				return false;
			}
		}
		if (value.size() <= 4 || value.compare(value.size() - 4, 4, ".tga") != 0)
		{
			*err = "capture name must end in .tga";
			return false;
		}
		return true;
	}

#if defined(_WIN32)

	bool WriteCapture(const char* runDirectory, const char* name,
					  uint32_t width, uint32_t height, const void* bgraPixels,
					  std::string* error)
	{
		(void)runDirectory;
		(void)name;
		(void)width;
		(void)height;
		(void)bgraPixels;
		if (error != nullptr)
			*error = "the testroom capture confinement requires a POSIX filesystem";
		return false;
	}

#else

	namespace
	{
		struct Sink
		{
			int fd = -1;
			int error = 0;
		};

		void WriteToFd(void* context, void* data, int size)
		{
			Sink* sink = static_cast<Sink*>(context);
			if (sink->fd < 0)
				return;

			const char* bytes = static_cast<const char*>(data);
			std::size_t remaining = size > 0 ? static_cast<std::size_t>(size) : 0;
			while (remaining > 0)
			{
				const ssize_t written = ::write(sink->fd, bytes, remaining);
				if (written < 0)
				{
					if (errno == EINTR)
						continue;
					sink->error = errno;
					sink->fd = -1;
					return;
				}
				if (written == 0)
				{
					sink->error = ENOSPC;
					sink->fd = -1;
					return;
				}
				bytes += written;
				remaining -= static_cast<std::size_t>(written);
			}
		}

		// Opens <runDirectory>/captures on a trusted directory fd: the run
		// directory must be an absolute real directory (a symlink is refused by
		// O_NOFOLLOW), and the capture directory is created when missing and
		// opened with O_DIRECTORY|O_NOFOLLOW, so a symlink placed there is
		// refused instead of followed.
		int OpenCaptureDirectory(const std::string& runDirectory, std::string* error)
		{
			if (runDirectory.empty() || runDirectory[0] != '/')
			{
				*error = "run directory is not an absolute path";
				return -1;
			}
			if (runDirectory == "/")
			{
				*error = "refusing the filesystem root as run directory";
				return -1;
			}

			const int runFd = ::open(runDirectory.c_str(),
									 O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
			if (runFd < 0)
			{
				*error = "cannot open run directory " + runDirectory + ": " + std::strerror(errno);
				return -1;
			}

			if (::mkdirat(runFd, CaptureDirectoryName, 0755) != 0 && errno != EEXIST)
			{
				*error = std::string("cannot create capture directory ") + CaptureDirectoryName +
						 ": " + std::strerror(errno);
				::close(runFd);
				return -1;
			}

			const int captureFd = ::openat(runFd, CaptureDirectoryName,
										   O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
			if (captureFd < 0)
			{
				*error = std::string("cannot open capture directory ") + CaptureDirectoryName +
						 ": " + std::strerror(errno);
				::close(runFd);
				return -1;
			}

			::close(runFd);
			return captureFd;
		}
	}

	bool WriteCapture(const char* runDirectory, const char* name,
					  uint32_t width, uint32_t height, const void* bgraPixels,
					  std::string* error)
	{
		std::string localError;
		std::string* err = error != nullptr ? error : &localError;
		err->clear();

		if (width == 0 || height == 0 || bgraPixels == nullptr)
		{
			*err = "no frame to write";
			return false;
		}
		if (!IsValidCaptureName(name, err))
			return false;
		const std::string captureName = name;

		const int captureFd = OpenCaptureDirectory(runDirectory != nullptr ? runDirectory : "", err);
		if (captureFd < 0)
			return false;

		// Create-exclusive and never following a link: an existing file or a
		// symlink at the target name makes this fail and stays untouched.
		const int fd = ::openat(captureFd, captureName.c_str(),
								O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
		if (fd < 0)
		{
			*err = "refusing to write " + captureName + ": " + std::strerror(errno);
			::close(captureFd);
			return false;
		}

		// Same writer and channel order as Platform_SaveImageTGA (stb_image_write
		// TGA, 4 channels): BGRA in, RGBA to the writer, identical bytes.
		const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
		const unsigned char* source = static_cast<const unsigned char*>(bgraPixels);
		std::vector<unsigned char> rgba(count * 4);
		for (std::size_t i = 0; i < count; ++i)
		{
			rgba[i * 4 + 0] = source[i * 4 + 2];
			rgba[i * 4 + 1] = source[i * 4 + 1];
			rgba[i * 4 + 2] = source[i * 4 + 0];
			rgba[i * 4 + 3] = source[i * 4 + 3];
		}

		Sink sink;
		sink.fd = fd;
		const int encoded = stbi_write_tga_to_func(&WriteToFd, &sink,
												   static_cast<int>(width),
												   static_cast<int>(height),
												   4, rgba.data());
		if (encoded == 0 || sink.fd < 0 || sink.error != 0)
		{
			*err = "cannot write the capture: " +
				   std::string(std::strerror(sink.error != 0 ? sink.error : errno));
			::close(fd);
			// Never leave a partial capture behind.
			(void)::unlinkat(captureFd, captureName.c_str(), 0);
			::close(captureFd);
			return false;
		}

		if (::close(fd) != 0)
		{
			*err = "cannot close the capture: " + std::string(std::strerror(errno));
			(void)::unlinkat(captureFd, captureName.c_str(), 0);
			::close(captureFd);
			return false;
		}

		::close(captureFd);
		return true;
	}

#endif
}
