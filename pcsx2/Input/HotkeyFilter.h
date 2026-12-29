// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#pragma once

#include "Input/InputManager.h"

#include <array>
#include <unordered_map>
#include <vector>

/// Keeps buttons which are used for a hotkey from the game. Only those buttons are affected, so
/// the game can still be played while a hotkey is held.
///
/// - Chords (e.g. L3 + D-Pad Right): once every button is pressed, the game sees none of them until
///   they are released. Every button but the last one is delayed for a moment, so that starting a
///   chord doesn't do anything in the game either. If it's released before that, the game gets a short press.
/// - Hold button (optional, one for each device): hotkeys with a single button on the same device only
///   work while it is held. The game only sees the hold button when it's tapped on its own.
///
/// The times are in seconds. Needs proper testing with more kinds of controllers.
class HotkeyFilter
{
public:
	/// How long a button which starts a chord is delayed.
	static constexpr double CHORD_DELAY = 0.2;
	/// The hold button is a normal press when it's released before this.
	static constexpr double MAX_TAP_TIME = 0.4;
	/// How long the game sees a press which is passed on afterwards.
	static constexpr double TAP_DURATION = 0.1;

	/// A value which the game has to be told about.
	struct Change
	{
		InputBindingKey key;
		float value;
	};

	/// Starts a new set of hotkeys. Buttons which are held stay that way.
	void BeginReload();

	/// Hold buttons have to be added before the hotkeys.
	void AddHoldKey(const InputBindingKey& key);
	void AddHotkey(const InputBindingKey* keys, u32 num_keys);

	/// Returns true if the hotkey can be activated right now, looking only at the hold button.
	bool CanActivate(const InputBindingKey* keys, u32 num_keys) const;

	/// Returns the value which the game should see for this event. Other keys which change because
	/// of it are appended to changes. Consumed events were already used by the UI.
	float ProcessEvent(const InputBindingKey& key, float value, bool consumed, double now, std::vector<Change>& changes);

	/// Has to be called regularly, for everything which happens after some time.
	void Update(double now, std::vector<Change>& changes);

	/// Forgets everything that is pressed on a device.
	void ReleaseSource(const InputBindingKey& key);

private:
	enum class Phase : u8
	{
		None,
		/// Pressed, but the game doesn't know yet.
		Delayed,
		/// Released, but the game still sees a press.
		Tap,
	};

	/// A button, or one direction of an axis.
	struct Part
	{
		bool used = false;
		bool is_hold_key = false;
		bool needs_hold_key = false;
		bool starts_chord = false;

		bool pressed = false;
		bool blocked = false;
		bool hold_key_used = false;
		Phase phase = Phase::None;
		double time = 0.0;
		std::vector<u32> chords;
	};

	struct Source
	{
		float value = 0.0f;
		float last_sent = 0.0f;
		/// Positive and negative direction.
		std::array<Part, 2> parts;
	};

	struct PartKey
	{
		InputBindingKey key;
		bool negative;
	};

	using SourceMap = std::unordered_map<InputBindingKey, Source, InputBindingKeyHash>;

	static PartKey GetPartKey(const InputBindingKey& key);
	static float GetVisibleValue(const Source& source);

	Part& AddPart(const PartKey& pk);
	Part* FindPart(const PartKey& pk);
	const Part* FindHoldKey(const InputBindingKey& key) const;

	void Press(const PartKey& pk, Part& part, bool consumed, double now, std::vector<Change>& changes);
	void Release(Part& part, double now);
	void SendIfChanged(const InputBindingKey& key, Source& source, std::vector<Change>& changes);

	SourceMap m_sources;
	SourceMap m_old_sources;
	std::vector<std::vector<PartKey>> m_chords;
	std::vector<PartKey> m_hold_keys;
};
