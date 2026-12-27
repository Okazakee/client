#include <support/TestAssert.h>

#include <Client/UI/Widget/FrameClear.h>

// Every frame must start from a cleared colour buffer, whatever the renderer
// (GL, GLES, Vulkan or D3D).
//
// The Windows build presents through OpenGL like Linux, but the colour clear was
// compiled only for debug and Linux builds; VK/GLES builds, which do not define
// OPENMT2_RENDERER_GL, took the depth-only branch too. After a swap the back
// buffer keeps an older frame, so any screen region the UI leaves undrawn
// alternates between stale frames: character select flickered after login.

namespace
{

	struct RecordingGraphic
	{
			int depthClears = 0;
			int fullClears = 0;
			float r = -1.0f;
			float g = -1.0f;
			float b = -1.0f;
			float a = -1.0f;

			void ClearDepthBuffer() { ++depthClears; }
			void Clear() { ++fullClears; }
			void SetClearColor(float red, float green, float blue, float alpha = 1.0f)
			{
				r = red;
				g = green;
				b = blue;
				a = alpha;
			}
	};

} // namespace

int main()
{
	TEST_SECTION("a frame clears colour and depth once");
	{
		RecordingGraphic graphic;
		BeginFrameClear(graphic);
		TEST_ASSERT(graphic.fullClears == 1);
		TEST_ASSERT(graphic.depthClears == 0);
		TEST_PASS("one full clear, not a depth-only clear");

		TEST_ASSERT(graphic.r == 0.1f);
		TEST_ASSERT(graphic.g == 0.1f);
		TEST_ASSERT(graphic.b == 0.15f);
		TEST_ASSERT(graphic.a == 1.0f);
		TEST_PASS("clears to 0.1, 0.1, 0.15, opaque");
	}

	return 0;
}
