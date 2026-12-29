// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#include "pcsx2/VMManager.h"

#include <gtest/gtest.h>

using VMManager::SaveStateInfo;

TEST(SaveStateSlots, ParsesNames)
{
	const auto parse = [](const char* name) { return VMManager::ParseSaveStateFileName(name, "SLUS-20001", 0x12AB); };
	using Result = std::pair<s32, bool>;
	EXPECT_EQ(parse("SLUS-20001 (000012AB).01.p2s"), Result(1, false));
	EXPECT_EQ(parse("SLUS-20001 (000012AB).10.p2s.backup"), Result(10, true));
	EXPECT_EQ(parse("SLUS-20001 (000012AB).999.p2s"), Result(999, false));
	EXPECT_EQ(parse("SLUS-20001 (000012AB).resume.p2s"), Result(-1, false));
	EXPECT_FALSE(parse("SLUS-20001 (000012AB).1.p2s").has_value());
	EXPECT_FALSE(parse("SLUS-20001 (000012AB).00.p2s").has_value());
	EXPECT_FALSE(parse("SLUS-20001 (000012AB).1000.p2s").has_value());
	EXPECT_FALSE(parse("SLUS-20001 (000012AB).old.p2s").has_value());
	EXPECT_FALSE(parse("SLUS-20001 (000012AC).01.p2s").has_value());
	EXPECT_FALSE(parse("SLUS-20001 (000012AB).01.p2s.tmp").has_value());
	EXPECT_FALSE(VMManager::ParseSaveStateFileName(" (000012AB).01.p2s", "", 0x12AB).has_value());
}

TEST(SaveStateSlots, MatchesWrittenNames)
{
	for (const s32 slot : {-1, 1, 9, 10, 99, 100, 999})
	{
		const std::string path = VMManager::GetSaveStateFileName("SLUS-20001", 0x12ABu, slot, false);
		const std::string name = path.substr(path.find("SLUS"));
		const auto parsed = VMManager::ParseSaveStateFileName(name, "SLUS-20001", 0x12AB);
		ASSERT_TRUE(parsed.has_value()) << name;
		EXPECT_EQ(parsed->first, slot);
	}
}

TEST(SaveStateSlots, LatestAndFirstEmpty)
{
	std::vector<SaveStateInfo> states;
	EXPECT_FALSE(VMManager::GetLatestSaveStateSlot(states).has_value());
	EXPECT_EQ(VMManager::GetFirstEmptySaveStateSlot(states), 1);

	states.push_back({"", 1, 900, -1, false}); // resume
	states.push_back({"", 1, 100, 1, false});
	states.push_back({"", 1, 800, 1, true}); // backup
	states.push_back({"", 1, 300, 2, false});
	states.push_back({"", 1, 700, 3, true}); // backup without a state
	states.push_back({"", 1, 200, 4, false});
	EXPECT_EQ(VMManager::GetLatestSaveStateSlot(states), 2);
	EXPECT_EQ(VMManager::GetFirstEmptySaveStateSlot(states), 3);
}
