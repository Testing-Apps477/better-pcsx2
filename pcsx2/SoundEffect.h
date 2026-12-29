// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#pragma once

#include <span>
#include <string>
#include <vector>

#include "common/Pcsx2Defs.h"

/// Plays short sound files chosen by the user, on top of the game.
/// The operating system players behind Common::PlaySoundAsync() only take .wav, so .mp3 files are decoded first.
namespace SoundEffect
{
	/// Songs are cut here, so that choosing a whole track does not fill up memory or the cache folder.
	static constexpr u32 MAX_DURATION_SECONDS = 60;

	bool IsMP3(const std::string& path);

	/// Decodes a whole .mp3 into the bytes of a 16-bit .wav. Returns an empty vector if it isn't a valid .mp3.
	std::vector<u8> ConvertMP3ToWAV(std::span<const u8> mp3);

	/// Starts playing a .wav or .mp3 file, and returns immediately. Stops the previous sound on Windows.
	bool Play(const std::string& path);
} // namespace SoundEffect
