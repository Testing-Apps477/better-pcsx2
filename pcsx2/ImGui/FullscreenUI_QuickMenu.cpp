// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

// A small menu over the paused game, for the things that are changed most while playing. Everything else is in the pause menu.

#include "Achievements.h"
#include "GS/GS.h"
#include "GS/Renderers/Common/GSTexture.h"
#include "GameList.h"
#include "Host.h"
#include "INISettingsInterface.h"
#include "ImGui/FullscreenUI_Internal.h"
#include "ImGui/ImGuiManager.h"
#include "ImGui/ImGuiOverlays.h"
#include "MTGS.h"
#include "Patch.h"
#include "VMManager.h"

#include "common/Console.h"
#include "common/Error.h"
#include "common/FileSystem.h"
#include "common/Path.h"
#include "common/StringUtil.h"

#include "IconsFontAwesome.h"
#include "IconsPromptFont.h"

#include "imgui.h"
#include "imgui_internal.h"

#include <algorithm>
#include <array>

namespace
{
	enum class QuickMenuPage : u8
	{
		Main,
		SaveStates,
		Graphics,
		Picture,
		Sound,
		Speed,
		Cheats,
		Achievements,
		HiddenCheats,
		Count,
	};

	/// A setting with a fixed list of values.
	struct ChoiceOption
	{
		const char* name;
		const char* value;
	};

	struct SettingKey
	{
		const char* section;
		const char* key;
	};

	struct QuickMenuState
	{
		// These stay when the menu gets closed, until the game is closed or changed.
		QuickMenuPage page = QuickMenuPage::Main;
		std::array<s32, static_cast<size_t>(QuickMenuPage::Count)> rows = {};
		std::array<float, static_cast<size_t>(QuickMenuPage::Count)> heights = {};
		std::string serial;
		u32 crc = 0;

		// Only while the menu is open.
		std::unique_ptr<INISettingsInterface> settings;
		std::string game_path;
		bool settings_dirty = false;
		Common::Timer settings_timer;

		std::vector<VMManager::SaveStateInfo> save_states;
		s64 save_states_size = 0;
		s32 preview_slot = 0;
		Common::Timer preview_timer;
		FullscreenUI::SaveStateListEntry preview;

		std::vector<Patch::PatchInfo> cheats;
		std::vector<std::string> enabled_cheats;
		std::vector<std::string> favorite_cheats;
		std::vector<std::string> hidden_cheats;
		u32 num_unlabelled_cheats = 0;

		// Only while drawing.
		s32 row_index = 0;
		bool reset_focus = false;
		bool focused_row = false;
	};
} // namespace

static QuickMenuState s_qm;

static constexpr float QUICK_MENU_WIDTH = 480.0f;
static constexpr float QUICK_MENU_MAX_HEIGHT = 600.0f;
static constexpr float QUICK_MENU_MARGIN = 30.0f;
static constexpr float ROW_HEIGHT = 22.0f;
static constexpr float ROW_FONT_SIZE = 19.0f;
static constexpr float ARROW_WIDTH = 24.0f;

// How long to wait after the last change before saving, so that holding a direction doesn't write the file every time.
static constexpr float SETTINGS_SAVE_DELAY = 0.15f;
static constexpr float PREVIEW_LOAD_DELAY = 0.1f;

static constexpr const char* GS_SECTION = "EmuCore/GS";

static constexpr const SettingKey s_graphics_keys[] = {
	{GS_SECTION, "upscale_multiplier"},
	{GS_SECTION, "AspectRatio"},
	{GS_SECTION, "filter"},
	{GS_SECTION, "MaxAnisotropy"},
	{GS_SECTION, "accurate_blending_unit"},
	{GS_SECTION, "fxaa"},
	{GS_SECTION, "CASMode"},
	{GS_SECTION, "CASSharpness"},
	{GS_SECTION, "TVShader"},
};
static constexpr const SettingKey s_picture_keys[] = {
	{GS_SECTION, "ShadeBoost"},
	{GS_SECTION, "ShadeBoost_Brightness"},
	{GS_SECTION, "ShadeBoost_Contrast"},
	{GS_SECTION, "ShadeBoost_Saturation"},
	{GS_SECTION, "ShadeBoost_Gamma"},
	{GS_SECTION, "ShadeBoost_Vibrance"},
	{GS_SECTION, "ShadeBoost_Bloom"},
	{GS_SECTION, "ShadeBoost_ToneMapping"},
	{GS_SECTION, "ShadeBoost_Vignette"},
};

//////////////////////////////////////////////////////////////////////////
// Settings
//////////////////////////////////////////////////////////////////////////

static bool HasGameSetting(const char* section, const char* key)
{
	return s_qm.settings && s_qm.settings->ContainsValue(section, key);
}

static std::string GetSetting(const char* section, const char* key, const char* default_value)
{
	return HasGameSetting(section, key) ? s_qm.settings->GetStringValue(section, key, default_value) :
	                                      Host::GetBaseStringSettingValue(section, key, default_value);
}

static s32 GetIntSetting(const char* section, const char* key, s32 default_value)
{
	return HasGameSetting(section, key) ? s_qm.settings->GetIntValue(section, key, default_value) :
	                                      Host::GetBaseIntSettingValue(section, key, default_value);
}

static float GetFloatSetting(const char* section, const char* key, float default_value)
{
	return HasGameSetting(section, key) ? s_qm.settings->GetFloatValue(section, key, default_value) :
	                                      Host::GetBaseFloatSettingValue(section, key, default_value);
}

static bool GetBoolSetting(const char* section, const char* key, bool default_value)
{
	return HasGameSetting(section, key) ? s_qm.settings->GetBoolValue(section, key, default_value) :
	                                      Host::GetBaseBoolSettingValue(section, key, default_value);
}

static void SetGameSettingsDirty()
{
	s_qm.settings_dirty = true;
	s_qm.settings_timer.Reset();
}

static void SaveGameSettings()
{
	if (!s_qm.settings_dirty)
		return;

	s_qm.settings_dirty = false;
	s_qm.settings->RemoveEmptySections();

	Error error;
	const std::string& filename = s_qm.settings->GetFileName();
	const bool empty = s_qm.settings->IsEmpty();
	const bool result = !empty ? s_qm.settings->Save(&error) :
	                             (!FileSystem::FileExists(filename.c_str()) || FileSystem::DeleteFilePath(filename.c_str(), &error));
	if (!result)
	{
		ShowToast(ICON_FA_TRIANGLE_EXCLAMATION,
			fmt::format(FSUI_FSTR("An error occurred while saving game settings:\n{}"), error.GetDescription()));
		return;
	}

	if (!s_qm.game_path.empty())
		GameList::SetCustomSettingsForPath(s_qm.game_path, !empty);

	Host::RunOnCPUThread([]() {
		if (VMManager::HasValidVM())
			VMManager::ReloadGameSettings();
	});
}

static bool AnyGameSetting(std::span<const SettingKey> keys)
{
	return std::any_of(keys.begin(), keys.end(), [](const SettingKey& it) { return HasGameSetting(it.section, it.key); });
}

//////////////////////////////////////////////////////////////////////////
// Rows
//////////////////////////////////////////////////////////////////////////

/// Draws a row, and returns true if it was selected. Rows with a value which can be changed directly set adjust to -1 or 1
/// for left and right.
static bool DrawRow(const char* icon, std::string_view title, std::string_view value, bool enabled = true, s32* adjust = nullptr,
	bool highlight_value = false)
{
	const s32 index = s_qm.row_index++;
	s32& current_row = s_qm.rows[static_cast<size_t>(s_qm.page)];

	const TinyString id_str = TinyString::from_format("row{}", index);
	const ImGuiID id = ImGui::GetID(id_str.c_str());
	if (s_qm.reset_focus && enabled && index == current_row)
	{
		ImGui::SetFocusID(id, ImGui::GetCurrentWindow());
		ImGui::SetNavCursorVisible(true);
		GImGui->NavHighlightItemUnderNav = true;
		ImGui::SetScrollHereY(0.5f);
		s_qm.focused_row = true;
	}

	bool visible, hovered;
	ImVec2 min, max;
	bool pressed = MenuButtonFrame(id_str.c_str(), enabled, ROW_HEIGHT, &visible, &hovered, &min, &max);

	const bool focused = (enabled && ImGui::GetFocusID() == id && ImGui::IsWindowFocused());
	if (focused && !s_qm.reset_focus)
		current_row = index;

	if (adjust)
	{
		*adjust = 0;
		if (focused && !ImGui::IsPopupOpen(0u, ImGuiPopupFlags_AnyPopup))
		{
			if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft))
				*adjust = -1;
			else if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight))
				*adjust = 1;
		}
	}

	if (!visible)
		return pressed;

	const std::pair<ImFont*, float> font(g_large_font.first, LayoutScale(ROW_FONT_SIZE));
	const float arrow_width = adjust ? LayoutScale(ARROW_WIDTH) : 0.0f;
	// ImGui can't take an empty text without a pointer.
	const ImVec2 value_size = value.empty() ? ImVec2() :
											  font.first->CalcTextSizeA(font.second, std::numeric_limits<float>::max(), 0.0f,
												  value.data(), value.data() + value.length());
	const float value_width = std::min(value_size.x, (max.x - min.x) * 0.6f);
	const float value_end = max.x - arrow_width;
	const float value_start = value_end - value_width;
	const float value_left = value_start - arrow_width;

	// With the mouse, the arrows change the value.
	if (adjust && pressed && ImGui::GetIO().MouseReleased[0])
	{
		const float mouse_x = ImGui::GetIO().MousePos.x;
		*adjust = (mouse_x >= value_end) ? 1 : ((mouse_x >= value_left && mouse_x < value_start) ? -1 : 0);
		pressed = (*adjust == 0);
	}

	ImGui::PushFont(font.first, font.second);
	const auto draw_text = [&max](float x, float end_x, float y, std::string_view text, ImU32 color, float align = 0.0f) {
		const ImRect clip(ImVec2(x, y), ImVec2(end_x, max.y));
		ImGui::PushStyleColor(ImGuiCol_Text, color);
		ImGuiFullscreen::RenderTextClippedWithShadow(
			clip.Min, clip.Max, text.data(), text.data() + text.length(), nullptr, ImVec2(align, 0.0f), &clip);
		ImGui::PopStyleColor();
	};

	const ImU32 text_color = ImGui::GetColorU32(enabled ? ImGuiCol_Text : ImGuiCol_TextDisabled);
	const float icon_width = icon ? LayoutScale(30.0f) : 0.0f;
	if (icon)
		draw_text(min.x, min.x + icon_width, min.y, icon, text_color);
	draw_text(min.x + icon_width, value.empty() ? max.x : (value_left - LayoutScale(5.0f)), min.y, title, text_color);
	if (!value.empty())
	{
		draw_text(value_start, value_end, min.y, value,
			(highlight_value && enabled) ? ImGui::GetColorU32(ImGuiFullscreen::UITextHighlightColor) : text_color);
	}
	if (adjust && enabled)
	{
		draw_text(value_left, value_start, min.y, ICON_FA_CARET_LEFT, text_color, 0.4f);
		draw_text(value_end, max.x, min.y, ICON_FA_CARET_RIGHT, text_color, 0.6f);
	}
	ImGui::PopFont();

	return pressed;
}

static void DrawNote(const char* text)
{
	const ImVec2 padding(LayoutScale(ImGuiFullscreen::LAYOUT_MENU_BUTTON_X_PADDING, 6.0f));
	const float wrap_width = ImGui::GetContentRegionAvail().x - padding.x * 2.0f;
	const ImVec2 pos(ImGui::GetCursorScreenPos());
	const ImVec2 size(g_medium_font.first->CalcTextSizeA(g_medium_font.second, std::numeric_limits<float>::max(), wrap_width, text));
	ImGuiFullscreen::AddTextWithShadow(ImGui::GetWindowDrawList(), g_medium_font, pos + padding,
		ImGui::GetColorU32(ImGuiCol_TextDisabled), text, nullptr, wrap_width);
	ImGui::Dummy(ImVec2(wrap_width, size.y + padding.y * 2.0f));
}

static bool DrawToggleRow(const char* icon, const char* title, bool* value, bool enabled = true, bool highlight = false)
{
	s32 adjust;
	const bool pressed = DrawRow(icon, title, *value ? FSUI_VSTR("On") : FSUI_VSTR("Off"), enabled, &adjust, highlight);
	const bool new_value = pressed ? !*value : ((adjust != 0) ? (adjust > 0) : *value);
	if (new_value == *value)
		return false;

	*value = new_value;
	return true;
}

/// Returns the new value, if it was changed directly. Selecting the row asks for a number and calls the callback.
static std::optional<s32> DrawNumberRow(const char* icon, const char* title, s32 value, s32 min_value, s32 max_value, s32 step,
	const char* format, bool highlight, std::function<void(s32)> set_value)
{
	s32 adjust;
	if (DrawRow(icon, title, TinyString::from_format(fmt::runtime(format), value).view(), true, &adjust, highlight))
	{
		ImGuiFullscreen::OpenInputStringDialog(title,
			fmt::format(FSUI_FSTR("Enter a number from {} to {}."), min_value, max_value), std::string(), FSUI_STR("OK"),
			[min_value, max_value, set_value = std::move(set_value)](std::string text) {
				if (const std::optional<s32> number = StringUtil::FromChars<s32>(StringUtil::StripWhitespace(text)))
					set_value(std::clamp(*number, min_value, max_value));
			},
			std::to_string(value), InputFilterType::Numeric);
		return std::nullopt;
	}

	if (adjust == 0)
		return std::nullopt;

	// Go to multiples of the step.
	const s32 target = (adjust > 0) ? ((value / step) + 1) * step : ((value + step - 1) / step - 1) * step;
	const s32 new_value = std::clamp(target, min_value, max_value);
	return (new_value != value) ? std::optional<s32>(new_value) : std::nullopt;
}

static void DrawGameToggle(const char* icon, const char* title, const char* section, const char* key, bool default_value)
{
	bool value = GetBoolSetting(section, key, default_value);
	if (DrawToggleRow(icon, title, &value, true, HasGameSetting(section, key)))
	{
		s_qm.settings->SetBoolValue(section, key, value);
		SetGameSettingsDirty();
	}
}

static void DrawGameNumber(const char* icon, const char* title, const char* section, const char* key, s32 default_value, s32 min_value,
	s32 max_value, s32 step, const char* format = "{}", const char* enable_key = nullptr)
{
	const auto set_value = [section, key, enable_key](s32 value) {
		if (!s_qm.settings)
			return;

		s_qm.settings->SetIntValue(section, key, value);
		if (enable_key && !GetBoolSetting(section, enable_key, false))
			s_qm.settings->SetBoolValue(section, enable_key, true);
		SetGameSettingsDirty();
	};

	const std::optional<s32> value = DrawNumberRow(icon, title, GetIntSetting(section, key, default_value), min_value, max_value, step,
		format, HasGameSetting(section, key), set_value);
	if (value.has_value())
		set_value(*value);
}

/// Scale settings like 1.5, which are shown as 150%.
static void DrawGamePercentage(
	const char* icon, const char* title, const char* section, const char* key, float default_value, s32 min_value, s32 max_value, s32 step)
{
	const auto set_value = [section, key](s32 value) {
		if (!s_qm.settings)
			return;

		s_qm.settings->SetFloatValue(section, key, static_cast<float>(value) / 100.0f);
		SetGameSettingsDirty();
	};

	const s32 current = static_cast<s32>(std::round(GetFloatSetting(section, key, default_value) * 100.0f));
	const std::optional<s32> value =
		DrawNumberRow(icon, title, current, min_value, max_value, step, "{}%", HasGameSetting(section, key), set_value);
	if (value.has_value())
		set_value(*value);
}

static void DrawGameChoice(const char* icon, const char* title, const char* section, const char* key, const char* default_value,
	std::span<const ChoiceOption> options)
{
	const std::string current = GetSetting(section, key, default_value);
	const std::optional<float> current_number = StringUtil::FromChars<float>(current);
	s32 index = -1;
	for (size_t i = 0; i < options.size(); i++)
	{
		// Numbers can be written in different ways.
		const std::optional<float> number = StringUtil::FromChars<float>(std::string_view(options[i].value));
		if (current == options[i].value || (current_number.has_value() && number == current_number))
			index = static_cast<s32>(i);
	}

	const auto set_value = [section, key](const char* value) {
		if (!s_qm.settings)
			return;

		s_qm.settings->SetStringValue(section, key, value);
		SetGameSettingsDirty();
	};

	s32 adjust;
	if (DrawRow(icon, title, (index >= 0) ? Host::TranslateToStringView(TR_CONTEXT, options[index].name) : std::string_view(current), true, &adjust,
			HasGameSetting(section, key)))
	{
		ImGuiFullscreen::ChoiceDialogOptions choices;
		for (size_t i = 0; i < options.size(); i++)
			choices.emplace_back(Host::TranslateToString(TR_CONTEXT, options[i].name), static_cast<s32>(i) == index);

		OpenChoiceDialog(title, false, std::move(choices), [options, set_value](s32 choice, const std::string&, bool) {
			if (choice >= 0)
				set_value(options[choice].value);
			CloseChoiceDialog();
		});
	}
	else if (adjust != 0)
	{
		const s32 new_index = std::clamp(index + adjust, 0, static_cast<s32>(options.size()) - 1);
		if (new_index != index)
			set_value(options[new_index].value);
	}
}

static void DrawUseGeneralSettingsRow(std::span<const SettingKey> keys)
{
	if (DrawRow(ICON_FA_ARROW_ROTATE_LEFT, FSUI_VSTR("Use General Settings"), {}, AnyGameSetting(keys)))
	{
		for (const SettingKey& it : keys)
			s_qm.settings->DeleteValue(it.section, it.key);
		SetGameSettingsDirty();
	}
}

//////////////////////////////////////////////////////////////////////////
// Save states
//////////////////////////////////////////////////////////////////////////

static void ClearPreview()
{
	if (s_qm.preview.preview_texture)
		FullscreenUI::s_cleanup_textures.push_back(std::move(s_qm.preview.preview_texture));
	s_qm.preview = {};
	s_qm.preview_slot = 0;
}

static void RefreshSaveStates()
{
	s_qm.save_states = VMManager::GetSaveStates(s_qm.serial, s_qm.crc);
	s_qm.save_states_size = 0;
	for (const VMManager::SaveStateInfo& state : s_qm.save_states)
		s_qm.save_states_size += state.size;
	ClearPreview();
}

static std::string FormatSize(s64 size)
{
	const double mb = static_cast<double>(size) / 1048576.0;
	return (mb >= 1024.0) ? fmt::format("{:.2f} GB", mb / 1024.0) : fmt::format("{:.1f} MB", mb);
}

static void DrawSaveStatesPage()
{
	const s32 slot = SaveStateSelectorUI::GetCurrentSlot();
	const auto state = std::find_if(s_qm.save_states.begin(), s_qm.save_states.end(),
		[slot](const VMManager::SaveStateInfo& it) { return it.slot == slot && !it.backup; });
	const bool has_state = (state != s_qm.save_states.end());
	const bool can_load = has_state && !Achievements::IsHardcoreModeActive();

	// Wait a bit when going through the slots quickly, because reading the picture takes some time.
	if (s_qm.preview_slot != slot)
	{
		ClearPreview();
		s_qm.preview_slot = slot;
		s_qm.preview_timer.Reset();
		if (has_state)
			FullscreenUI::InitializeSaveStateListEntry(&s_qm.preview, *state);
	}
	if (has_state && !s_qm.preview.preview_loaded && s_qm.preview_timer.GetTimeSeconds() >= PREVIEW_LOAD_DELAY)
		FullscreenUI::LoadSaveStateListEntryPreview(&s_qm.preview);

	{
		const float padding = LayoutScale(ImGuiFullscreen::LAYOUT_MENU_BUTTON_X_PADDING);
		const ImVec2 image_size(LayoutScale(240.0f, 180.0f));
		const ImVec2 pos(ImGui::GetCursorScreenPos() + ImVec2(padding, 0.0f));
		const ImVec2 area(ImGui::GetContentRegionAvail().x - padding * 2.0f, image_size.y);
		ImDrawList* const dl = ImGui::GetWindowDrawList();
		dl->AddRectFilled(pos, pos + image_size, IM_COL32(0, 0, 0, 120));
		if (const GSTexture* const texture = s_qm.preview.preview_texture.get())
		{
			const ImRect rect(CenterImage(ImRect(pos, pos + image_size),
				ImVec2(static_cast<float>(texture->GetWidth()), static_cast<float>(texture->GetHeight()))));
			dl->AddImage(reinterpret_cast<ImTextureID>(texture->GetNativeHandle()), rect.Min, rect.Max);
		}

		const float text_x = pos.x + image_size.x + padding;
		const std::string text = has_state ? fmt::format("{}\n\n{}", s_qm.preview.summary, FormatSize(state->size)) :
		                                     FSUI_STR("No save present in this slot.");
		ImGuiFullscreen::AddTextWithShadow(dl, g_medium_font, ImVec2(text_x, pos.y), ImGui::GetColorU32(ImGuiCol_Text), text.c_str(),
			nullptr, pos.x + area.x - text_x);
		ImGui::Dummy(ImVec2(area.x, image_size.y + LayoutScale(8.0f)));
	}

	const std::optional<s32> new_slot = DrawNumberRow(ICON_FA_BOOKMARK, FSUI_CSTR("Slot"), slot, 1, VMManager::NUM_SAVE_STATE_SLOTS, 1,
		"{}", false, [](s32 value) { SaveStateSelectorUI::SetCurrentSlot(value); });
	if (new_slot.has_value())
		SaveStateSelectorUI::SetCurrentSlot(*new_slot);

	if (DrawRow(ICON_FA_FOLDER_OPEN, FSUI_VSTR("Load State"), {}, can_load))
	{
		SaveStateSelectorUI::LoadCurrentSlot();
		FullscreenUI::ReturnToMainWindow();
		return;
	}

	if (DrawRow(ICON_FA_FLOPPY_DISK, has_state ? FSUI_VSTR("Save State (Replaces This One)") : FSUI_VSTR("Save State"), {}, s_qm.crc != 0))
	{
		SaveStateSelectorUI::SaveCurrentSlot();
		FullscreenUI::ReturnToMainWindow();
		return;
	}

	const std::optional<s32> empty_slot = VMManager::GetFirstEmptySaveStateSlot(s_qm.save_states);
	if (DrawRow(ICON_FA_DOWNLOAD, FSUI_VSTR("Save To First Empty Slot"), empty_slot ? TinyString::from_format("{}", *empty_slot).view() : "",
			s_qm.crc != 0 && empty_slot.has_value()))
	{
		SaveStateSelectorUI::SetCurrentSlot(*empty_slot);
		SaveStateSelectorUI::SaveCurrentSlot();
		FullscreenUI::ReturnToMainWindow();
		return;
	}

	if (DrawRow(ICON_FA_TRASH, FSUI_VSTR("Delete This State"), {}, has_state))
	{
		OpenConfirmMessageDialog(FSUI_STR("Delete Save State"),
			fmt::format(FSUI_FSTR("Delete the save state in slot {}? It can't be recovered."), slot),
			[path = state->path](bool confirmed) {
				if (confirmed)
				{
					if (!FileSystem::DeleteFilePath(path.c_str()))
						ShowToast(ICON_FA_TRIANGLE_EXCLAMATION, FSUI_STR("Failed to delete save state."));
					RefreshSaveStates();
				}
			},
			false);
	}

	if (DrawRow(ICON_FA_BOX_ARCHIVE, FSUI_VSTR("Empty All Slots"), FormatSize(s_qm.save_states_size), !s_qm.save_states.empty()))
	{
		OpenConfirmMessageDialog(FSUI_STR("Empty All Slots"),
			fmt::format(FSUI_FSTR("Delete all {} save states of this game, including backups and the resume state? This frees {}, and they can't be recovered."),
				s_qm.save_states.size(), FormatSize(s_qm.save_states_size)),
			[](bool confirmed) {
				if (confirmed)
				{
					VMManager::DeleteSaveStates(s_qm.serial.c_str(), s_qm.crc, true);
					RefreshSaveStates();
				}
			},
			false);
	}

	if (DrawRow(ICON_FA_TABLE_CELLS_LARGE, FSUI_VSTR("Show All States"), ICON_FA_CHEVRON_RIGHT, can_load || !s_qm.save_states.empty()))
	{
		if (FullscreenUI::OpenSaveStateSelector(!Achievements::IsHardcoreModeActive()))
			FullscreenUI::s_current_main_window = FullscreenUI::MainWindowType::None;
	}
}

//////////////////////////////////////////////////////////////////////////
// Graphics
//////////////////////////////////////////////////////////////////////////

static void DrawGraphicsPage()
{
	static constexpr const ChoiceOption resolutions[] = {
		{FSUI_NSTR("Native (PS2)"), "1.000000"},
		{"2x (~720px/HD)", "2.000000"},
		{"3x (~1080px/FHD)", "3.000000"},
		{"4x (~1440px/QHD)", "4.000000"},
		{"5x (~1800px/QHD+)", "5.000000"},
		{"6x (~2160px/4K UHD)", "6.000000"},
		{"7x (~2520px)", "7.000000"},
		{"8x (~2880px/5K UHD)", "8.000000"},
		{"9x", "9.000000"},
		{"10x", "10.000000"},
		{"11x", "11.000000"},
		{"12x", "12.000000"},
	};
	static constexpr const ChoiceOption aspect_ratios[] = {
		{FSUI_NSTR("Stretch To Window"), "Stretch"},
		{FSUI_NSTR("Automatic"), "Auto 4:3/3:2"},
		{"4:3", "4:3"},
		{"16:9", "16:9"},
		{"10:7", "10:7"},
	};
	static constexpr const ChoiceOption texture_filters[] = {
		{FSUI_NSTR("Nearest"), "0"},
		{FSUI_NSTR("Bilinear (Forced)"), "1"},
		{FSUI_NSTR("Bilinear (PS2)"), "2"},
		{FSUI_NSTR("Bilinear (Forced excluding sprite)"), "3"},
	};
	static constexpr const ChoiceOption anisotropic_filters[] = {
		{FSUI_NSTR("Off"), "0"},
		{"2x", "2"},
		{"4x", "4"},
		{"8x", "8"},
		{"16x", "16"},
	};
	static constexpr const ChoiceOption blending[] = {
		{FSUI_NSTR("Minimum"), "0"},
		{FSUI_NSTR("Basic (Recommended)"), "1"},
		{FSUI_NSTR("Medium"), "2"},
		{FSUI_NSTR("High"), "3"},
		{FSUI_NSTR("Full (Slow)"), "4"},
		{FSUI_NSTR("Maximum (Very Slow)"), "5"},
	};
	static constexpr const ChoiceOption cas_modes[] = {
		{FSUI_NSTR("Off"), "0"},
		{FSUI_NSTR("Sharpen Only"), "1"},
		{FSUI_NSTR("Sharpen and Resize"), "2"},
	};
	static constexpr const ChoiceOption tv_shaders[] = {
		{FSUI_NSTR("Off"), "0"},
		{FSUI_NSTR("Scanline Filter"), "1"},
		{FSUI_NSTR("Diagonal Filter"), "2"},
		{FSUI_NSTR("Triangular Filter"), "3"},
		{FSUI_NSTR("Wave Filter"), "4"},
		{FSUI_NSTR("Lottes CRT"), "5"},
		{FSUI_NSTR("4xRGSS"), "6"},
		{FSUI_NSTR("NxAGSS"), "7"},
	};

	DrawGameChoice(ICON_FA_MAXIMIZE, FSUI_CSTR("Resolution"), GS_SECTION, "upscale_multiplier", "1.000000", resolutions);
	DrawGameChoice(ICON_FA_TV, FSUI_CSTR("Aspect Ratio"), GS_SECTION, "AspectRatio", "Auto 4:3/3:2", aspect_ratios);
	DrawGameChoice(ICON_FA_TABLE_CELLS, FSUI_CSTR("Texture Filtering"), GS_SECTION, "filter", "2", texture_filters);
	DrawGameChoice(ICON_FA_LAYER_GROUP, FSUI_CSTR("Anisotropic Filtering"), GS_SECTION, "MaxAnisotropy", "0", anisotropic_filters);
	DrawGameChoice(ICON_FA_DROPLET, FSUI_CSTR("Blending Accuracy"), GS_SECTION, "accurate_blending_unit", "1", blending);
	DrawGameToggle(ICON_FA_EYE, FSUI_CSTR("FXAA"), GS_SECTION, "fxaa", false);
	DrawGameChoice(ICON_FA_GEM, FSUI_CSTR("Sharpening"), GS_SECTION, "CASMode", "0", cas_modes);
	DrawGameNumber(ICON_FA_PENCIL, FSUI_CSTR("Sharpness"), GS_SECTION, "CASSharpness", 50, 0, 100, 5, "{}%");
	DrawGameChoice(ICON_FA_TV, FSUI_CSTR("TV Shader"), GS_SECTION, "TVShader", "0", tv_shaders);
	DrawUseGeneralSettingsRow(s_graphics_keys);
	DrawNote(FSUI_CSTR("Saved for this game only. The resolution and filtering change when the game continues."));
}

static void DrawPicturePage()
{
	// Changing a number turns the effects on, because it wouldn't do anything otherwise.
	static constexpr const char* enable_key = "ShadeBoost";
	DrawGameToggle(ICON_FA_WAND_MAGIC_SPARKLES, FSUI_CSTR("Picture Effects"), GS_SECTION, enable_key, false);
	DrawGameNumber(ICON_FA_SUN, FSUI_CSTR("Brightness"), GS_SECTION, "ShadeBoost_Brightness", 50, 1, 100, 1, "{}", enable_key);
	DrawGameNumber(ICON_FA_LIGHTBULB, FSUI_CSTR("Contrast"), GS_SECTION, "ShadeBoost_Contrast", 50, 1, 100, 1, "{}", enable_key);
	DrawGameNumber(ICON_FA_DROPLET, FSUI_CSTR("Color Intensity"), GS_SECTION, "ShadeBoost_Saturation", 50, 1, 100, 1, "{}", enable_key);
	DrawGameNumber(ICON_FA_DROPLET_SLASH, FSUI_CSTR("Gamma"), GS_SECTION, "ShadeBoost_Gamma", 50, 1, 100, 1, "{}", enable_key);
	DrawGameNumber(ICON_FA_GEM, FSUI_CSTR("Vibrance"), GS_SECTION, "ShadeBoost_Vibrance", 0, 0, 100, 5, "{}", enable_key);
	DrawGameNumber(ICON_FA_STAR, FSUI_CSTR("Bloom"), GS_SECTION, "ShadeBoost_Bloom", 0, 0, 100, 5, "{}", enable_key);
	DrawGameNumber(ICON_FA_FILM, FSUI_CSTR("Tone Mapping"), GS_SECTION, "ShadeBoost_ToneMapping", 0, 0, 100, 5, "{}", enable_key);
	DrawGameNumber(ICON_FA_CROP, FSUI_CSTR("Vignette"), GS_SECTION, "ShadeBoost_Vignette", 0, 0, 100, 5, "{}", enable_key);
	DrawUseGeneralSettingsRow(s_picture_keys);
	DrawNote(FSUI_CSTR("Saved for this game only. 50 is normal for the first four numbers, and 0 is off for the others."));
}

//////////////////////////////////////////////////////////////////////////
// Sound and speed
//////////////////////////////////////////////////////////////////////////

static void DrawSoundPage()
{
	// The volume is for all games, unless this one has its own already.
	static constexpr const char* section = "SPU2/Output";
	const auto apply = [](auto set_game, auto set_base, const char* key) {
		if (HasGameSetting(section, key))
		{
			set_game();
			SetGameSettingsDirty();
		}
		else
		{
			set_base();
			FullscreenUI::SetSettingsChanged(nullptr);
		}
	};
	const auto draw_volume = [&apply](const char* icon, const char* title, const char* key) {
		const auto set_value = [key, &apply](s32 value) {
			apply([&]() { s_qm.settings->SetIntValue(section, key, value); }, [&]() { Host::SetBaseIntSettingValue(section, key, value); }, key);
		};
		const auto set_value_later = [key](s32 value) {
			if (HasGameSetting(section, key))
			{
				s_qm.settings->SetIntValue(section, key, value);
				SetGameSettingsDirty();
			}
			else
			{
				Host::SetBaseIntSettingValue(section, key, value);
				FullscreenUI::SetSettingsChanged(nullptr);
			}
		};
		const std::optional<s32> value = DrawNumberRow(
			icon, title, GetIntSetting(section, key, 100), 0, 200, 5, "{}%", HasGameSetting(section, key), set_value_later);
		if (value.has_value())
			set_value(*value);
	};

	draw_volume(ICON_FA_VOLUME_HIGH, FSUI_CSTR("Volume"), "StandardVolume");
	draw_volume(ICON_FA_FORWARD_FAST, FSUI_CSTR("Fast Forward Volume"), "FastForwardVolume");

	bool muted = GetBoolSetting(section, "OutputMuted", false);
	if (DrawToggleRow(ICON_FA_VOLUME_XMARK, FSUI_CSTR("Mute"), &muted, true, HasGameSetting(section, "OutputMuted")))
	{
		apply([&]() { s_qm.settings->SetBoolValue(section, "OutputMuted", muted); },
			[&]() { Host::SetBaseBoolSettingValue(section, "OutputMuted", muted); }, "OutputMuted");
	}
}

static void DrawSpeedPage()
{
	static constexpr const std::pair<LimiterModeType, const char*> modes[] = {
		{LimiterModeType::Slomo, FSUI_NSTR("Slow Motion")},
		{LimiterModeType::Nominal, FSUI_NSTR("Normal")},
		{LimiterModeType::Turbo, FSUI_NSTR("Fast Forward")},
		{LimiterModeType::Unlimited, FSUI_NSTR("Unlimited")},
	};

	const LimiterModeType current = VMManager::GetLimiterMode();
	s32 index = 1;
	for (size_t i = 0; i < std::size(modes); i++)
	{
		if (modes[i].first == current)
			index = static_cast<s32>(i);
	}

	const auto set_mode = [](s32 choice) {
		Host::RunOnCPUThread([mode = modes[choice].first]() {
			if (VMManager::HasValidVM())
				VMManager::SetLimiterMode(mode);
		});
	};

	s32 adjust;
	if (DrawRow(ICON_FA_FORWARD_FAST, FSUI_VSTR("Speed"), Host::TranslateToStringView(TR_CONTEXT, modes[index].second), true, &adjust))
	{
		ImGuiFullscreen::ChoiceDialogOptions choices;
		for (size_t i = 0; i < std::size(modes); i++)
			choices.emplace_back(Host::TranslateToString(TR_CONTEXT, modes[i].second), static_cast<s32>(i) == index);
		OpenChoiceDialog(FSUI_STR("Speed"), false, std::move(choices), [set_mode](s32 choice, const std::string&, bool) {
			if (choice >= 0)
				set_mode(choice);
			CloseChoiceDialog();
		});
	}
	else if (adjust != 0)
	{
		set_mode(std::clamp(index + adjust, 0, static_cast<s32>(std::size(modes)) - 1));
	}

	static constexpr const char* section = "Framerate";
	DrawGamePercentage(ICON_FA_PLAY, FSUI_CSTR("Normal Speed"), section, "NominalScalar", 1.0f, 5, 1000, 5);
	DrawGamePercentage(ICON_FA_FORWARD, FSUI_CSTR("Fast Forward Speed"), section, "TurboScalar", 2.0f, 5, 1000, 25);
	DrawGamePercentage(ICON_PF_SLOW_MOTION, FSUI_CSTR("Slow Motion Speed"), section, "SlomoScalar", 0.5f, 5, 1000, 5);

	static constexpr const SettingKey keys[] = {{section, "NominalScalar"}, {section, "TurboScalar"}, {section, "SlomoScalar"}};
	DrawUseGeneralSettingsRow(keys);
}

//////////////////////////////////////////////////////////////////////////
// Cheats
//////////////////////////////////////////////////////////////////////////

static void SwitchPage(QuickMenuPage page);

static void RefreshCheats()
{
	const std::string serial = VMManager::GetSerialForGameSettings();
	s_qm.cheats = Patch::GetPatchInfo(
		serial, s_qm.crc, true, GetBoolSetting("EmuCore", "ShowCheatsForAllCRCs", false), &s_qm.num_unlabelled_cheats);
	s_qm.enabled_cheats = s_qm.settings->GetStringList(Patch::CHEATS_CONFIG_SECTION, Patch::PATCH_ENABLE_CONFIG_KEY);
	s_qm.favorite_cheats = s_qm.settings->GetStringList(Patch::CHEATS_CONFIG_SECTION, Patch::CHEAT_FAVORITE_CONFIG_KEY);
	Patch::SortCheats(&s_qm.cheats, *s_qm.settings);

	// Only the ones which still exist.
	const std::vector<std::string> hidden_names = s_qm.settings->GetStringList(Patch::CHEATS_CONFIG_SECTION, Patch::CHEAT_HIDDEN_CONFIG_KEY);
	s_qm.hidden_cheats = {};
	std::erase_if(s_qm.cheats, [&hidden_names](const Patch::PatchInfo& pi) {
		if (std::find(hidden_names.begin(), hidden_names.end(), pi.name) == hidden_names.end())
			return false;
		s_qm.hidden_cheats.push_back(pi.name);
		return true;
	});
}

static void HideCheat(const std::string& name_in_list)
{
	// Refreshing the list can free the name.
	const std::string name = name_in_list;
	Patch::SetCheatHidden(*s_qm.settings, name, true);
	SetGameSettingsDirty();
	RefreshCheats();
}

static bool IsFavoriteCheat(const std::string& name)
{
	return std::find(s_qm.favorite_cheats.begin(), s_qm.favorite_cheats.end(), name) != s_qm.favorite_cheats.end();
}

static void ReloadCheats()
{
	SetGameSettingsDirty();
	RefreshCheats();
	Host::RunOnCPUThread([]() {
		if (VMManager::HasValidVM())
			VMManager::ReloadPatches(true, false, false, false);
	});
}

static void OpenRemoveCheatDialog(const std::string& name)
{
	OpenConfirmMessageDialog(FSUI_STR("Remove Cheat"),
		fmt::format(FSUI_FSTR("Remove \"{}\" for good? It gets deleted from the cheat file, and has to be loaded again if you want it back."), name),
		[name](bool confirmed) {
			if (!confirmed || !s_qm.settings)
				return;

			Error error;
			const bool removed = Patch::RemoveCheat(name, VMManager::GetSerialForGameSettings(), s_qm.crc,
				GetBoolSetting("EmuCore", "ShowCheatsForAllCRCs", false), *s_qm.settings, &error);
			ReloadCheats();
			if (!removed)
				OpenInfoMessageDialog(FSUI_STR("Remove Cheat"), error.GetDescription());
		},
		false);
}

static void OpenCheatOptions(size_t index)
{
	const std::string name = s_qm.cheats[index].name;
	ImGuiFullscreen::ChoiceDialogOptions options;
	options.emplace_back(
		IsFavoriteCheat(name) ? FSUI_ICONSTR(ICON_FA_STAR, "Remove From Favorites") : FSUI_ICONSTR(ICON_FA_STAR, "Add To Favorites"), false);
	options.emplace_back(FSUI_ICONSTR(ICON_FA_EYE_SLASH, "Hide"), false);
	options.emplace_back(FSUI_ICONSTR(ICON_FA_ARROW_UP, "Move Up"), false);
	options.emplace_back(FSUI_ICONSTR(ICON_FA_ARROW_DOWN, "Move Down"), false);
	options.emplace_back(FSUI_ICONSTR(ICON_FA_TRASH, "Remove"), false);

	OpenChoiceDialog(name, false, std::move(options), [name](s32 choice, const std::string&, bool) {
		// Closing the dialog destroys this callback, along with what it captured.
		const std::string cheat_name = name;
		CloseChoiceDialog();
		if (choice < 0 || !s_qm.settings)
			return;

		if (choice == 1)
		{
			HideCheat(cheat_name);
			return;
		}
		if (choice == 4)
		{
			OpenRemoveCheatDialog(cheat_name);
			return;
		}

		if (choice == 0)
			Patch::SetCheatFavorite(*s_qm.settings, cheat_name, !IsFavoriteCheat(cheat_name));
		else
			Patch::MoveCheat(*s_qm.settings, s_qm.cheats, cheat_name, (choice == 2) ? -1 : 1);
		SetGameSettingsDirty();
		RefreshCheats();

		// Stay on the same cheat, the first row is the switch for all of them.
		const auto it = std::find_if(s_qm.cheats.begin(), s_qm.cheats.end(), [&cheat_name](const Patch::PatchInfo& pi) { return pi.name == cheat_name; });
		if (it != s_qm.cheats.end())
			s_qm.rows[static_cast<size_t>(QuickMenuPage::Cheats)] = static_cast<s32>(std::distance(s_qm.cheats.begin(), it)) + 1;
	});
}

static void ImportCheatFile(const std::string& path, bool replace)
{
	if (!s_qm.settings)
		return;

	Error error;
	u32 count = 0;
	if (!Patch::ImportCheatFile(path, VMManager::GetSerialForGameSettings(), s_qm.crc, replace, *s_qm.settings, &count, &error))
	{
		OpenInfoMessageDialog(FSUI_STR("Load Cheat File"), error.GetDescription());
		return;
	}

	ReloadCheats();
	ShowToast(ICON_FA_FOLDER_OPEN, fmt::format(FSUI_FSTR("Loaded {} cheats from {}."), count, Path::GetFileName(path)));
}

static void OpenCheatFileSelector()
{
	const auto callback = [](const std::string& selected_path) {
		// Closing the selector frees the path it passed in.
		const std::string path = selected_path;
		CloseFileSelector();
		if (path.empty() || !s_qm.settings)
			return;

		if (s_qm.cheats.empty() && s_qm.hidden_cheats.empty() && s_qm.num_unlabelled_cheats == 0)
		{
			ImportCheatFile(path, false);
			return;
		}

		ImGuiFullscreen::OpenMessageDialog(FSUI_STR("Load Cheat File"),
			fmt::format(FSUI_FSTR("Add the cheats from {} to the current ones, or replace all of them?\n\nCheats with the same name are always replaced. The old files stay in the cheats folder as a backup."),
				Path::GetFileName(path)),
			[path](s32 choice) {
				if (choice == 0 || choice == 1)
					ImportCheatFile(path, choice == 1);
			},
			0, FSUI_ICONSTR(ICON_FA_PLUS, "Add"), FSUI_ICONSTR(ICON_FA_ARROWS_ROTATE, "Replace"), FSUI_ICONSTR(ICON_FA_XMARK, "Cancel"));
	};
	OpenFileSelector(FSUI_ICONSTR(ICON_FA_FOLDER_OPEN, "Load Cheat File"), false, callback, {"*.pnach"});
}

static void DrawCheatsPage()
{
	const bool hardcore = Achievements::IsHardcoreModeActive();
	bool cheats_enabled = GetBoolSetting("EmuCore", "EnableCheats", false);
	if (DrawToggleRow(ICON_FA_WAND_MAGIC_SPARKLES, FSUI_CSTR("Cheats"), &cheats_enabled, !hardcore, HasGameSetting("EmuCore", "EnableCheats")))
	{
		s_qm.settings->SetBoolValue("EmuCore", "EnableCheats", cheats_enabled);
		SetGameSettingsDirty();
	}

	for (size_t i = 0; i < s_qm.cheats.size(); i++)
	{
		const std::string& name = s_qm.cheats[i].name;
		const auto it = std::find(s_qm.enabled_cheats.begin(), s_qm.enabled_cheats.end(), name);
		const s32 row = s_qm.row_index;
		bool enabled = (it != s_qm.enabled_cheats.end());
		if (DrawToggleRow(IsFavoriteCheat(name) ? ICON_FA_STAR : " ", name.c_str(), &enabled, !hardcore))
		{
			if (enabled)
			{
				s_qm.settings->AddToStringList(Patch::CHEATS_CONFIG_SECTION, Patch::PATCH_ENABLE_CONFIG_KEY, name.c_str());
				s_qm.enabled_cheats.push_back(name);
				if (!cheats_enabled)
					s_qm.settings->SetBoolValue("EmuCore", "EnableCheats", true);
			}
			else
			{
				s_qm.settings->RemoveFromStringList(Patch::CHEATS_CONFIG_SECTION, Patch::PATCH_ENABLE_CONFIG_KEY, name.c_str());
				s_qm.enabled_cheats.erase(it);
			}
			SetGameSettingsDirty();
		}

		const bool focused = (s_qm.rows[static_cast<size_t>(QuickMenuPage::Cheats)] == row && ImGui::IsWindowFocused());
		if ((focused && (ImGui::Shortcut(ImGuiKey_NavGamepadMenu) || ImGui::Shortcut(ImGuiKey_F1))) ||
			ImGui::IsItemClicked(ImGuiMouseButton_Right))
		{
			OpenCheatOptions(i);
			break;
		}

		if (focused && (ImGui::Shortcut(ImGuiKey_NavGamepadContextMenu) || ImGui::Shortcut(ImGuiKey_Delete)))
		{
			HideCheat(name);
			break;
		}
	}

	if (!s_qm.hidden_cheats.empty() && DrawRow(ICON_FA_EYE_SLASH, FSUI_VSTR("Hidden Cheats"), TinyString::from_format("{}", s_qm.hidden_cheats.size())))
	{
		SwitchPage(QuickMenuPage::HiddenCheats);
		return;
	}

	if (DrawRow(ICON_FA_FOLDER_OPEN, FSUI_VSTR("Load Cheat File..."), {}, !hardcore))
		OpenCheatFileSelector();

	if (hardcore)
		DrawNote(FSUI_CSTR("Cheats can't be used in Hardcore Mode."));
	else if (s_qm.num_unlabelled_cheats > 0)
		DrawNote(SmallString::from_format(FSUI_FSTR("{} codes without a name are always on while cheats are on."), s_qm.num_unlabelled_cheats).c_str());
	else if (s_qm.cheats.empty() && s_qm.hidden_cheats.empty())
		DrawNote(FSUI_CSTR("There are no cheats for this game yet. Load a .pnach file made for it."));
}

static void DrawHiddenCheatsPage()
{
	std::string shown_name;
	for (const std::string& name : s_qm.hidden_cheats)
	{
		const bool enabled = std::find(s_qm.enabled_cheats.begin(), s_qm.enabled_cheats.end(), name) != s_qm.enabled_cheats.end();
		if (DrawRow(ICON_FA_EYE_SLASH, name, enabled ? FSUI_VSTR("On") : FSUI_VSTR("Off")))
			shown_name = name;
	}
	const bool show_all = DrawRow(ICON_FA_EYE, FSUI_VSTR("Show All"), {}, !s_qm.hidden_cheats.empty());
	DrawNote(FSUI_CSTR("Select a cheat to show it in the list again. Hidden cheats stay on or off."));

	if (!show_all && shown_name.empty())
		return;

	for (const std::string& name : s_qm.hidden_cheats)
	{
		if (show_all || name == shown_name)
			Patch::SetCheatHidden(*s_qm.settings, name, false);
	}
	SetGameSettingsDirty();
	RefreshCheats();
	if (s_qm.hidden_cheats.empty())
		SwitchPage(QuickMenuPage::Cheats);
}

//////////////////////////////////////////////////////////////////////////
// Achievements and main page
//////////////////////////////////////////////////////////////////////////

static void DrawAchievementsPage()
{
	SmallString summary;
	{
		const auto lock = Achievements::GetLock();
		u32 unlocked, total;
		if (Achievements::GetUnlockCounts(&unlocked, &total))
			summary.format("{} / {}", unlocked, total);
	}

	if (DrawRow(ICON_FA_TROPHY, FSUI_VSTR("Achievement List"), summary.view(), Achievements::HasAchievements()))
		FullscreenUI::OpenAchievementsWindow();
	if (DrawRow(ICON_FA_STOPWATCH, FSUI_VSTR("Leaderboards"), {}, Achievements::HasLeaderboards()))
		FullscreenUI::OpenLeaderboardsWindow();
	if (DrawRow(ICON_FA_FILE_EXPORT, FSUI_VSTR("Export Achievement Rules"), {}, Achievements::HasAchievements()))
	{
		Error error;
		const std::string path = Achievements::ExportRules(&error);
		if (path.empty())
			OpenInfoMessageDialog(FSUI_STR("Export Achievement Rules"), error.GetDescription());
		else
			ShowToast(FSUI_STR("Achievement rules saved"),
				fmt::format("{}/{}", Path::GetFileName(Achievements::GetRulesFolder()), Path::GetFileName(path)));
	}

	const auto draw_toggle = [](const char* icon, const char* title, const char* key) {
		bool value = Host::GetBaseBoolSettingValue("Achievements", key, true);
		if (DrawToggleRow(icon, title, &value))
		{
			Host::SetBaseBoolSettingValue("Achievements", key, value);
			FullscreenUI::SetSettingsChanged(nullptr);
		}
	};
	draw_toggle(ICON_FA_BELL, FSUI_CSTR("Achievement Notifications"), "Notifications");
	draw_toggle(ICON_FA_LIST, FSUI_CSTR("Leaderboard Notifications"), "LeaderboardNotifications");
	draw_toggle(ICON_FA_BULLSEYE, FSUI_CSTR("Challenges And Progress On Screen"), "Overlays");

	if (!Achievements::IsActive())
		DrawNote(FSUI_CSTR("Achievements are turned off, or you aren't logged in. This can be changed in the settings."));
	else if (!Achievements::HasAchievementsOrLeaderboards())
		DrawNote(FSUI_CSTR("This game has no achievements."));
}

static void SwitchPage(QuickMenuPage page)
{
	s_qm.page = page;
	if (page == QuickMenuPage::SaveStates)
		RefreshSaveStates();
	else if (page == QuickMenuPage::Cheats || page == QuickMenuPage::HiddenCheats)
		RefreshCheats();
	QueueResetFocus(FocusResetType::WindowChanged);
}

static constexpr const std::pair<const char*, const char*> s_page_titles[] = {
	{ICON_FA_BARS, FSUI_NSTR("Quick Menu")},
	{ICON_FA_FLOPPY_DISK, FSUI_NSTR("Save States")},
	{ICON_FA_TV, FSUI_NSTR("Graphics")},
	{ICON_FA_PAINTBRUSH, FSUI_NSTR("Picture")},
	{ICON_FA_VOLUME_HIGH, FSUI_NSTR("Sound")},
	{ICON_FA_FORWARD_FAST, FSUI_NSTR("Speed")},
	{ICON_FA_WAND_MAGIC_SPARKLES, FSUI_NSTR("Cheats")},
	{ICON_FA_TROPHY, FSUI_NSTR("Achievements")},
	{ICON_FA_EYE_SLASH, FSUI_NSTR("Hidden Cheats")},
};
static_assert(std::size(s_page_titles) == static_cast<size_t>(QuickMenuPage::Count));

static void DrawMainPage()
{
	if (DrawRow(ICON_FA_PLAY, FSUI_VSTR("Resume Game"), {}))
	{
		FullscreenUI::ReturnToMainWindow();
		return;
	}

	for (size_t i = 1; i <= static_cast<size_t>(QuickMenuPage::Achievements); i++)
	{
		if (DrawRow(s_page_titles[i].first, Host::TranslateToStringView(TR_CONTEXT, s_page_titles[i].second), ICON_FA_CHEVRON_RIGHT))
		{
			SwitchPage(static_cast<QuickMenuPage>(i));
			return;
		}
	}

	if (DrawRow(ICON_FA_GEARS, FSUI_VSTR("Full Pause Menu"), ICON_FA_CHEVRON_RIGHT))
	{
		FullscreenUI::CloseQuickMenu();
		FullscreenUI::s_pause_menu_was_open = true;
		FullscreenUI::OpenPauseSubMenu(FullscreenUI::PauseSubMenu::None);
		return;
	}

	if (DrawRow(ICON_FA_POWER_OFF, FSUI_VSTR("Close Game"), {}))
		FullscreenUI::RequestShutdown(EmuConfig.SaveStateOnShutdown);
}

//////////////////////////////////////////////////////////////////////////
// Window
//////////////////////////////////////////////////////////////////////////

void FullscreenUI::ToggleQuickMenu()
{
	if (!VMManager::HasValidVM())
		return;

	MTGS::RunOnGSThread([]() {
		if (s_current_main_window == MainWindowType::QuickMenu)
		{
			// Not while typing a number, etc.
			if (!AreAnyDialogsOpen() && !ImGuiFullscreen::IsInputDialogOpen() && !ImGuiFullscreen::IsMessageBoxDialogOpen())
				ReturnToMainWindow();
			return;
		}

		if (!ImGuiManager::InitializeFullscreenUI() || s_current_main_window != MainWindowType::None || AreAnyDialogsOpen())
			return;

		if (SaveStateSelectorUI::IsOpen())
			SaveStateSelectorUI::Close();

		PauseForMenuOpen(false);
		ForceKeyNavEnabled();
		SwitchToQuickMenu();
	});
}

void FullscreenUI::SwitchToQuickMenu()
{
	// Start from the top when the game was changed.
	if (s_qm.serial != s_current_disc_serial || s_qm.crc != s_current_disc_crc)
		ResetQuickMenu();
	s_qm.serial = s_current_disc_serial;
	s_qm.crc = s_current_disc_crc;

	// This might return here from another window.
	SaveGameSettings();

	s_qm.settings = std::make_unique<INISettingsInterface>(VMManager::GetGameSettingsPath(VMManager::GetSerialForGameSettings(), s_qm.crc));
	if (FileSystem::FileExists(s_qm.settings->GetFileName().c_str()))
		s_qm.settings->Load();

	{
		auto lock = GameList::GetLock();
		const GameList::Entry* entry = GameList::GetEntryForPath(s_current_disc_path.c_str());
		s_qm.game_path = entry ? entry->path : std::string();
	}

	s_quick_menu_was_open = true;
	s_current_main_window = MainWindowType::QuickMenu;
	SwitchPage(s_qm.page);
}

void FullscreenUI::CloseQuickMenu()
{
	SaveGameSettings();
	ClearPreview();
	s_qm.settings.reset();
	s_qm.save_states = {};
	s_qm.cheats = {};
	s_qm.enabled_cheats = {};
	s_qm.favorite_cheats = {};
	s_quick_menu_was_open = false;
}

void FullscreenUI::ResetQuickMenu()
{
	s_qm.page = QuickMenuPage::Main;
	s_qm.rows = {};
	s_qm.serial = {};
	s_qm.crc = 0;
}

void FullscreenUI::DrawQuickMenu()
{
	if (!s_qm.settings)
	{
		ReturnToMainWindow();
		return;
	}

	const QuickMenuPage page = s_qm.page;
	float& content_height = s_qm.heights[static_cast<size_t>(page)];
	const float header_height = LayoutScale(58.0f);
	const float padding = LayoutScale(8.0f);
	const float list_height = std::min(
		(content_height > 0.0f) ? content_height : LayoutScale(400.0f), LayoutScale(QUICK_MENU_MAX_HEIGHT) - header_height - padding);

	const ImVec2 window_pos(g_layout_padding_left + LayoutScale(QUICK_MENU_MARGIN), g_layout_padding_top + LayoutScale(QUICK_MENU_MARGIN));
	const ImVec2 window_size(LayoutScale(QUICK_MENU_WIDTH), header_height + list_height + padding);
	if (BeginFullscreenWindow(window_pos, window_size, "quick_menu", ModAlpha(UIBackgroundColor, 0.88f), 10.0f, ImVec2(),
			ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
	{
		{
			ImDrawList* const dl = ImGui::GetWindowDrawList();
			const ImVec2 pos(window_pos + LayoutScale(15.0f, 8.0f));
			const float text_width = window_size.x - LayoutScale(30.0f);
			const auto& [icon, title] = s_page_titles[static_cast<size_t>(page)];
			ImGuiFullscreen::AddTextWithShadow(
				dl, g_large_font, pos, ImGui::GetColorU32(ImGuiCol_Text), IconStackString<256>(icon, title).c_str());

			const ImVec4 clip(pos.x, pos.y, pos.x + text_width, window_pos.y + header_height);
			ImGuiFullscreen::AddTextWithShadow(dl, g_medium_font, pos + ImVec2(0.0f, GetLineHeight(g_large_font)),
				ImGui::GetColorU32(ImGuiCol_TextDisabled), s_current_game_title.c_str(), nullptr, 0.0f, &clip);
		}

		ImGui::SetCursorPos(ImVec2(0.0f, header_height));
		if (ImGui::BeginChild(TinyString::from_format("page{}", static_cast<u32>(page)).c_str(), ImVec2(window_size.x, list_height),
				ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground))
		{
			s_qm.row_index = 0;
			s_qm.focused_row = false;
			s_qm.reset_focus = IsFocusResetQueued() && !ImGui::FindBlockingModal(ImGui::GetCurrentWindow());
			if (s_qm.reset_focus)
				ResetFocusHere();

			BeginMenuButtons(0, 0.0f, ImGuiFullscreen::LAYOUT_MENU_BUTTON_X_PADDING, 7.0f);
			switch (page)
			{
				case QuickMenuPage::Main:
					DrawMainPage();
					break;
				case QuickMenuPage::SaveStates:
					DrawSaveStatesPage();
					break;
				case QuickMenuPage::Graphics:
					DrawGraphicsPage();
					break;
				case QuickMenuPage::Picture:
					DrawPicturePage();
					break;
				case QuickMenuPage::Sound:
					DrawSoundPage();
					break;
				case QuickMenuPage::Speed:
					DrawSpeedPage();
					break;
				case QuickMenuPage::Cheats:
					DrawCheatsPage();
					break;
				case QuickMenuPage::Achievements:
					DrawAchievementsPage();
					break;
				case QuickMenuPage::HiddenCheats:
					DrawHiddenCheatsPage();
					break;
				default:
					break;
			}
			EndMenuButtons();
			content_height = ImGui::GetCursorPosY();

			// The row could be gone or disabled now, use the first one then.
			if (s_qm.reset_focus && !s_qm.focused_row && s_qm.rows[static_cast<size_t>(page)] != 0 && s_qm.page == page)
			{
				s_qm.rows[static_cast<size_t>(page)] = 0;
				QueueResetFocus(FocusResetType::WindowChanged);
			}

			if (s_current_main_window == MainWindowType::QuickMenu && !ImGui::IsPopupOpen(0u, ImGuiPopupFlags_AnyPopup))
				ImGui::NavMoveRequestTryWrapping(ImGui::GetCurrentWindow(), ImGuiNavMoveFlags_LoopY);
		}
		ImGui::EndChild();
	}
	EndFullscreenWindow();

	if (s_current_main_window != MainWindowType::QuickMenu)
		return;

	if (s_qm.settings_dirty && s_qm.settings_timer.GetTimeSeconds() >= SETTINGS_SAVE_DELAY)
		SaveGameSettings();

	if (!AreAnyDialogsOpen() && !ImGuiFullscreen::IsInputDialogOpen() && !ImGuiFullscreen::IsMessageBoxDialogOpen() && WantsToCloseMenu())
	{
		if (s_qm.page != QuickMenuPage::Main)
			SwitchPage((s_qm.page == QuickMenuPage::HiddenCheats) ? QuickMenuPage::Cheats : QuickMenuPage::Main);
		else
			ReturnToMainWindow();
		return;
	}

	const std::string_view back_text = (s_qm.page == QuickMenuPage::Main) ? FSUI_VSTR("Return To Game") : FSUI_VSTR("Back");
	const bool on_cheats = (s_qm.page == QuickMenuPage::Cheats);
	if (IsGamepadInputSource())
	{
		const bool swap_north_west = ImGuiManager::IsGamepadNorthWestSwapped();
		const bool circle_ok = ImGui::GetIO().ConfigNavSwapGamepadButtons;
		const auto glyphs = GetGamepadGlyphs();
		SetFullscreenFooterText(std::array{
			std::make_pair(glyphs.dpad_ud, FSUI_VSTR("Change Selection")),
			on_cheats ? std::make_pair(swap_north_west ? glyphs.north : glyphs.west, FSUI_VSTR("Options")) :
						std::make_pair(glyphs.dpad_lr, FSUI_VSTR("Change Value")),
			on_cheats ? std::make_pair(swap_north_west ? glyphs.west : glyphs.north, FSUI_VSTR("Hide")) :
						std::make_pair(glyphs.confirm(circle_ok), FSUI_VSTR("Select")),
			std::make_pair(glyphs.cancel(circle_ok), back_text),
		});
	}
	else
	{
		SetFullscreenFooterText(std::array{
			std::make_pair(ICON_PF_ARROW_UP ICON_PF_ARROW_DOWN, FSUI_VSTR("Change Selection")),
			on_cheats ? std::make_pair(ICON_PF_F1, FSUI_VSTR("Options")) :
						std::make_pair(ICON_PF_ARROW_LEFT ICON_PF_ARROW_RIGHT, FSUI_VSTR("Change Value")),
			on_cheats ? std::make_pair(ICON_PF_DELETE, FSUI_VSTR("Hide")) : std::make_pair(ICON_PF_ENTER, FSUI_VSTR("Select")),
			std::make_pair(ICON_PF_ESC, back_text),
		});
	}
}

//////////////////////////////////////////////////////////////////////////
// Translation String Area
//////////////////////////////////////////////////////////////////////////

#if 0
// TRANSLATION-STRING-AREA-BEGIN
TRANSLATE_NOOP("FullscreenUI", "OK");
TRANSLATE_NOOP("FullscreenUI", "No save present in this slot.");
TRANSLATE_NOOP("FullscreenUI", "Delete Save State");
TRANSLATE_NOOP("FullscreenUI", "Failed to delete save state.");
TRANSLATE_NOOP("FullscreenUI", "Empty All Slots");
TRANSLATE_NOOP("FullscreenUI", "Speed");
TRANSLATE_NOOP("FullscreenUI", "Remove Cheat");
TRANSLATE_NOOP("FullscreenUI", "Load Cheat File");
TRANSLATE_NOOP("FullscreenUI", "Slot");
TRANSLATE_NOOP("FullscreenUI", "Resolution");
TRANSLATE_NOOP("FullscreenUI", "Aspect Ratio");
TRANSLATE_NOOP("FullscreenUI", "Texture Filtering");
TRANSLATE_NOOP("FullscreenUI", "Anisotropic Filtering");
TRANSLATE_NOOP("FullscreenUI", "Blending Accuracy");
TRANSLATE_NOOP("FullscreenUI", "FXAA");
TRANSLATE_NOOP("FullscreenUI", "Sharpening");
TRANSLATE_NOOP("FullscreenUI", "Sharpness");
TRANSLATE_NOOP("FullscreenUI", "TV Shader");
TRANSLATE_NOOP("FullscreenUI", "Saved for this game only. The resolution and filtering change when the game continues.");
TRANSLATE_NOOP("FullscreenUI", "Picture Effects");
TRANSLATE_NOOP("FullscreenUI", "Brightness");
TRANSLATE_NOOP("FullscreenUI", "Contrast");
TRANSLATE_NOOP("FullscreenUI", "Color Intensity");
TRANSLATE_NOOP("FullscreenUI", "Gamma");
TRANSLATE_NOOP("FullscreenUI", "Vibrance");
TRANSLATE_NOOP("FullscreenUI", "Bloom");
TRANSLATE_NOOP("FullscreenUI", "Tone Mapping");
TRANSLATE_NOOP("FullscreenUI", "Vignette");
TRANSLATE_NOOP("FullscreenUI", "Saved for this game only. 50 is normal for the first four numbers, and 0 is off for the others.");
TRANSLATE_NOOP("FullscreenUI", "Volume");
TRANSLATE_NOOP("FullscreenUI", "Fast Forward Volume");
TRANSLATE_NOOP("FullscreenUI", "Mute");
TRANSLATE_NOOP("FullscreenUI", "Normal Speed");
TRANSLATE_NOOP("FullscreenUI", "Fast Forward Speed");
TRANSLATE_NOOP("FullscreenUI", "Slow Motion Speed");
TRANSLATE_NOOP("FullscreenUI", "Cheats");
TRANSLATE_NOOP("FullscreenUI", "Cheats can't be used in Hardcore Mode.");
TRANSLATE_NOOP("FullscreenUI", "There are no cheats for this game yet. Load a .pnach file made for it.");
TRANSLATE_NOOP("FullscreenUI", "Select a cheat to show it in the list again. Hidden cheats stay on or off.");
TRANSLATE_NOOP("FullscreenUI", "Achievement Notifications");
TRANSLATE_NOOP("FullscreenUI", "Leaderboard Notifications");
TRANSLATE_NOOP("FullscreenUI", "Challenges And Progress On Screen");
TRANSLATE_NOOP("FullscreenUI", "Achievements are turned off, or you aren't logged in. This can be changed in the settings.");
TRANSLATE_NOOP("FullscreenUI", "This game has no achievements.");
TRANSLATE_NOOP("FullscreenUI", "An error occurred while saving game settings:\n{}");
TRANSLATE_NOOP("FullscreenUI", "Enter a number from {} to {}.");
TRANSLATE_NOOP("FullscreenUI", "Delete the save state in slot {}? It can't be recovered.");
TRANSLATE_NOOP("FullscreenUI", "Delete all {} save states of this game, including backups and the resume state? This frees {}, and they can't be recovered.");
TRANSLATE_NOOP("FullscreenUI", "Remove \"{}\" for good? It gets deleted from the cheat file, and has to be loaded again if you want it back.");
TRANSLATE_NOOP("FullscreenUI", "Loaded {} cheats from {}.");
TRANSLATE_NOOP("FullscreenUI", "Add the cheats from {} to the current ones, or replace all of them?\n\nCheats with the same name are always replaced. The old files stay in the cheats folder as a backup.");
TRANSLATE_NOOP("FullscreenUI", "{} codes without a name are always on while cheats are on.");
TRANSLATE_NOOP("FullscreenUI", "Native (PS2)");
TRANSLATE_NOOP("FullscreenUI", "Stretch To Window");
TRANSLATE_NOOP("FullscreenUI", "Automatic");
TRANSLATE_NOOP("FullscreenUI", "Nearest");
TRANSLATE_NOOP("FullscreenUI", "Bilinear (Forced)");
TRANSLATE_NOOP("FullscreenUI", "Bilinear (PS2)");
TRANSLATE_NOOP("FullscreenUI", "Bilinear (Forced excluding sprite)");
TRANSLATE_NOOP("FullscreenUI", "Off");
TRANSLATE_NOOP("FullscreenUI", "Minimum");
TRANSLATE_NOOP("FullscreenUI", "Basic (Recommended)");
TRANSLATE_NOOP("FullscreenUI", "Medium");
TRANSLATE_NOOP("FullscreenUI", "High");
TRANSLATE_NOOP("FullscreenUI", "Full (Slow)");
TRANSLATE_NOOP("FullscreenUI", "Maximum (Very Slow)");
TRANSLATE_NOOP("FullscreenUI", "Sharpen Only");
TRANSLATE_NOOP("FullscreenUI", "Sharpen and Resize");
TRANSLATE_NOOP("FullscreenUI", "Scanline Filter");
TRANSLATE_NOOP("FullscreenUI", "Diagonal Filter");
TRANSLATE_NOOP("FullscreenUI", "Triangular Filter");
TRANSLATE_NOOP("FullscreenUI", "Wave Filter");
TRANSLATE_NOOP("FullscreenUI", "Lottes CRT");
TRANSLATE_NOOP("FullscreenUI", "4xRGSS");
TRANSLATE_NOOP("FullscreenUI", "NxAGSS");
TRANSLATE_NOOP("FullscreenUI", "Slow Motion");
TRANSLATE_NOOP("FullscreenUI", "Normal");
TRANSLATE_NOOP("FullscreenUI", "Fast Forward");
TRANSLATE_NOOP("FullscreenUI", "Unlimited");
TRANSLATE_NOOP("FullscreenUI", "Quick Menu");
TRANSLATE_NOOP("FullscreenUI", "Save States");
TRANSLATE_NOOP("FullscreenUI", "Graphics");
TRANSLATE_NOOP("FullscreenUI", "Picture");
TRANSLATE_NOOP("FullscreenUI", "Sound");
TRANSLATE_NOOP("FullscreenUI", "Achievements");
TRANSLATE_NOOP("FullscreenUI", "Hidden Cheats");
TRANSLATE_NOOP("FullscreenUI", "On");
TRANSLATE_NOOP("FullscreenUI", "Use General Settings");
TRANSLATE_NOOP("FullscreenUI", "Load State");
TRANSLATE_NOOP("FullscreenUI", "Save State (Replaces This One)");
TRANSLATE_NOOP("FullscreenUI", "Save State");
TRANSLATE_NOOP("FullscreenUI", "Save To First Empty Slot");
TRANSLATE_NOOP("FullscreenUI", "Delete This State");
TRANSLATE_NOOP("FullscreenUI", "Show All States");
TRANSLATE_NOOP("FullscreenUI", "Load Cheat File...");
TRANSLATE_NOOP("FullscreenUI", "Show All");
TRANSLATE_NOOP("FullscreenUI", "Achievement List");
TRANSLATE_NOOP("FullscreenUI", "Export Achievement Rules");
TRANSLATE_NOOP("FullscreenUI", "Achievement rules saved");
TRANSLATE_NOOP("FullscreenUI", "Leaderboards");
TRANSLATE_NOOP("FullscreenUI", "Resume Game");
TRANSLATE_NOOP("FullscreenUI", "Full Pause Menu");
TRANSLATE_NOOP("FullscreenUI", "Close Game");
TRANSLATE_NOOP("FullscreenUI", "Return To Game");
TRANSLATE_NOOP("FullscreenUI", "Back");
TRANSLATE_NOOP("FullscreenUI", "Change Selection");
TRANSLATE_NOOP("FullscreenUI", "Options");
TRANSLATE_NOOP("FullscreenUI", "Change Value");
TRANSLATE_NOOP("FullscreenUI", "Hide");
TRANSLATE_NOOP("FullscreenUI", "Select");
TRANSLATE_NOOP("FullscreenUI", "Remove From Favorites");
TRANSLATE_NOOP("FullscreenUI", "Add To Favorites");
TRANSLATE_NOOP("FullscreenUI", "Move Up");
TRANSLATE_NOOP("FullscreenUI", "Move Down");
TRANSLATE_NOOP("FullscreenUI", "Remove");
TRANSLATE_NOOP("FullscreenUI", "Add");
TRANSLATE_NOOP("FullscreenUI", "Replace");
TRANSLATE_NOOP("FullscreenUI", "Cancel");
// TRANSLATION-STRING-AREA-END
#endif
