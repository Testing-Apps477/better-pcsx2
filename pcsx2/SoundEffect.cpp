// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#include "SoundEffect.h"
#include "Config.h"

#include "common/Console.h"
#include "common/FileSystem.h"
#include "common/HostSys.h"
#include "common/Path.h"
#include "common/StringUtil.h"

#include "fmt/format.h"

#define XXH_STATIC_LINKING_ONLY 1
#define XXH_INLINE_ALL 1
#include "xxhash.h"

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#endif
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "dr_mp3.h"
#ifdef __clang__
#pragma clang diagnostic pop
#endif

#include <algorithm>
#include <cstring>
#include <mutex>

namespace SoundEffect
{
	static std::string GetPlayablePath(const std::string& path);

	static std::mutex s_convert_mutex;
} // namespace SoundEffect

bool SoundEffect::IsMP3(const std::string& path)
{
	return StringUtil::compareNoCase(Path::GetExtension(path), "mp3");
}

std::vector<u8> SoundEffect::ConvertMP3ToWAV(std::span<const u8> mp3)
{
	static constexpr size_t WAV_HEADER_SIZE = 44;

	std::vector<u8> wav;

	drmp3 decoder;
	if (mp3.empty() || !drmp3_init_memory(&decoder, mp3.data(), mp3.size(), nullptr))
		return wav;

	const u32 channels = decoder.channels;
	const u32 sample_rate = decoder.sampleRate;
	const u32 frame_size = channels * sizeof(s16);
	const u64 max_frames = static_cast<u64>(sample_rate) * MAX_DURATION_SECONDS;

	std::vector<s16> buffer(static_cast<size_t>(4096) * channels);
	u64 total_frames = 0;
	wav.resize(WAV_HEADER_SIZE);
	while (total_frames < max_frames)
	{
		const u64 frames = drmp3_read_pcm_frames_s16(&decoder, std::min<u64>(4096, max_frames - total_frames), buffer.data());
		if (frames == 0)
			break;

		const u8* bytes = reinterpret_cast<const u8*>(buffer.data());
		wav.insert(wav.end(), bytes, bytes + (frames * frame_size));
		total_frames += frames;
	}
	drmp3_uninit(&decoder);

	if (total_frames == 0)
	{
		wav.clear();
		return wav;
	}

	const auto put32 = [&wav](size_t offset, u32 value) { std::memcpy(&wav[offset], &value, sizeof(value)); };
	const auto put16 = [&wav](size_t offset, u16 value) { std::memcpy(&wav[offset], &value, sizeof(value)); };
	const u32 data_size = static_cast<u32>(wav.size() - WAV_HEADER_SIZE);
	std::memcpy(&wav[0], "RIFF", 4);
	put32(4, data_size + WAV_HEADER_SIZE - 8);
	std::memcpy(&wav[8], "WAVEfmt ", 8);
	put32(16, 16);
	put16(20, 1); // PCM
	put16(22, static_cast<u16>(channels));
	put32(24, sample_rate);
	put32(28, sample_rate * frame_size);
	put16(32, static_cast<u16>(frame_size));
	put16(34, 16);
	std::memcpy(&wav[36], "data", 4);
	put32(40, data_size);
	return wav;
}

std::string SoundEffect::GetPlayablePath(const std::string& path)
{
	if (!IsMP3(path))
		return path;

	FILESYSTEM_STAT_DATA sd;
	if (!FileSystem::StatFile(path.c_str(), &sd))
		return {};

	// The name changes when the file does, so an edited .mp3 gets converted again.
	const std::string key = fmt::format("{}|{}|{}", path, sd.Size, static_cast<s64>(sd.ModificationTime));
	const std::string wav_path =
		Path::Combine(EmuFolders::Cache, fmt::format("sound_{:016x}.wav", static_cast<u64>(XXH3_64bits(key.data(), key.size()))));

	std::unique_lock lock(s_convert_mutex);
	if (FileSystem::FileExists(wav_path.c_str()))
		return wav_path;

	const std::optional<std::vector<u8>> mp3 = FileSystem::ReadBinaryFile(path.c_str());
	if (!mp3.has_value())
		return {};

	const std::vector<u8> wav = ConvertMP3ToWAV(mp3.value());
	if (wav.empty() || !FileSystem::WriteBinaryFile(wav_path.c_str(), wav.data(), wav.size()))
		return {};

	return wav_path;
}

bool SoundEffect::Play(const std::string& path)
{
	const std::string playable_path = GetPlayablePath(path);
	if (playable_path.empty())
	{
		Console.ErrorFmt("Failed to read sound effect '{}'.", path);
		return false;
	}

	return Common::PlaySoundAsync(playable_path.c_str());
}
