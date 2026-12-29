// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#include "Settings/HotkeySettingsWidget.h"
#include "Settings/ControllerSettingsWindow.h"
#include "InputBindingWidget.h"
#include "QtHost.h"
#include "QtUtils.h"
#include "SettingWidgetBinder.h"

#include "pcsx2/Host.h"
#include "pcsx2/Input/InputManager.h"

#include <QtWidgets/QComboBox>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QVBoxLayout>

HotkeySettingsWidget::HotkeySettingsWidget(QWidget* parent, ControllerSettingsWindow* dialog)
	: QWidget(parent)
	, m_dialog(dialog)
{
	createUi();
}

HotkeySettingsWidget::~HotkeySettingsWidget() = default;

void HotkeySettingsWidget::createUi()
{
	QGridLayout* layout = new QGridLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);

	m_scroll_area = new QScrollArea(this);
	m_container = new QWidget(m_scroll_area);
	m_layout = new QVBoxLayout(m_container);
	m_scroll_area->setWidget(m_container);
	m_scroll_area->setWidgetResizable(true);
	m_scroll_area->setBackgroundRole(QPalette::Base);

	QHBoxLayout* device_layout = new QHBoxLayout();
	device_layout->addWidget(new QLabel(tr("Device:"), this));
	m_device = new QComboBox(this);
	m_device->addItem(tr("All Devices"), QString());
	device_layout->addWidget(m_device, 1);
	m_controller_layout = new QPushButton(tr("Use Controller Layout"), this);
	m_controller_layout->setToolTip(tr("Sets the usual hotkeys of a controller, which work while Select is held."));
	device_layout->addWidget(m_controller_layout);

	createButtons();

	for (const QPair<QString, QString>& device : m_dialog->getDeviceList())
		addDevice(device.first, device.second);
	connect(m_device, &QComboBox::currentIndexChanged, this, &HotkeySettingsWidget::onDeviceChanged);
	connect(m_controller_layout, &QPushButton::clicked, this, &HotkeySettingsWidget::onControllerLayoutClicked);
	onDeviceChanged();

	layout->addLayout(device_layout, 0, 0, 1, 1);
	layout->addWidget(m_scroll_area, 1, 0, 1, 1);

	setLayout(layout);
}

std::string HotkeySettingsWidget::getSelectedDevice() const
{
	return m_device->currentData().toString().toStdString();
}

void HotkeySettingsWidget::addDevice(const QString& identifier, const QString& device_name)
{
	// Its bindings are called Pointer-0.
	const QString device = (identifier == QStringLiteral("Mouse")) ? QStringLiteral("Pointer-0") : identifier;
	if (m_device->findData(device) < 0)
		m_device->addItem((identifier == device_name) ? qApp->translate("InputManager", identifier.toUtf8().constData()) : QStringLiteral("%1: %2").arg(identifier).arg(device_name), device);
}

void HotkeySettingsWidget::removeDevice(const QString& identifier)
{
	if (const int index = m_device->findData(identifier); index > 0)
		m_device->removeItem(index);
}

void HotkeySettingsWidget::onDeviceChanged()
{
	const std::string device(getSelectedDevice());
	for (InputBindingWidget* bind : m_bindings)
		bind->setDeviceFilter(device);

	m_controller_layout->setEnabled(!device.empty() && device != "Keyboard" && !device.starts_with("Pointer"));
}

void HotkeySettingsWidget::onControllerLayoutClicked()
{
	const std::string device(getSelectedDevice());
	if (QMessageBox::question(this, tr("Use Controller Layout"),
			tr("This replaces the hotkeys of %1. Hold Select, then press:\n\n"
			   "Triangle: Quick menu\n"
			   "Cross: Pause\n"
			   "Square: Screenshot\n"
			   "R2: Fast forward on / off\n"
			   "R1 / L1: Save / load the selected slot\n"
			   "D-Pad Left / Right: Previous / next slot\n"
			   "Start: Close the game")
				.arg(m_device->currentText())) != QMessageBox::Yes)
	{
		return;
	}

	bool success;
	if (SettingsInterface* sif = m_dialog->getProfileSettingsInterface())
	{
		success = InputManager::SetControllerHotkeys(*sif, device);
		m_dialog->saveAndReloadGameSettings();
	}
	else
	{
		{
			auto lock = Host::GetSettingsLock();
			success = InputManager::SetControllerHotkeys(*Host::Internal::GetBaseSettingsLayer(), device);
		}
		Host::CommitBaseSettingChanges();
		g_emu_thread->reloadInputBindings();
	}

	if (!success)
		QMessageBox::critical(this, tr("Error"), tr("The buttons of this controller aren't known. Set its hotkeys one by one instead."));

	onDeviceChanged();
}

void HotkeySettingsWidget::createButtons()
{
	const std::vector<const HotkeyInfo*> hotkeys(InputManager::GetHotkeyList());
	for (const HotkeyInfo* hotkey : hotkeys)
	{
		const QString category(qApp->translate("Hotkeys", hotkey->category));

		auto iter = m_categories.find(category);
		if (iter == m_categories.end())
		{
			// Top line
			QLabel* top_line = new QLabel(m_container);
			top_line->setFrameShape(QFrame::HLine);
			top_line->setFixedHeight(12);
			m_layout->addWidget(top_line);

			// Category label
			QLabel* label = new QLabel(category, m_container);
			QFont label_font(label->font());
			label_font.setPointSizeF(14.0f);
			label->setFont(label_font);
			m_layout->addWidget(label);

			// Bottom line
			QLabel* bottom_line = new QLabel(m_container);
			bottom_line->setFrameShape(QFrame::HLine);
			bottom_line->setFixedHeight(12);
			m_layout->addWidget(bottom_line);

			QGridLayout* layout = new QGridLayout();
			layout->setContentsMargins(0, 0, 0, 0);
			m_layout->addLayout(layout);
			iter = m_categories.insert(category, layout);
		}

		QGridLayout* layout = *iter;
		const int target_row = layout->count() / 2;

		QLabel* label = new QLabel(qApp->translate("Hotkeys", hotkey->display_name), m_container);
		layout->addWidget(label, target_row, 0);

		InputBindingWidget* bind = new InputBindingWidget(
			m_container, m_dialog->getProfileSettingsInterface(), InputBindingInfo::Type::Button, "Hotkeys", hotkey->name);
		bind->setMinimumWidth(300);
		layout->addWidget(bind, target_row, 1);
		m_bindings.push_back(bind);
	}

	// Fill remaining space.
	m_layout->addStretch(1);
}

#include "moc_HotkeySettingsWidget.cpp"
