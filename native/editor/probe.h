/* The method tables the editor hooks: the swap chain's and the command queue's. */
#pragma once
#include "../overlay/hellforge_overlay_host.h"

namespace probe
{
/* `size` bytes at `at` can be read (committed, readable, not a guard page). */
bool Readable(const void* at, size_t size);
/* Fills `out` from the overlay host when it runs (*fromHost), else from throwaway swap chains on hidden windows. False:
 * no D3D12 device. A missing D3D11 table is NULL. */
bool SwapChainMethods(HfOverlayMethods* out, bool* fromHost);
} // namespace probe
