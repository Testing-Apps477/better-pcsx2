// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#include "pcsx2/Input/HotkeyFilter.h"

#include <gtest/gtest.h>
#include <map>

namespace
{
	InputBindingKey MakeKey(u32 button, u32 device = 0, bool axis = false, bool negative = false)
	{
		InputBindingKey key = {};
		key.source_type = InputSourceType::SDL;
		key.source_index = device;
		key.source_subtype = axis ? InputSubclass::ControllerAxis : InputSubclass::ControllerButton;
		key.modifier = negative ? InputModifier::Negate : InputModifier::None;
		key.data = button;
		return key;
	}

	const InputBindingKey SELECT = MakeKey(4);
	const InputBindingKey START = MakeKey(6);
	const InputBindingKey L3 = MakeKey(7);
	const InputBindingKey RIGHT = MakeKey(14);
	const InputBindingKey CROSS = MakeKey(0);

	class HotkeyFilterTest : public testing::Test
	{
	protected:
		HotkeyFilter m_filter;
		std::map<u64, float> m_game;
		double m_now = 100.0;
		int m_presses = 0;

		void Apply(const std::vector<HotkeyFilter::Change>& changes)
		{
			for (const HotkeyFilter::Change& change : changes)
				Set(change.key, change.value);
		}
		void Set(const InputBindingKey& key, float value)
		{
			float& current = m_game[key.MaskDirection().bits];
			m_presses += (current == 0.0f && value != 0.0f);
			current = value;
		}
		void Event(const InputBindingKey& key, float value, bool consumed = false)
		{
			std::vector<HotkeyFilter::Change> changes;
			const float seen = m_filter.ProcessEvent(key, value, consumed, m_now, changes);
			Apply(changes);
			Set(key, seen);
		}
		void Wait(double seconds)
		{
			m_now += seconds;
			std::vector<HotkeyFilter::Change> changes;
			m_filter.Update(m_now, changes);
			Apply(changes);
		}
		float Game(const InputBindingKey& key) { return m_game[key.MaskDirection().bits]; }
		void AddHotkey(std::vector<InputBindingKey> keys) { m_filter.AddHotkey(keys.data(), static_cast<u32>(keys.size())); }
	};
} // namespace

TEST_F(HotkeyFilterTest, ChordNeverReachesGame)
{
	AddHotkey({L3, RIGHT});
	Event(L3, 1.0f);
	Wait(0.05);
	Event(RIGHT, 1.0f);
	Wait(1.0);
	Event(RIGHT, 0.0f);
	Event(RIGHT, 1.0f);
	Event(L3, 0.0f);
	Wait(1.0);
	Event(RIGHT, 0.0f);
	Wait(1.0);
	EXPECT_EQ(m_presses, 0);
}

TEST_F(HotkeyFilterTest, LastButtonIsNotDelayed)
{
	AddHotkey({L3, RIGHT});
	Event(RIGHT, 1.0f);
	EXPECT_EQ(Game(RIGHT), 1.0f);
	Event(RIGHT, 0.0f);
	EXPECT_EQ(Game(RIGHT), 0.0f);
}

TEST_F(HotkeyFilterTest, FirstButtonIsPassedOnLater)
{
	AddHotkey({L3, RIGHT});
	Event(L3, 1.0f);
	EXPECT_EQ(Game(L3), 0.0f);
	Wait(0.21);
	EXPECT_EQ(Game(L3), 1.0f);

	// The game has it already, so it's released there when the chord is completed.
	Event(RIGHT, 1.0f);
	EXPECT_EQ(Game(L3), 0.0f);
	EXPECT_EQ(Game(RIGHT), 0.0f);
}

TEST_F(HotkeyFilterTest, ShortPressOfFirstButton)
{
	AddHotkey({L3, RIGHT});
	Event(L3, 1.0f);
	Wait(0.05);
	Event(L3, 0.0f);
	EXPECT_EQ(Game(L3), 1.0f);
	Wait(0.05);
	EXPECT_EQ(Game(L3), 1.0f);
	Wait(0.06);
	EXPECT_EQ(Game(L3), 0.0f);
	EXPECT_EQ(m_presses, 1);
}

TEST_F(HotkeyFilterTest, HoldButton)
{
	m_filter.AddHoldKey(SELECT);
	AddHotkey({START});
	AddHotkey({L3, RIGHT});
	EXPECT_FALSE(m_filter.CanActivate(&START, 1));
	const InputBindingKey chord[] = {L3, RIGHT};
	EXPECT_TRUE(m_filter.CanActivate(chord, 2));
	const InputBindingKey other_device = MakeKey(6, 1);
	EXPECT_TRUE(m_filter.CanActivate(&other_device, 1));

	// Works as usual without it.
	Event(START, 1.0f);
	EXPECT_EQ(Game(START), 1.0f);
	Event(START, 0.0f);

	m_presses = 0;
	Event(SELECT, 1.0f);
	EXPECT_TRUE(m_filter.CanActivate(&START, 1));
	Event(START, 1.0f);
	Event(START, 0.0f);
	Event(SELECT, 0.0f);
	Wait(0.05);
	EXPECT_EQ(m_presses, 0);

	// Other buttons still work for the game.
	Event(SELECT, 1.0f);
	Event(CROSS, 1.0f);
	EXPECT_EQ(Game(CROSS), 1.0f);
	Event(CROSS, 0.0f);
	Wait(1.0);
	Event(SELECT, 0.0f);
	EXPECT_EQ(Game(SELECT), 0.0f);

	// A tap is a normal press.
	Event(SELECT, 1.0f);
	Wait(0.1);
	Event(SELECT, 0.0f);
	EXPECT_EQ(Game(SELECT), 1.0f);
	Wait(0.11);
	EXPECT_EQ(Game(SELECT), 0.0f);
}

TEST_F(HotkeyFilterTest, OnlyOneDirectionOfAnAxis)
{
	const InputBindingKey left = MakeKey(0, 0, true, true);
	const InputBindingKey right = MakeKey(0, 0, true, false);
	AddHotkey({L3, left});
	Event(L3, 1.0f);
	Event(right, 0.7f);
	EXPECT_EQ(Game(right), 0.7f);
	Event(left, -0.7f);
	EXPECT_EQ(Game(left), 0.0f);
	Event(right, 0.4f);
	EXPECT_EQ(Game(right), 0.4f);
}

TEST_F(HotkeyFilterTest, ReloadKeepsHeldButtons)
{
	AddHotkey({L3, RIGHT});
	Event(L3, 1.0f);
	Event(RIGHT, 1.0f);
	m_filter.BeginReload();
	AddHotkey({L3, RIGHT});
	Event(RIGHT, 0.9f);
	Wait(1.0);
	Event(RIGHT, 0.0f);
	Event(L3, 0.0f);
	Wait(1.0);
	EXPECT_EQ(m_presses, 0);
}

TEST_F(HotkeyFilterTest, UsedByMenu)
{
	AddHotkey({L3, RIGHT});
	Event(L3, 1.0f, true);
	Wait(0.3);
	Event(L3, 0.0f);
	Wait(0.3);
	EXPECT_EQ(m_presses, 0);
}
