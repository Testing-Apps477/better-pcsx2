// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#pragma once

#include "common/Pcsx2Types.h"

#include <optional>
#include <string>
#include <string_view>

/// What the achievements of a game check, from the answer that RetroAchievements sends when the game starts.
/// "MemAddr" is the condition, in the notation of RetroAchievements.
namespace AchievementRules
{
	struct Rules
	{
		u32 game_id = 0;
		std::string game_title;
		/// JSON, in the same layout as the export of Vintage Duo.
		std::string text;
	};

	/// Returns true if the request asks for the achievements of a game.
	bool IsRulesRequest(std::string_view post_data);

	/// Only copies known fields, so nothing about the account gets in. Returns nothing if the answer has no achievements.
	std::optional<Rules> Parse(std::string_view answer);

	/// Name for the file, without characters that aren't allowed on Windows.
	std::string GetFileName(const Rules& rules);
} // namespace AchievementRules
