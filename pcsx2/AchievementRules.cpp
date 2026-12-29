// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#include "AchievementRules.h"

#include "fmt/format.h"
#include "rapidjson/document.h"
#include "rapidjson/prettywriter.h"
#include "rapidjson/stringbuffer.h"

#include <algorithm>
#include <span>

using JsonWriter = rapidjson::PrettyWriter<rapidjson::StringBuffer>;

static constexpr const char* GAME_FIELDS[] = {"GameId", "ID", "Title", "ConsoleId", "ConsoleID"};
static constexpr const char* SET_FIELDS[] = {"AchievementSetId", "GameId", "Title", "Type"};
static constexpr const char* ACHIEVEMENT_FIELDS[] = {
	"ID", "Title", "Description", "Points", "Type", "Flags", "MemAddr", "Modified", "Created"};
static constexpr const char* LEADERBOARD_FIELDS[] = {"ID", "Title", "Description", "Format", "Mem"};

static const rapidjson::Value* Find(const rapidjson::Value& value, const char* name)
{
	if (!value.IsObject())
		return nullptr;
	const auto it = value.FindMember(name);
	return (it != value.MemberEnd()) ? &it->value : nullptr;
}

static std::span<const rapidjson::Value> FindArray(const rapidjson::Value& value, const char* name)
{
	const rapidjson::Value* array = Find(value, name);
	if (!array || !array->IsArray())
		return {};
	return {array->Begin(), array->Size()};
}

static void WriteFields(JsonWriter& writer, const rapidjson::Value& value, std::span<const char* const> fields)
{
	for (const char* name : fields)
	{
		const rapidjson::Value* field = Find(value, name);
		if (!field || field->IsObject() || field->IsArray())
			continue;

		writer.Key(name);
		field->Accept(writer);
	}
}

static void WriteArray(JsonWriter& writer, const char* name, std::span<const rapidjson::Value> values, std::span<const char* const> fields)
{
	writer.Key(name);
	writer.StartArray();
	for (const rapidjson::Value& value : values)
	{
		writer.StartObject();
		WriteFields(writer, value, fields);
		writer.EndObject();
	}
	writer.EndArray();
}

bool AchievementRules::IsRulesRequest(std::string_view post_data)
{
	// "patch" is the older request.
	return post_data.starts_with("r=achievementsets&") || post_data.starts_with("r=patch&");
}

std::optional<AchievementRules::Rules> AchievementRules::Parse(std::string_view answer)
{
	rapidjson::Document root;
	root.Parse(answer.data(), answer.size());
	if (root.HasParseError())
		return std::nullopt;

	// The older answer has a single set, which is also the game.
	const rapidjson::Value* old_set = Find(root, "PatchData");
	const rapidjson::Value& game = old_set ? *old_set : root;
	const std::span<const rapidjson::Value> sets = old_set ? std::span<const rapidjson::Value>(old_set, 1) : FindArray(root, "Sets");
	const auto has_achievements = [](const rapidjson::Value& set) { return !FindArray(set, "Achievements").empty(); };
	if (std::none_of(sets.begin(), sets.end(), has_achievements))
		return std::nullopt;

	Rules rules;
	if (const rapidjson::Value* id = Find(game, old_set ? "ID" : "GameId"); id && id->IsUint())
		rules.game_id = id->GetUint();
	if (const rapidjson::Value* title = Find(game, "Title"); title && title->IsString())
		rules.game_title.assign(title->GetString(), title->GetStringLength());

	rapidjson::StringBuffer buffer;
	JsonWriter writer(buffer);
	writer.SetIndent(' ', 2);
	writer.StartObject();
	WriteFields(writer, game, GAME_FIELDS);
	writer.Key("Sets");
	writer.StartArray();
	for (const rapidjson::Value& set : sets)
	{
		if (!has_achievements(set))
			continue;

		writer.StartObject();
		WriteFields(writer, set, SET_FIELDS);
		WriteArray(writer, "Achievements", FindArray(set, "Achievements"), ACHIEVEMENT_FIELDS);
		WriteArray(writer, "Leaderboards", FindArray(set, "Leaderboards"), LEADERBOARD_FIELDS);
		writer.EndObject();
	}
	writer.EndArray();
	writer.EndObject();
	rules.text.assign(buffer.GetString(), buffer.GetSize());
	rules.text += '\n';
	return rules;
}

std::string AchievementRules::GetFileName(const Rules& rules)
{
	std::string name(rules.game_title);
	std::erase_if(name, [](char c) {
		return static_cast<u8>(c) < 0x20 || std::string_view("<>:\"/\\|?*").find(c) != std::string_view::npos;
	});
	const size_t first = name.find_first_not_of(" .");
	if (first == std::string::npos)
		return fmt::format("Game {}.json", rules.game_id);
	return name.substr(first, name.find_last_not_of(" .") - first + 1) + ".json";
}
