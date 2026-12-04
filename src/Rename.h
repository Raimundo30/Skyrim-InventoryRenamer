#pragma once

namespace Renamer
{
	struct Target
	{
		RE::FormID  formID{ 0 };
		std::string currentName;  // custom name if one is set (without the tempering suffix), else the base name
	};

	// Reads the highlighted row of the open Inventory menu. On failure, fills a_error and returns nullopt.
	std::optional<Target> GetTarget(std::string& a_error);

	// Same checks as GetTarget (type, quest item...), without logging: for the on-screen hint.
	bool CanRename();

	// Re-resolves the highlighted item (it must still be the same base form) and stores the name on that stack.
	// a_note gets an optional message for the player (e.g. when a whole stack was renamed). Must run on the game thread.
	bool Apply(RE::FormID a_formID, std::string a_name, std::string& a_error, std::string& a_note);
}
