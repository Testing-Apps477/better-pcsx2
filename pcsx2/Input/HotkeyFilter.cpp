// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#include "Input/HotkeyFilter.h"

#include <algorithm>
#include <utility>

static bool IsSameDevice(const InputBindingKey& lhs, const InputBindingKey& rhs)
{
	return lhs.source_type == rhs.source_type && lhs.source_index == rhs.source_index;
}

HotkeyFilter::PartKey HotkeyFilter::GetPartKey(const InputBindingKey& key)
{
	return {key.MaskDirection(), key.modifier == InputModifier::Negate};
}

float HotkeyFilter::GetVisibleValue(const Source& source)
{
	for (u32 i = 0; i < source.parts.size(); i++)
	{
		if (source.parts[i].phase == Phase::Tap)
			return (i == 0) ? 1.0f : -1.0f;
	}

	if (source.value == 0.0f)
		return 0.0f;

	const Part& part = source.parts[(source.value < 0.0f) ? 1 : 0];
	return (part.blocked || part.phase == Phase::Delayed) ? 0.0f : source.value;
}

void HotkeyFilter::BeginReload()
{
	m_old_sources = std::exchange(m_sources, {});
	m_chords.clear();
	m_hold_keys.clear();
}

HotkeyFilter::Part& HotkeyFilter::AddPart(const PartKey& pk)
{
	auto it = m_sources.find(pk.key);
	if (it == m_sources.end())
	{
		it = m_sources.emplace(pk.key, Source()).first;

		// Hotkeys can cause a reload. The buttons are still held then, so don't treat them as a new press.
		if (const auto old = m_old_sources.find(pk.key); old != m_old_sources.end())
		{
			it->second.value = old->second.value;
			it->second.last_sent = old->second.last_sent;
			for (u32 i = 0; i < it->second.parts.size(); i++)
			{
				const Part& old_part = old->second.parts[i];
				Part& part = it->second.parts[i];
				part.pressed = old_part.pressed;
				part.blocked = old_part.blocked;
				part.hold_key_used = old_part.hold_key_used;
				part.phase = old_part.phase;
				part.time = old_part.time;
			}
		}
	}

	Part& part = it->second.parts[pk.negative ? 1 : 0];
	part.used = true;
	return part;
}

HotkeyFilter::Part* HotkeyFilter::FindPart(const PartKey& pk)
{
	const auto it = m_sources.find(pk.key);
	return (it != m_sources.end()) ? &it->second.parts[pk.negative ? 1 : 0] : nullptr;
}

const HotkeyFilter::Part* HotkeyFilter::FindHoldKey(const InputBindingKey& key) const
{
	for (const PartKey& pk : m_hold_keys)
	{
		if (IsSameDevice(pk.key, key))
			return const_cast<HotkeyFilter*>(this)->FindPart(pk);
	}

	return nullptr;
}

void HotkeyFilter::AddHoldKey(const InputBindingKey& key)
{
	// Only one for each device.
	if (FindHoldKey(key))
		return;

	const PartKey pk = GetPartKey(key);
	AddPart(pk).is_hold_key = true;
	m_hold_keys.push_back(pk);
}

void HotkeyFilter::AddHotkey(const InputBindingKey* keys, u32 num_keys)
{
	if (num_keys == 1)
	{
		// Without a hold button, the same button may have been set for both the game and the hotkey on purpose.
		const PartKey pk = GetPartKey(keys[0]);
		if (FindHoldKey(keys[0]))
		{
			if (Part& part = AddPart(pk); !part.is_hold_key)
				part.needs_hold_key = true;
		}

		return;
	}

	std::vector<PartKey> chord;
	chord.reserve(num_keys);
	for (u32 i = 0; i < num_keys; i++)
	{
		const PartKey pk = GetPartKey(keys[i]);
		Part& part = AddPart(pk);
		part.starts_chord |= (i != (num_keys - 1));
		part.chords.push_back(static_cast<u32>(m_chords.size()));
		chord.push_back(pk);
	}
	m_chords.push_back(std::move(chord));
}

bool HotkeyFilter::CanActivate(const InputBindingKey* keys, u32 num_keys) const
{
	if (num_keys != 1)
		return true;

	const Part* hold_key = FindHoldKey(keys[0]);
	return !hold_key || hold_key->pressed;
}

void HotkeyFilter::SendIfChanged(const InputBindingKey& key, Source& source, std::vector<Change>& changes)
{
	const float value = GetVisibleValue(source);
	if (value == source.last_sent)
		return;

	source.last_sent = value;
	changes.push_back({key, value});
}

void HotkeyFilter::Press(const PartKey& pk, Part& part, bool consumed, double now, std::vector<Change>& changes)
{
	part.pressed = true;
	part.blocked = consumed || part.is_hold_key;
	part.hold_key_used = consumed;
	part.phase = Phase::None;
	part.time = now;
	if (consumed)
		return;

	if (part.needs_hold_key)
	{
		if (Part* hold_key = const_cast<Part*>(FindHoldKey(pk.key)); hold_key && hold_key->pressed)
		{
			hold_key->hold_key_used = true;
			part.blocked = true;
		}
	}

	for (const u32 index : part.chords)
	{
		const std::vector<PartKey>& chord = m_chords[index];
		if (!std::all_of(chord.begin(), chord.end(), [this](const PartKey& it) { return FindPart(it)->pressed; }))
			continue;

		for (const PartKey& other : chord)
		{
			Source& source = m_sources.find(other.key)->second;
			Part& other_part = source.parts[other.negative ? 1 : 0];
			other_part.blocked = true;
			other_part.hold_key_used = true;
			other_part.phase = Phase::None;

			// The caller takes care of this one.
			if (other.key != pk.key)
				SendIfChanged(other.key, source, changes);
		}
	}

	// Keyboards are left alone, their default hotkeys use keys like Shift which games need right away.
	if (!part.blocked && part.starts_chord && pk.key.source_type > InputSourceType::Pointer)
		part.phase = Phase::Delayed;
}

void HotkeyFilter::Release(Part& part, double now)
{
	const bool tapped =
		part.is_hold_key ? (!part.hold_key_used && (now - part.time) <= MAX_TAP_TIME) : (part.phase == Phase::Delayed);

	part.pressed = false;
	part.blocked = false;
	part.phase = tapped ? Phase::Tap : Phase::None;
	part.time = now;
}

float HotkeyFilter::ProcessEvent(
	const InputBindingKey& key, float value, bool consumed, double now, std::vector<Change>& changes)
{
	const InputBindingKey masked_key = key.MaskDirection();
	const auto it = m_sources.find(masked_key);
	if (it == m_sources.end())
		return value;

	Source& source = it->second;
	source.value = value;

	// Release first, for axes which go straight from one side to the other.
	const std::array<bool, 2> pressed = {value > 0.0f, value < 0.0f};
	for (u32 i = 0; i < pressed.size(); i++)
	{
		if (source.parts[i].used && source.parts[i].pressed && !pressed[i])
			Release(source.parts[i], now);
	}
	for (u32 i = 0; i < pressed.size(); i++)
	{
		if (source.parts[i].used && !source.parts[i].pressed && pressed[i])
			Press({masked_key, i == 1}, source.parts[i], consumed, now, changes);
	}

	source.last_sent = GetVisibleValue(source);
	return source.last_sent;
}

void HotkeyFilter::Update(double now, std::vector<Change>& changes)
{
	for (auto& [key, source] : m_sources)
	{
		for (Part& part : source.parts)
		{
			if ((part.phase == Phase::Delayed && (now - part.time) >= CHORD_DELAY) ||
				(part.phase == Phase::Tap && (now - part.time) >= TAP_DURATION))
			{
				part.phase = Phase::None;
				SendIfChanged(key, source, changes);
			}
		}
	}
}

void HotkeyFilter::ReleaseSource(const InputBindingKey& key)
{
	for (auto& [match_key, source] : m_sources)
	{
		if (!IsSameDevice(match_key, key))
			continue;

		source.value = 0.0f;
		source.last_sent = 0.0f;
		for (Part& part : source.parts)
		{
			part.pressed = false;
			part.blocked = false;
			part.hold_key_used = false;
			part.phase = Phase::None;
		}
	}
}
