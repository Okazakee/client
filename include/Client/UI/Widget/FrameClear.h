#pragma once

// Start of every rendered frame.
//
// The UI draws over whatever the back buffer holds. After a swap that is an
// older frame, so any region the UI leaves undrawn alternates between stale
// frames. Every renderer (GL, GLES, Vulkan, D3D) clears the colour buffer each
// frame, not only the depth buffer; Clear() covers colour and depth, so one
// clear per frame.
//
// Templated on the graphic so the decision can be tested without a device.

template <typename TGraphic>
inline void BeginFrameClear(TGraphic& graphic)
{
	// Clear() covers colour and depth, so one clear per frame.
	graphic.SetClearColor(0.1f, 0.1f, 0.15f);
	graphic.Clear();
}
