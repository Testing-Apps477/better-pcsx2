// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#pragma once

#include "pcsx2/Input/InputManager.h"

#include <QtWidgets/QDialog>

#include <string>
#include <string_view>
#include <vector>

class QLabel;
class QPushButton;
class SettingsInterface;

/// Shows the buttons which are pressed for a hotkey, and only uses them once that is confirmed.
class HotkeyCaptureDialog final : public QDialog
{
	Q_OBJECT

public:
	HotkeyCaptureDialog(QWidget* parent, SettingsInterface* sif, std::string hotkey_name);
	~HotkeyCaptureDialog();

	std::string getBinding() const;

	/// Returns the device of a binding, e.g. SDL-0 for "SDL-0/LeftStick & SDL-0/DPadRight".
	static std::string getDeviceForBinding(const std::string_view binding);

protected:
	bool eventFilter(QObject* watched, QEvent* event) override;

private Q_SLOTS:
	void onInput(InputBindingKey key, float value);
	void onClearClicked();

private:
	void setKeyState(const InputBindingKey& key, bool pressed);
	void updateUi();
	QString findOtherUse() const;

	SettingsInterface* m_sif;
	std::string m_hotkey_name;
	/// The hotkey, in the order in which its buttons were pressed.
	std::vector<InputBindingKey> m_keys;
	std::vector<InputBindingKey> m_pressed;

	QLabel* m_combination;
	QLabel* m_status;
	QPushButton* m_confirm;
	QPushButton* m_clear;
};
