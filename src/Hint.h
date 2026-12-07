#pragma once

// v1.1: "[key] Rename" button in the inventory's bottom bar.
// SkyUI: wraps Menu_mc.updateBottomBar (SkyUI rebuilds the bar on every highlight change) so the button is
// added after SkyUI's own buttons. Vanilla UI: a fifth button copied from the spare Button3, re-placed after
// every bottom-bar change.
namespace Hint
{
	// Call when the InventoryMenu opens; the work is queued on the UI thread.
	void Install();
}
