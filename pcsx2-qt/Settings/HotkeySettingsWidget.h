// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#pragma once

#include <QtWidgets/QWidget>
#include <QtCore/QMap>
#include <array>
#include <string>
#include <vector>

class QComboBox;
class QPushButton;
class QScrollArea;
class QGridLayout;
class QVBoxLayout;

class ControllerSettingsWindow;
class InputBindingWidget;

class HotkeySettingsWidget : public QWidget
{
	Q_OBJECT

public:
	HotkeySettingsWidget(QWidget* parent, ControllerSettingsWindow* dialog);
	~HotkeySettingsWidget();

	void addDevice(const QString& identifier, const QString& device_name);
	void removeDevice(const QString& identifier);

private Q_SLOTS:
	void onDeviceChanged();
	void onControllerLayoutClicked();

private:
	void createUi();
	void createButtons();
	std::string getSelectedDevice() const;


	ControllerSettingsWindow* m_dialog;
	QScrollArea* m_scroll_area = nullptr;
	QWidget* m_container = nullptr;
	QVBoxLayout* m_layout = nullptr;
	QComboBox* m_device = nullptr;
	QPushButton* m_controller_layout = nullptr;
	std::vector<InputBindingWidget*> m_bindings;

	QMap<QString, QGridLayout*> m_categories;
};
