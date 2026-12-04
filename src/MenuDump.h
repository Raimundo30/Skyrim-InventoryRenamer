#pragma once

// v1.1 groundwork (diagnostic only, runs when Debug = true): writes the open InventoryMenu's
// Scaleform structure to InventoryRenamer.log, so the hint button and the in-menu text box can be
// placed against the real SkyUI / vanilla layouts instead of guesses.
namespace MenuDump
{
	// Queues the dump on the UI thread. Call while the InventoryMenu is open.
	void Queue();
}
