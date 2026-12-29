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
	const std::string copy_title = Path::Combine(EmuFolders::Cheats, "SLUS-20001_000012AB_My Cheats");
	const std::string copy = copy_title + ".pnach";
	const std::string first = "[Money]\npatch=1,EE,20100000,extended,00000001\n[Health]\npatch=1,EE,20100004,extended,00000001\n";
	const std::string second = "[Money]\npatch=1,EE,20100000,extended,00000002\n[Speed]\npatch=1,EE,20100008,extended,00000001\n";

	INISettingsInterface si("");
	Error error;
	u32 num_cheats = 0;
	const auto import = [&](bool replace) {
		return Patch::ImportCheatFile(source, "SLUS-20001", 0x12AB, replace, si, &num_cheats, &error);
	};
	const auto get_cheats = []() {
		std::vector<Patch::PatchInfo> cheats = Patch::GetPatchInfo("SLUS-20001", 0x12AB, true, false, nullptr);
		INISettingsInterface no_settings("");
		Patch::SortCheats(&cheats, no_settings);
		return GetNames(cheats);
	};
	ASSERT_TRUE(FileSystem::WriteStringToFile(source.c_str(), first));
	ASSERT_TRUE(import(false)) << error.GetDescription();
	EXPECT_EQ(num_cheats, 2u);
	EXPECT_EQ(FileSystem::ReadFileToString(copy.c_str()), first);

	// Adding another file keeps the other cheats, but cheats with the same name come from the new one.
	ASSERT_TRUE(FileSystem::WriteStringToFile(source.c_str(), second));
	ASSERT_TRUE(import(false)) << error.GetDescription();
	ASSERT_TRUE(import(false)) << error.GetDescription();
	EXPECT_EQ(FileSystem::ReadFileToString(copy.c_str()), "[Health]\npatch=1,EE,20100004,extended,00000001\n");
	EXPECT_EQ(FileSystem::ReadFileToString((copy + ".bak").c_str()), first);
	EXPECT_EQ(FileSystem::ReadFileToString((copy_title + " (2).pnach").c_str()), second);
	EXPECT_FALSE(FileSystem::FileExists((copy_title + " (3).pnach").c_str()));
	EXPECT_EQ(get_cheats(), "HealthMoneySpeed");

	// Other games aren't affected by replacing, and the replaced files are kept.
	const std::string other_game = Path::Combine(EmuFolders::Cheats, "SLUS-20002_000012AC.pnach");
	ASSERT_TRUE(FileSystem::WriteStringToFile(other_game.c_str(), first));
	Patch::SetCheatHidden(si, "Speed", true);
	Patch::SetCheatHidden(si, "Health", true);
	ASSERT_TRUE(import(true)) << error.GetDescription();
	EXPECT_EQ(get_cheats(), "MoneySpeed");
	EXPECT_TRUE(FileSystem::FileExists((copy + ".bak2").c_str()));
	EXPECT_EQ(FileSystem::ReadFileToString((copy_title + " (2).pnach.bak").c_str()), second);
	EXPECT_TRUE(FileSystem::FileExists(other_game.c_str()));

	// Loaded cheats aren't hidden.
	EXPECT_EQ(si.GetStringList(Patch::CHEATS_CONFIG_SECTION, Patch::CHEAT_HIDDEN_CONFIG_KEY), std::vector<std::string>{"Health"});

	// Older backups stay, and a file which can be used is needed to replace anything.
	ASSERT_TRUE(import(true)) << error.GetDescription();
	EXPECT_EQ(FileSystem::ReadFileToString((copy + ".bak").c_str()), first);
	EXPECT_EQ(FileSystem::ReadFileToString((copy + ".bak3").c_str()), second);
	ASSERT_TRUE(FileSystem::WriteStringToFile(source.c_str(), "Not a cheat file"));
	EXPECT_FALSE(import(true));
	FileSystem::DeleteFilePath(source.c_str());
	EXPECT_FALSE(import(true));
	EXPECT_EQ(get_cheats(), "MoneySpeed");

	// Only the chosen cheat is removed, with its settings. Windows line endings and codes without a name stay.
	ASSERT_TRUE(FileSystem::WriteStringToFile(copy.c_str(),
		"gametitle=Test\r\npatch=1,EE,20100010,extended,00000001\r\n[Money]\r\npatch=1,EE,20100000,extended,00000002\r\n[Speed]\r\npatch=1,EE,20100008,extended,00000001\r\n"));
	si.AddToStringList(Patch::CHEATS_CONFIG_SECTION, Patch::PATCH_ENABLE_CONFIG_KEY, "Money");
	si.AddToStringList(Patch::CHEATS_CONFIG_SECTION, Patch::PATCH_ENABLE_CONFIG_KEY, "Speed");
	ASSERT_TRUE(Patch::RemoveCheat("Money", "SLUS-20001", 0x12AB, false, si, &error)) << error.GetDescription();
	EXPECT_EQ(FileSystem::ReadFileToString(copy.c_str()),
		"gametitle=Test\r\npatch=1,EE,20100010,extended,00000001\r\n[Speed]\r\npatch=1,EE,20100008,extended,00000001\r\n");
	EXPECT_EQ(si.GetStringList(Patch::CHEATS_CONFIG_SECTION, Patch::PATCH_ENABLE_CONFIG_KEY), std::vector<std::string>{"Speed"});
	EXPECT_EQ(FileSystem::ReadFileToString(other_game.c_str()), first);

	// A file without any codes is deleted.
	ASSERT_TRUE(FileSystem::WriteStringToFile(copy.c_str(), "gametitle=Test\n" + second));
	ASSERT_TRUE(Patch::RemoveCheat("Money", "SLUS-20001", 0x12AB, false, si, &error));
	EXPECT_TRUE(FileSystem::FileExists(copy.c_str()));
	ASSERT_TRUE(Patch::RemoveCheat("Speed", "SLUS-20001", 0x12AB, false, si, &error));
	EXPECT_FALSE(FileSystem::FileExists(copy.c_str()));

	FileSystem::RecursiveDeleteDirectory(folder.c_str());
	EmuFolders::Cheats = previous_folder;
}
