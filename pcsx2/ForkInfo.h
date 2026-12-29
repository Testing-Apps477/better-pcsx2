// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#pragma once

/// Where the updates of this copy come from, and which official PCSX2 it was made from.
namespace ForkInfo
{
	static constexpr const char* REPOSITORY = "testing-apps477/better-pcsx2";
	static constexpr const char* OFFICIAL_REPOSITORY = "PCSX2/pcsx2";

	/// Newest official commit in this copy. Change both when merging official changes.
	static constexpr const char* OFFICIAL_COMMIT = "8f1524e0230919e5fd5f2407160c06186719a849";
	static constexpr const char* OFFICIAL_COMMIT_DATE = "2026-12-28T21:14:51Z";
} // namespace ForkInfo
