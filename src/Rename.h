#pragma once

namespace Renamer
{
	struct Target
	{
		RE::FormID  formID{ 0 };
		std::string currentName;  // custom name if one is set (without the tempering suffix), else the base name
		// Which stack of that item: its extra-data list, or nullptr for the plain copies. Only compared against the
		// player's inventory when renaming, never dereferenced unless still found there.
		RE::ExtraDataList* xList{ nullptr };
	};

	// Reads the highlighted row of the open Inventory menu. On failure, fills a_error and returns nullopt.
	std::optional<Target> GetTarget(std::string& a_error);

	// Same checks as GetTarget (type, quest item...), without logging: for the on-screen hint.
	bool CanRename();

	// Stores the name on the stack GetTarget returned, found again in the player's inventory (whatever is highlighted
	// by now). a_note gets an optional message for the player (e.g. when a whole stack was renamed). Game thread.
	bool Apply(const Target& a_target, std::string a_name, std::string& a_error, std::string& a_note);
}
