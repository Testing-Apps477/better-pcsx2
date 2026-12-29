// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#include "pcsx2/Config.h"
#include "pcsx2/INISettingsInterface.h"
#include "pcsx2/Patch.h"

#include "common/Error.h"
#include "common/FileSystem.h"
#include "common/Path.h"

#include <gtest/gtest.h>

static std::vector<Patch::PatchInfo> MakeCheats()
{
	std::vector<Patch::PatchInfo> cheats;
	for (const char* name : {"D", "B", "A", "C"})
		cheats.emplace_back().name = name;
	return cheats;
}

static std::string GetNames(const std::vector<Patch::PatchInfo>& cheats)
{
	std::string names;
	for (const Patch::PatchInfo& pi : cheats)
		names += pi.name;
	return names;
}

TEST(CheatList, SortsFavoritesFirst)
{
	INISettingsInterface si("");
	std::vector<Patch::PatchInfo> cheats = MakeCheats();
	Patch::SortCheats(&cheats, si);
	EXPECT_EQ(GetNames(cheats), "ABCD");

	Patch::SetCheatFavorite(si, "C", true);
	Patch::SortCheats(&cheats, si);
	EXPECT_EQ(GetNames(cheats), "CABD");

	Patch::SetCheatFavorite(si, "C", false);
	Patch::SortCheats(&cheats, si);
	EXPECT_EQ(GetNames(cheats), "ABCD");
}

TEST(CheatList, MovesCheats)
{
	INISettingsInterface si("");
	std::vector<Patch::PatchInfo> cheats = MakeCheats();
	Patch::SetCheatFavorite(si, "D", true);
	Patch::SortCheats(&cheats, si);
	EXPECT_EQ(GetNames(cheats), "DABC");

	EXPECT_TRUE(Patch::MoveCheat(si, cheats, "A", 1));
	Patch::SortCheats(&cheats, si);
	EXPECT_EQ(GetNames(cheats), "DBAC");

	// Favorites and other cheats don't mix, and the ends are the ends.
	EXPECT_FALSE(Patch::MoveCheat(si, cheats, "B", -1));
	EXPECT_FALSE(Patch::MoveCheat(si, cheats, "D", 1));
	EXPECT_FALSE(Patch::MoveCheat(si, cheats, "C", 1));
	EXPECT_FALSE(Patch::MoveCheat(si, cheats, "Unknown", 1));
}

TEST(CheatList, ImportsFiles)
{
	const std::string previous_folder = EmuFolders::Cheats;
	const std::string folder = testing::TempDir() + "pcsx2_cheats";
	FileSystem::RecursiveDeleteDirectory(folder.c_str());
	ASSERT_TRUE(FileSystem::CreateDirectoryPath(folder.c_str(), true));
	EmuFolders::Cheats = Path::Combine(folder, "cheats");
	ASSERT_TRUE(FileSystem::CreateDirectoryPath(EmuFolders::Cheats.c_str(), true));

	const std::string source = Path::Combine(folder, "My Cheats.pnach");
	const std::string copy = Path::Combine(EmuFolders::Cheats, "SLUS-20001_000012AB_My Cheats.pnach");
	const std::string first = "[Money]\npatch=1,EE,20100000,extended,00000001\n[Health]\npatch=1,EE,20100004,extended,00000001\n";
	const std::string second = "[Money]\npatch=1,EE,20100000,extended,00000002\n";

	Error error;
	u32 num_cheats = 0;
	ASSERT_TRUE(FileSystem::WriteStringToFile(source.c_str(), first));
	ASSERT_TRUE(Patch::ImportCheatFile(source, "SLUS-20001", 0x12AB, &num_cheats, &error)) << error.GetDescription();
	EXPECT_EQ(num_cheats, 2u);
	EXPECT_EQ(FileSystem::ReadFileToString(copy.c_str()), first);

	// The previous file is kept.
	ASSERT_TRUE(FileSystem::WriteStringToFile(source.c_str(), second));
	ASSERT_TRUE(Patch::ImportCheatFile(source, "SLUS-20001", 0x12AB, &num_cheats, &error)) << error.GetDescription();
	EXPECT_EQ(FileSystem::ReadFileToString(copy.c_str()), second);
	EXPECT_EQ(FileSystem::ReadFileToString((copy + ".bak").c_str()), first);

	ASSERT_TRUE(FileSystem::WriteStringToFile(source.c_str(), "Not a cheat file"));
	EXPECT_FALSE(Patch::ImportCheatFile(source, "SLUS-20001", 0x12AB, &num_cheats, &error));
	EXPECT_FALSE(Patch::ImportCheatFile(source + "x", "SLUS-20001", 0x12AB, &num_cheats, &error));

	FileSystem::RecursiveDeleteDirectory(folder.c_str());
	EmuFolders::Cheats = previous_folder;
}
