// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#include "Settings/HotkeyCaptureDialog.h"

#include "QtHost.h"
#include "QtUtils.h"

#include "pcsx2/Host.h"

#include <QtCore/QCoreApplication>
#include <QtGui/QKeyEvent>
#include <QtGui/QMouseEvent>
#include <QtGui/QWheelEvent>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

#include <algorithm>
#include <bit>

// Sticks and triggers have to be moved this far, and back again.
static constexpr float PRESS_THRESHOLD = 0.5f;
static constexpr float RELEASE_THRESHOLD = 0.3f;
static constexpr size_t MAX_KEYS = 4;

static QString GetHotkeyDisplayName(const std::string_view name)
{
	for (const HotkeyInfo* hotkey : InputManager::GetHotkeyList())
	{
		if (name == hotkey->name)
			return qApp->translate("Hotkeys", hotkey->display_name);
	}
	return QString::fromUtf8(name.data(), name.size());
}

HotkeyCaptureDialog::HotkeyCaptureDialog(QWidget* parent, SettingsInterface* sif, std::string hotkey_name)
	: QDialog(parent)
	, m_sif(sif)
	, m_hotkey_name(std::move(hotkey_name))
{
	setWindowTitle(tr("Set Hotkey"));

	QVBoxLayout* layout = new QVBoxLayout(this);

	QLabel* title = new QLabel(GetHotkeyDisplayName(m_hotkey_name), this);
	QFont title_font(title->font());
	title_font.setPointSizeF(title_font.pointSizeF() * 1.3);
	title_font.setBold(true);
	title->setFont(title_font);
	title->setAlignment(Qt::AlignCenter);
	layout->addWidget(title);

	QLabel* help = new QLabel(
		tr("Press the button, or hold several of them together. You can let go of them and try again as often as you like."), this);
	help->setWordWrap(true);
	help->setAlignment(Qt::AlignCenter);
	layout->addWidget(help);

	m_combination = new QLabel(this);
	m_combination->setFont(title_font);
	m_combination->setAlignment(Qt::AlignCenter);
	m_combination->setFrameShape(QFrame::StyledPanel);
	m_combination->setMinimumSize(420, 80);
	m_combination->setWordWrap(true);
	m_combination->setTextFormat(Qt::PlainText);
	m_combination->setToolTip(tr("Click here to use a mouse button."));
	layout->addWidget(m_combination, 1);

	m_status = new QLabel(this);
	m_status->setWordWrap(true);
	m_status->setAlignment(Qt::AlignCenter);
	layout->addWidget(m_status);

	QDialogButtonBox* buttons = new QDialogButtonBox(this);
	m_confirm = buttons->addButton(tr("Confirm"), QDialogButtonBox::AcceptRole);
	m_clear = buttons->addButton(tr("Clear"), QDialogButtonBox::ResetRole);
	buttons->addButton(QDialogButtonBox::Cancel);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(m_clear, &QPushButton::clicked, this, &HotkeyCaptureDialog::onClearClicked);
	layout->addWidget(buttons);

	updateUi();

	// Every key can be part of a hotkey, including Return and Escape, so none of them may reach the buttons.
	qApp->installEventFilter(this);
	InputManager::SetHook([this](InputBindingKey key, float value) {
		// Those come from the window instead.
		if (key.source_type > InputSourceType::Pointer)
		{
			QMetaObject::invokeMethod(
				this, [this, key, value]() { onInput(key, value); }, Qt::QueuedConnection);
		}
		return InputInterceptHook::CallbackResult::StopProcessingEvent;
	});
}

HotkeyCaptureDialog::~HotkeyCaptureDialog()
{
	InputManager::RemoveHook();
	qApp->removeEventFilter(this);
}

std::string HotkeyCaptureDialog::getBinding() const
{
	return m_keys.empty() ? std::string() :
	                        InputManager::ConvertInputBindingKeysToString(InputBindingInfo::Type::Button, m_keys.data(), m_keys.size());
}

std::string HotkeyCaptureDialog::getDeviceForBinding(const std::string_view binding)
{
	const std::string_view::size_type pos = binding.find('/');
	return (pos != std::string_view::npos) ? std::string(binding.substr(0, pos)) : std::string();
}

bool HotkeyCaptureDialog::eventFilter(QObject* watched, QEvent* event)
{
	switch (event->type())
	{
		case QEvent::ShortcutOverride:
			event->accept();
			return true;

		case QEvent::KeyPress:
		case QEvent::KeyRelease:
		{
			const QKeyEvent* key_event = static_cast<const QKeyEvent*>(event);
			// The same event is passed on to the parents of the widget, so this only looks at the window.
			if (watched->isWidgetType() && !key_event->isAutoRepeat())
			{
				setKeyState(InputManager::MakeHostKeyboardKey(QtUtils::KeyEventToCode(key_event)),
					event->type() == QEvent::KeyPress);
			}
			return true;
		}

		case QEvent::MouseButtonPress:
		case QEvent::MouseButtonDblClick:
		case QEvent::MouseButtonRelease:
		{
			if (watched != m_combination)
				return false;

			if (const u32 button_mask = static_cast<u32>(static_cast<const QMouseEvent*>(event)->button()))
			{
				setKeyState(InputManager::MakePointerButtonKey(0, std::countr_zero(button_mask)),
					event->type() != QEvent::MouseButtonRelease);
			}
			return true;
		}

		case QEvent::WindowDeactivate:
			// The release would go to another window.
			if (watched == this)
				std::erase_if(m_pressed, [](const InputBindingKey& it) { return it.source_type <= InputSourceType::Pointer; });
			return false;

		default:
			return QDialog::eventFilter(watched, event);
	}
}

void HotkeyCaptureDialog::onInput(InputBindingKey key, float value)
{
	if (key.source_subtype == InputSubclass::ControllerAxis)
	{
		for (const bool negative : {false, true})
		{
			InputBindingKey part = key.MaskDirection();
			part.modifier = negative ? InputModifier::Negate : InputModifier::None;

			const float amount = negative ? -value : value;
			if (amount >= PRESS_THRESHOLD)
				setKeyState(part, true);
			else if (amount < RELEASE_THRESHOLD)
				setKeyState(part, false);
		}
	}
	else
	{
		setKeyState(key, value != 0.0f);
	}
}

void HotkeyCaptureDialog::setKeyState(const InputBindingKey& key, bool pressed)
{
	const auto it = std::find(m_pressed.begin(), m_pressed.end(), key);
	if (!pressed)
	{
		if (it != m_pressed.end())
			m_pressed.erase(it);
		return;
	}

	if (it != m_pressed.end())
		return;

	// Start over once everything was released.
	if (m_pressed.empty())
		m_keys.clear();

	m_pressed.push_back(key);
	if (std::find(m_keys.begin(), m_keys.end(), key) == m_keys.end() && m_keys.size() < MAX_KEYS)
		m_keys.push_back(key);

	updateUi();
}

void HotkeyCaptureDialog::onClearClicked()
{
	m_keys.clear();
	updateUi();
}

QString HotkeyCaptureDialog::findOtherUse() const
{
	const auto get_sorted_keys = [](const std::string_view binding) {
		std::vector<std::string_view> keys(InputManager::SplitChord(binding));
		std::sort(keys.begin(), keys.end());
		return keys;
	};

	const std::string binding(getBinding());
	const std::vector<std::string_view> keys(get_sorted_keys(binding));
	for (const HotkeyInfo* hotkey : InputManager::GetHotkeyList())
	{
		if (m_hotkey_name == hotkey->name)
			continue;

		const std::vector<std::string> others(
			m_sif ? m_sif->GetStringList("Hotkeys", hotkey->name) : Host::GetBaseStringListSetting("Hotkeys", hotkey->name));
		for (const std::string& other : others)
		{
			if (get_sorted_keys(other) == keys)
				return qApp->translate("Hotkeys", hotkey->display_name);
		}
	}

	return {};
}

void HotkeyCaptureDialog::updateUi()
{
	m_confirm->setEnabled(!m_keys.empty());
	m_clear->setEnabled(!m_keys.empty());
	if (m_keys.empty())
	{
		m_combination->setText(tr("Waiting for a button..."));
		m_status->setText(QString());
		return;
	}

	SmallString text{std::string_view{getBinding()}};
	InputManager::PrettifyInputBinding(text, false);
	m_combination->setText(QString::fromUtf8(text.data(), text.length()));

	const QString other_use(findOtherUse());
	if (!other_use.isEmpty())
		m_status->setText(tr("These buttons are already used for \"%1\". Both would happen.").arg(other_use));
	else if (m_hotkey_name == InputManager::HOTKEY_HOLD_BUTTON_NAME && m_keys.size() > 1)
		m_status->setText(tr("The button to hold has to be a single one."));
	else
		m_status->setText(tr("Click Confirm to use this, or press something else."));

	if (m_hotkey_name == InputManager::HOTKEY_HOLD_BUTTON_NAME)
		m_confirm->setEnabled(m_keys.size() == 1);
}

#include "moc_HotkeyCaptureDialog.cpp"
