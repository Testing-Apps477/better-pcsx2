// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#include "pcsx2/AchievementRules.h"

#include "rapidjson/document.h"

#include <gtest/gtest.h>

static const std::string ACHIEVEMENT =
	R"({"ID":7,"Title":"The \"Gems\"","Description":"8/8 gems","Points":5,"Type":null,"Flags":3,)"
	R"("MemAddr":"0xH00f35c=0_d0xH000010=24","Modified":1700000000,"Author":"someone"})";

TEST(AchievementRules, KnowsTheRequest)
{
	EXPECT_TRUE(AchievementRules::IsRulesRequest("r=achievementsets&u=me&t=secret&m=abc"));
	EXPECT_TRUE(AchievementRules::IsRulesRequest("r=patch&u=me&t=secret&g=1"));
	EXPECT_FALSE(AchievementRules::IsRulesRequest("r=login2&u=me&p=secret"));
	EXPECT_FALSE(AchievementRules::IsRulesRequest(""));
}

TEST(AchievementRules, KeepsTheConditionsOfEverySetAndNothingElse)
{
	const auto rules = AchievementRules::Parse(
		R"({"Success":true,"User":"me","Token":"secret","GameId":355,"Title":"Castle: Quest?",)"
		R"("ConsoleId":16,"Sets":[{"AchievementSetId":1,"Title":null,"Achievements":[)" +
		ACHIEVEMENT + "," + ACHIEVEMENT +
		R"(],"Leaderboards":[{"ID":2,"Title":"Fast","Mem":"STA:0=1","Token":"secret"}]},)"
		R"({"AchievementSetId":2,"Title":"Bonus","Achievements":[)" +
		ACHIEVEMENT + R"(]},{"AchievementSetId":3,"Title":"Empty","Achievements":[]}]})");
	ASSERT_TRUE(rules.has_value());
	EXPECT_EQ(rules->game_id, 355u);
	EXPECT_EQ(AchievementRules::GetFileName(*rules), "Castle Quest.json");
	EXPECT_EQ(rules->text.find("secret"), std::string::npos);
	EXPECT_EQ(rules->text.find("someone"), std::string::npos);

	rapidjson::Document json;
	ASSERT_FALSE(json.Parse(rules->text.c_str()).HasParseError());
	EXPECT_EQ(json["GameId"].GetUint(), 355u);
	const auto& sets = json["Sets"];
	ASSERT_EQ(sets.Size(), 2u);
	const auto& achievements = sets[0]["Achievements"];
	ASSERT_EQ(achievements.Size(), 2u);
	EXPECT_STREQ(achievements[0]["Title"].GetString(), "The \"Gems\"");
	EXPECT_STREQ(achievements[0]["Description"].GetString(), "8/8 gems");
	EXPECT_EQ(achievements[0]["Modified"].GetUint(), 1700000000u);
	EXPECT_TRUE(achievements[0]["Type"].IsNull());
	EXPECT_STREQ(achievements[0]["MemAddr"].GetString(), "0xH00f35c=0_d0xH000010=24");
	EXPECT_STREQ(sets[0]["Leaderboards"][0]["Mem"].GetString(), "STA:0=1");
	EXPECT_TRUE(sets[1]["Leaderboards"].Empty());
}

TEST(AchievementRules, ReadsTheOlderAnswer)
{
	const auto rules = AchievementRules::Parse(
		R"({"Success":true,"PatchData":{"ID":355,"Title":"...","Achievements":[)" + ACHIEVEMENT +
		"]}}");
	ASSERT_TRUE(rules.has_value());
	EXPECT_EQ(rules->game_id, 355u);
	EXPECT_EQ(AchievementRules::GetFileName(*rules), "Game 355.json");
}

TEST(AchievementRules, NothingWithoutAchievements)
{
	EXPECT_FALSE(AchievementRules::Parse(R"({"Success":false,"Error":"Unknown game"})"));
	EXPECT_FALSE(AchievementRules::Parse(R"({"Success":true,"Sets":[{"Achievements":[]}]})"));
	EXPECT_FALSE(AchievementRules::Parse(R"({"PatchData":null})"));
	EXPECT_FALSE(AchievementRules::Parse("<html>"));
	EXPECT_FALSE(AchievementRules::Parse(""));
}
