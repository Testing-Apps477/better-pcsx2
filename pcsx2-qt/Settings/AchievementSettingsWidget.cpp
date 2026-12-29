// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#include "AchievementSettingsWidget.h"
#include "AchievementLoginDialog.h"
#include "MainWindow.h"
#include "SettingsWindow.h"
#include "SettingWidgetBinder.h"
#include "QtUtils.h"

#include "pcsx2/Achievements.h"
#include "pcsx2/Config.h"
#include "pcsx2/Host.h"

#include "common/Error.h"
#include "common/Path.h"
#include "common/StringUtil.h"

#include <QtCore/QDateTime>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtGui/QScreen>
#include <QtWidgets/QFrame>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QVBoxLayout>

static constexpr const char* AUDIO_FILE_FILTER = QT_TRANSLATE_NOOP("AchievementSettingsWidget", "Audio Files (*.wav *.mp3)");
static constexpr const char* DEFAULT_INFO_SOUND_NAME = "sounds/achievements/message.wav";
static constexpr const char* DEFAULT_UNLOCK_SOUND_NAME = "sounds/achievements/unlock.wav";
static constexpr const char* DEFAULT_LBSUBMIT_SOUND_NAME = "sounds/achievements/lbsubmit.wav";
static constexpr const char* DEFAULT_COMPLETE_SOUND_NAME = "sounds/achievements/complete.wav";

AchievementSettingsWidget::AchievementSettingsWidget(SettingsWindow* settings_dialog, QWidget* parent)
	: SettingsWidget(settings_dialog, parent)
{
	SettingsInterface* sif = dialog()->getSettingsInterface();

	setupTab(m_ui);

	SettingWidgetBinder::BindWidgetToBoolSetting(sif, m_ui.enable, "Achievements", "Enabled", false);
	SettingWidgetBinder::BindWidgetToBoolSetting(sif, m_ui.hardcoreMode, "Achievements", "ChallengeMode", false);
	SettingWidgetBinder::BindWidgetToBoolSetting(sif, m_ui.achievementNotifications, "Achievements", "Notifications", true);
	SettingWidgetBinder::BindWidgetToBoolSetting(sif, m_ui.leaderboardNotifications, "Achievements", "LeaderboardNotifications", true);
	SettingWidgetBinder::BindWidgetToBoolSetting(sif, m_ui.soundEffects, "Achievements", "SoundEffects", true);
	SettingWidgetBinder::BindWidgetToBoolSetting(sif, m_ui.notificationSound, "Achievements", "InfoSound", true);
	SettingWidgetBinder::BindWidgetToBoolSetting(sif, m_ui.unlockSound, "Achievements", "UnlockSound", true);
	SettingWidgetBinder::BindWidgetToBoolSetting(sif, m_ui.lbSound, "Achievements", "LBSubmitSound", true);
	SettingWidgetBinder::BindWidgetToBoolSetting(sif, m_ui.completeSound, "Achievements", "CompleteSound", true);
	SettingWidgetBinder::BindWidgetToIntSetting(sif, m_ui.notificationScale, "Achievements", "NotificationScale", Pcsx2Config::AchievementsOptions::DEFAULT_NOTIFICATION_SCALE);
	SettingWidgetBinder::BindWidgetToIntSetting(sif, m_ui.notificationOpacity, "Achievements", "NotificationOpacity", Pcsx2Config::AchievementsOptions::DEFAULT_NOTIFICATION_OPACITY);
	SettingWidgetBinder::BindWidgetToBoolSetting(sif, m_ui.overlays, "Achievements", "Overlays", true);
	SettingWidgetBinder::BindWidgetToBoolSetting(sif, m_ui.leaderboardOverlays, "Achievements", "LBOverlays", true);
	SettingWidgetBinder::BindWidgetToIntSetting(sif, m_ui.overlayPosition, "Achievements", "OverlayPosition", static_cast<int>(AchievementOverlayPosition::BottomRight));
	SettingWidgetBinder::BindWidgetToIntSetting(sif, m_ui.notificationPosition, "Achievements", "NotificationPosition", static_cast<int>(OsdOverlayPos::TopLeft));
	SettingWidgetBinder::BindWidgetToBoolSetting(sif, m_ui.encoreMode, "Achievements", "EncoreMode", false);
	SettingWidgetBinder::BindWidgetToBoolSetting(sif, m_ui.spectatorMode, "Achievements", "SpectatorMode", false);
	SettingWidgetBinder::BindWidgetToBoolSetting(sif, m_ui.unofficialAchievements, "Achievements", "UnofficialTestMode", false);
	SettingWidgetBinder::BindWidgetToIntSetting(sif, m_ui.achievementNotificationsDuration, m_ui.resetAchievementNotificationsDuration, "Achievements", "NotificationsDuration", Pcsx2Config::AchievementsOptions::DEFAULT_NOTIFICATION_DURATION);
	SettingWidgetBinder::BindWidgetToIntSetting(sif, m_ui.leaderboardNotificationsDuration, m_ui.resetLeaderboardNotificationsDuration, "Achievements", "LeaderboardsDuration", Pcsx2Config::AchievementsOptions::DEFAULT_LEADERBOARD_DURATION);

	SettingWidgetBinder::BindWidgetToAudioFileSetting(sif, m_ui.notificationSoundPath, m_ui.notificationSoundBrowse, m_ui.notificationSoundOpen, m_ui.notificationSoundReset, "Achievements", "InfoSoundName", Path::Combine(EmuFolders::Resources, DEFAULT_INFO_SOUND_NAME), qApp->translate("AchievementSettingsWidget", AUDIO_FILE_FILTER), true, false);
	SettingWidgetBinder::BindWidgetToAudioFileSetting(sif, m_ui.unlockSoundPath, m_ui.unlockSoundBrowse, m_ui.unlockSoundOpen, m_ui.unlockSoundReset, "Achievements", "UnlockSoundName", Path::Combine(EmuFolders::Resources, DEFAULT_UNLOCK_SOUND_NAME), qApp->translate("AchievementSettingsWidget", AUDIO_FILE_FILTER), true, false);
	SettingWidgetBinder::BindWidgetToAudioFileSetting(sif, m_ui.lbSoundPath, m_ui.lbSoundBrowse, m_ui.lbSoundOpen, m_ui.lbSoundReset, "Achievements", "LBSubmitSoundName", Path::Combine(EmuFolders::Resources, DEFAULT_LBSUBMIT_SOUND_NAME), qApp->translate("AchievementSettingsWidget", AUDIO_FILE_FILTER), true, false);
	SettingWidgetBinder::BindWidgetToAudioFileSetting(sif, m_ui.completeSoundPath, m_ui.completeSoundBrowse, m_ui.completeSoundOpen, m_ui.completeSoundReset, "Achievements", "CompleteSoundName", Path::Combine(EmuFolders::Resources, DEFAULT_COMPLETE_SOUND_NAME), qApp->translate("AchievementSettingsWidget", AUDIO_FILE_FILTER), true, false);

	dialog()->registerWidgetHelp(m_ui.completeSound, tr("Set Completion Sound"), tr("Checked"), tr("Plays a sound effect when every achievement of a game or subset is unlocked."));
	dialog()->registerWidgetHelp(m_ui.completeSoundPath, tr("Set Completion Sound Path"), tr("Default"), tr("Custom audio file to play when every achievement of a game or subset is unlocked."));
	dialog()->registerWidgetHelp(m_ui.notificationScale, tr("Notification Size"), tr("100%"), tr("Changes how large the achievement/leaderboard popups are."));
	dialog()->registerWidgetHelp(m_ui.notificationOpacity, tr("Notification Opacity"), tr("100%"), tr("Changes how much of the game can be seen through the achievement/leaderboard popups."));
	dialog()->registerWidgetHelp(m_ui.enable, tr("Enable Achievements"), tr("Unchecked"), tr("When enabled and logged in, PCSX2 will scan for achievements on startup."));
	dialog()->registerWidgetHelp(m_ui.hardcoreMode, tr("Enable Hardcore Mode"), tr("Unchecked"), tr("\"Challenge\" mode for achievements, including leaderboard tracking. Disables save state, cheats, and slowdown functions."));
	dialog()->registerWidgetHelp(m_ui.achievementNotifications, tr("Show Achievement Notifications"), tr("Checked"), tr("Displays popup messages on events such as achievement unlocks and game completion."));
	dialog()->registerWidgetHelp(m_ui.achievementNotificationsDuration, tr("Unlock Notification Duration"), tr("3 Seconds"), tr("Determines the display duration for achievement unlock popups."));
	dialog()->registerWidgetHelp(m_ui.leaderboardNotifications, tr("Show Leaderboard Notifications"), tr("Checked"), tr("Displays popup messages when starting, submitting, or failing a leaderboard challenge."));
	dialog()->registerWidgetHelp(m_ui.leaderboardNotificationsDuration, tr("Leaderboard Notification Duration"), tr("3 Seconds"), tr("Determines the display duration for leaderboard notification popups."));
	dialog()->registerWidgetHelp(m_ui.soundEffects, tr("Enable Sound Effects"), tr("Checked"), tr("Plays sound effects for events such as achievement unlocks and leaderboard submissions."));
	dialog()->registerWidgetHelp(m_ui.soundEffectsBox, tr("Custom Sound Effect"), tr("Any"), tr("Customize the sound effect that are played whenever you received a notification, earned an achievement or submitted an entry to the leaderboard."));
	dialog()->registerWidgetHelp(m_ui.notificationSound, tr("Notification Sound"), tr("Checked"), tr("Plays a sound effect when achievement notifications appear."));
	dialog()->registerWidgetHelp(m_ui.notificationSoundPath, tr("Notification Sound Path"), tr("Default"), tr("Custom audio file to play for achievement notification alerts."));
	dialog()->registerWidgetHelp(m_ui.unlockSound, tr("Unlock Sound"), tr("Checked"), tr("Plays a sound effect when an achievement is unlocked."));
	dialog()->registerWidgetHelp(m_ui.unlockSoundPath, tr("Unlock Sound Path"), tr("Default"), tr("Custom audio file to play when an achievement is unlocked."));
	dialog()->registerWidgetHelp(m_ui.lbSound, tr("Leaderboard Sound"), tr("Checked"), tr("Plays a sound effect when submitting a leaderboard entry."));
	dialog()->registerWidgetHelp(m_ui.lbSoundPath, tr("Leaderboard Sound Path"), tr("Default"), tr("Custom audio file to play when submitting a leaderboard score."));
	dialog()->registerWidgetHelp(m_ui.overlays, tr("Enable In-Game Overlays"), tr("Checked"), tr("Shows icons in the screen when a challenge/primed achievement is active."));
	dialog()->registerWidgetHelp(m_ui.leaderboardOverlays, tr("Enable In-Game Leaderboard Overlays"), tr("Checked"), tr("Shows icons in the screen when leaderboard tracking is active."));
	dialog()->registerWidgetHelp(m_ui.overlayPosition, tr("Overlay Position"), tr("Bottom Right"), tr("Determines where achievement/leaderboard overlays are positioned on the screen."));
	dialog()->registerWidgetHelp(m_ui.notificationPosition, tr("Notification Position"), tr("Top Left"), tr("Determines where achievement/leaderboard notification popups are positioned on the screen."));
	dialog()->registerWidgetHelp(m_ui.encoreMode, tr("Enable Encore Mode"), tr("Unchecked"), tr("When enabled, each session will behave as if no achievements have been unlocked."));
	dialog()->registerWidgetHelp(m_ui.spectatorMode, tr("Enable Spectator Mode"), tr("Unchecked"), tr("When enabled, PCSX2 will assume all achievements are locked and not send any unlock notifications to the server."));
	dialog()->registerWidgetHelp(m_ui.unofficialAchievements, tr("Test Unofficial Achievements"), tr("Unchecked"), tr("When enabled, PCSX2 will list achievements from unofficial sets. Please note that these achievements are not tracked by RetroAchievements, so they unlock every time."));

	dialog()->registerWidgetHelp(m_ui.exportRules, tr("Export Achievement Rules"), tr("N/A"), tr("Saves what each achievement and leaderboard of the running game checks as a file, and opens its folder. This doesn't unlock or change anything."));

	connect(m_ui.enable, &QCheckBox::checkStateChanged, this, &AchievementSettingsWidget::updateEnableState);
	connect(m_ui.hardcoreMode, &QCheckBox::checkStateChanged, this, &AchievementSettingsWidget::updateEnableState);
	connect(m_ui.hardcoreMode, &QCheckBox::checkStateChanged, this, &AchievementSettingsWidget::onHardcoreModeStateChanged);
	connect(m_ui.achievementNotifications, &QCheckBox::checkStateChanged, this, &AchievementSettingsWidget::updateEnableState);
	connect(m_ui.leaderboardNotifications, &QCheckBox::checkStateChanged, this, &AchievementSettingsWidget::updateEnableState);
	connect(m_ui.soundEffects, &QCheckBox::checkStateChanged, this, &AchievementSettingsWidget::updateEnableState);
	connect(m_ui.notificationSound, &QCheckBox::checkStateChanged, this, &AchievementSettingsWidget::updateEnableState);
	connect(m_ui.unlockSound, &QCheckBox::checkStateChanged, this, &AchievementSettingsWidget::updateEnableState);
	connect(m_ui.lbSound, &QCheckBox::checkStateChanged, this, &AchievementSettingsWidget::updateEnableState);
	connect(m_ui.completeSound, &QCheckBox::checkStateChanged, this, &AchievementSettingsWidget::updateEnableState);
	connect(m_ui.previewUnlock, &QPushButton::clicked, this, [this]() { showPreview(Achievements::PreviewType::Unlock); });
	connect(m_ui.previewComplete, &QPushButton::clicked, this, [this]() { showPreview(Achievements::PreviewType::Complete); });
	connect(m_ui.previewLeaderboard, &QPushButton::clicked, this, [this]() { showPreview(Achievements::PreviewType::Leaderboard); });
	connect(m_ui.overlays, &QCheckBox::checkStateChanged, this, &AchievementSettingsWidget::updateEnableState);
	connect(m_ui.achievementNotificationsDuration, &QSlider::valueChanged, this, &AchievementSettingsWidget::onAchievementsNotificationDurationSliderChanged);
	connect(m_ui.resetAchievementNotificationsDuration, &QToolButton::clicked, this, &AchievementSettingsWidget::onAchievementsNotificationDurationSliderChanged);
	connect(m_ui.leaderboardNotificationsDuration, &QSlider::valueChanged, this, &AchievementSettingsWidget::onLeaderboardsNotificationDurationSliderChanged);
	connect(m_ui.resetLeaderboardNotificationsDuration, &QToolButton::clicked, this, &AchievementSettingsWidget::onLeaderboardsNotificationDurationSliderChanged);

	if (!dialog()->isPerGameSettings())
	{
		connect(m_ui.loginButton, &QPushButton::clicked, this, &AchievementSettingsWidget::onLoginLogoutPressed);
		connect(m_ui.viewProfile, &QPushButton::clicked, this, &AchievementSettingsWidget::onViewProfilePressed);
		connect(m_ui.exportRules, &QPushButton::clicked, this, &AchievementSettingsWidget::onExportRulesPressed);
		connect(g_emu_thread, &EmuThread::onAchievementsRefreshed, this, &AchievementSettingsWidget::onAchievementsRefreshed);
		updateLoginState();

		// force a refresh of game info
		Host::RunOnCPUThread(Host::OnAchievementsRefreshed);
	}
	else
	{
		// hide login and game info, not relevant for per-game
		m_ui.verticalLayout->removeWidget(m_ui.gameInfoBox);
		m_ui.gameInfoBox->hide();
		m_ui.verticalLayout->removeWidget(m_ui.loginBox);
		m_ui.loginBox->hide();

		// sound effects
		m_ui.verticalLayout->removeWidget(m_ui.soundEffectsBox);
		m_ui.soundEffectsBox->hide();
		m_ui.soundEffectsBox = nullptr;
	}

	updateEnableState();
	onAchievementsNotificationDurationSliderChanged();
	onLeaderboardsNotificationDurationSliderChanged();
}

AchievementSettingsWidget::~AchievementSettingsWidget() = default;

void AchievementSettingsWidget::updateEnableState()
{
	const bool enabled = dialog()->getEffectiveBoolValue("Achievements", "Enabled", false);
	const bool notifications = enabled && dialog()->getEffectiveBoolValue("Achievements", "Notifications", true);
	const bool lb_notifications = enabled && dialog()->getEffectiveBoolValue("Achievements", "LeaderboardNotifications", true);
	const bool sound = dialog()->getEffectiveBoolValue("Achievements", "SoundEffects", true);
	const bool info = enabled && sound && dialog()->getEffectiveBoolValue("Achievements", "InfoSound", true);
	const bool unlock = enabled && sound && dialog()->getEffectiveBoolValue("Achievements", "UnlockSound", true);
	const bool lbsound = enabled && sound && dialog()->getEffectiveBoolValue("Achievements", "LBSubmitSound", true);
	const bool complete = enabled && sound && dialog()->getEffectiveBoolValue("Achievements", "CompleteSound", true);

	m_ui.hardcoreMode->setEnabled(enabled);
	m_ui.achievementNotifications->setEnabled(enabled);
	m_ui.leaderboardNotifications->setEnabled(enabled);
	m_ui.achievementNotificationsDuration->setEnabled(notifications);
	m_ui.resetAchievementNotificationsDuration->setEnabled(notifications);
	m_ui.achievementNotificationsDurationLabel->setEnabled(notifications);
	m_ui.leaderboardNotificationsDuration->setEnabled(lb_notifications);
	m_ui.resetLeaderboardNotificationsDuration->setEnabled(lb_notifications);
	m_ui.leaderboardNotificationsDurationLabel->setEnabled(lb_notifications);

	if (!dialog()->isPerGameSettings())
	{
		m_ui.notificationSoundPath->setEnabled(info);
		m_ui.notificationSoundBrowse->setEnabled(info);
		m_ui.notificationSoundOpen->setEnabled(info);
		m_ui.notificationSoundReset->setEnabled(info);
		m_ui.notificationSound->setEnabled(enabled);
		m_ui.unlockSoundPath->setEnabled(unlock);
		m_ui.unlockSoundBrowse->setEnabled(unlock);
		m_ui.unlockSoundOpen->setEnabled(unlock);
		m_ui.unlockSoundReset->setEnabled(unlock);
		m_ui.unlockSound->setEnabled(enabled);
		m_ui.lbSoundPath->setEnabled(lbsound);
		m_ui.lbSoundOpen->setEnabled(lbsound);
		m_ui.lbSoundBrowse->setEnabled(lbsound);
		m_ui.lbSoundReset->setEnabled(lbsound);
		m_ui.lbSound->setEnabled(enabled);
		m_ui.completeSoundPath->setEnabled(complete);
		m_ui.completeSoundOpen->setEnabled(complete);
		m_ui.completeSoundBrowse->setEnabled(complete);
		m_ui.completeSoundReset->setEnabled(complete);
		m_ui.completeSound->setEnabled(enabled);
	}

	m_ui.soundEffects->setEnabled(enabled);
	m_ui.overlays->setEnabled(enabled);
	m_ui.leaderboardOverlays->setEnabled(enabled);

	const bool overlays_enabled = enabled && (dialog()->getEffectiveBoolValue("Achievements", "Overlays", true) ||
												 dialog()->getEffectiveBoolValue("Achievements", "LBOverlays", true));
	const bool notifications_enabled = enabled && (dialog()->getEffectiveBoolValue("Achievements", "Notifications", true) ||
													  dialog()->getEffectiveBoolValue("Achievements", "LeaderboardNotifications", true));
	m_ui.overlaySettingsBox->setEnabled(overlays_enabled || notifications_enabled);
	m_ui.overlayPosition->setEnabled(overlays_enabled);
	m_ui.overlayPositionLabel->setEnabled(overlays_enabled);
	m_ui.notificationPosition->setEnabled(notifications_enabled);
	m_ui.notificationPositionLabel->setEnabled(notifications_enabled);
	m_ui.notificationScale->setEnabled(notifications_enabled);
	m_ui.notificationScaleLabel->setEnabled(notifications_enabled);
	m_ui.notificationOpacity->setEnabled(notifications_enabled);
	m_ui.notificationOpacityLabel->setEnabled(notifications_enabled);

	m_ui.encoreMode->setEnabled(enabled);
	m_ui.spectatorMode->setEnabled(enabled);
	m_ui.unofficialAchievements->setEnabled(enabled);
}

void AchievementSettingsWidget::onHardcoreModeStateChanged()
{
	if (!QtHost::IsVMValid())
		return;

	const bool enabled = dialog()->getEffectiveBoolValue("Achievements", "Enabled", false);
	const bool challenge = dialog()->getEffectiveBoolValue("Achievements", "ChallengeMode", false);
	if (!enabled || !challenge)
		return;

	// don't bother prompting if the game doesn't have achievements
	auto lock = Achievements::GetLock();
	if (!Achievements::HasActiveGame() || !Achievements::HasAchievementsOrLeaderboards())
		return;

	if (QMessageBox::question(
			QtUtils::GetRootWidget(this), tr("Reset System"),
			tr("Hardcore mode will not be enabled until the system is reset. Do you want to reset the system now?")) !=
		QMessageBox::Yes)
	{
		return;
	}

	g_emu_thread->resetVM();
}

void AchievementSettingsWidget::onAchievementsNotificationDurationSliderChanged()
{
	const float duration = dialog()->getEffectiveFloatValue("Achievements", "NotificationsDuration",
		Pcsx2Config::AchievementsOptions::DEFAULT_NOTIFICATION_DURATION);
	m_ui.achievementNotificationsDurationLabel->setText(tr("%n seconds", nullptr, static_cast<int>(duration)));
}

void AchievementSettingsWidget::onLeaderboardsNotificationDurationSliderChanged()
{
	const float duration = dialog()->getEffectiveFloatValue("Achievements", "LeaderboardsDuration",
		Pcsx2Config::AchievementsOptions::DEFAULT_LEADERBOARD_DURATION);
	m_ui.leaderboardNotificationsDurationLabel->setText(tr("%n seconds", nullptr, static_cast<int>(duration)));
}

/// Draws the popup on the desktop when no game or Big Picture window is there to draw it.
/// Follows the look of ImGuiFullscreen::DrawNotifications().
static void ShowDesktopPreview(QWidget* parent, const QString& title, const QString& text, bool highlight, int scale_percent,
	int opacity_percent, int position, int duration_ms)
{
	static QPointer<QFrame> s_popup;
	delete s_popup;

	const double scale = (scale_percent / 100.0) * (highlight ? 1.25 : 1.0);
	const auto scaled = [scale](double value) { return static_cast<int>(value * scale); };

	QFrame* popup = new QFrame(parent, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowTransparentForInput);
	s_popup = popup;
	popup->setAttribute(Qt::WA_DeleteOnClose);
	popup->setAttribute(Qt::WA_ShowWithoutActivating);
	popup->setObjectName(QStringLiteral("achievementPreview"));
	popup->setStyleSheet(QStringLiteral("#achievementPreview { background: #212121; border: %1px solid %2; }"
										"QLabel { color: white; background: transparent; }")
			.arg(highlight ? 2 : 1)
			.arg(highlight ? QStringLiteral("#e8b92f") : QStringLiteral("#484848")));

	QHBoxLayout* layout = new QHBoxLayout(popup);
	layout->setContentsMargins(scaled(14), scaled(8), scaled(14), scaled(8));
	layout->setSpacing(scaled(8));

	const int badge_size = scaled(highlight ? 48 : 36);
	QLabel* badge = new QLabel(popup);
	badge->setPixmap(QIcon(QStringLiteral("%1/icons/AppIconLarge.png").arg(QString::fromStdString(EmuFolders::Resources)))
			.pixmap(QSize(badge_size, badge_size)));
	layout->addWidget(badge);

	QVBoxLayout* text_layout = new QVBoxLayout();
	text_layout->setSpacing(scaled(3));
	const auto add_label = [&](const QString& label_text, double pixels) {
		QLabel* label = new QLabel(label_text, popup);
		QFont font(label->font());
		font.setPixelSize(std::max(scaled(pixels), 6));
		label->setFont(font);
		text_layout->addWidget(label);
		return label;
	};
	QLabel* title_label = add_label(title, 18);
	if (highlight)
		title_label->setStyleSheet(QStringLiteral("color: #ffd85c;"));
	add_label(text, 13);
	layout->addLayout(text_layout);

	popup->setWindowOpacity(opacity_percent / 100.0);
	popup->adjustSize();

	// Same nine places as in a game, but on the screen that has the settings window.
	const int cell = std::clamp(position - 1, 0, 8);
	const QRect area = parent->screen()->availableGeometry().adjusted(20, 20, -20, -20);
	const int x = area.left() + ((area.width() - popup->width()) * (cell % 3)) / 2;
	const int y = area.top() + ((area.height() - popup->height()) * (cell / 3)) / 2;
	popup->move(x, y);
	popup->show();
	QTimer::singleShot(duration_ms, popup, &QWidget::close);
}

void AchievementSettingsWidget::showPreview(Achievements::PreviewType type)
{
	// Paused games don't draw new frames, so the popup would only show up later.
	const bool in_game = (QtHost::IsVMValid() && !QtHost::IsVMPaused()) || g_emu_thread->isRunningFullscreenUI();

	// Goes through the CPU thread, so that a setting which was just changed is already in use.
	Host::RunOnCPUThread([type]() { Achievements::ShowPreview(type); });

	const int position = dialog()->getEffectiveIntValue("Achievements", "NotificationPosition", static_cast<int>(OsdOverlayPos::TopLeft));
	if (in_game || position == static_cast<int>(OsdOverlayPos::None))
		return;

	QString title, text;
	int duration = dialog()->getEffectiveIntValue("Achievements", "NotificationsDuration",
		Pcsx2Config::AchievementsOptions::DEFAULT_NOTIFICATION_DURATION);
	switch (type)
	{
		case Achievements::PreviewType::Complete:
			title = tr("Mastered Sample Game");
			text = tr("50 achievements, 400 points");
			duration = 20;
			break;
		case Achievements::PreviewType::Leaderboard:
			title = tr("Sample Leaderboard");
			text = tr("Your Time: 1:23.45 (Submitting)");
			duration = dialog()->getEffectiveIntValue("Achievements", "LeaderboardsDuration",
				Pcsx2Config::AchievementsOptions::DEFAULT_LEADERBOARD_DURATION);
			break;
		case Achievements::PreviewType::Unlock:
		default:
			title = tr("Sample Achievement");
			text = tr("This is how an unlocked achievement will look.");
			break;
	}

	ShowDesktopPreview(QtUtils::GetRootWidget(this), title, text, type == Achievements::PreviewType::Complete, m_ui.notificationScale->value(),
		m_ui.notificationOpacity->value(), position, duration * 1000);
}

void AchievementSettingsWidget::updateLoginState()
{
	const std::string username(Host::GetBaseStringSettingValue("Achievements", "Username"));
	const bool logged_in = !username.empty();

	if (logged_in)
	{
		const u64 login_unix_timestamp =
			StringUtil::FromChars<u64>(Host::GetBaseStringSettingValue("Achievements", "LoginTimestamp", "0")).value_or(0);
		const QDateTime login_timestamp(QDateTime::fromSecsSinceEpoch(static_cast<qint64>(login_unix_timestamp)));
		m_ui.loginStatus->setText(tr("Username: %1\nLogin token generated on %2.")
				.arg(QString::fromStdString(username))
				.arg(QLocale::system().toString(login_timestamp, QLocale::LongFormat)));
		m_ui.loginButton->setText(tr("Logout"));
	}
	else
	{
		m_ui.loginStatus->setText(tr("Not Logged In."));
		m_ui.loginButton->setText(tr("Login..."));
	}

	m_ui.viewProfile->setEnabled(logged_in);
}

void AchievementSettingsWidget::onLoginLogoutPressed()
{
	if (!Host::GetBaseStringSettingValue("Achievements", "Username").empty())
	{
		Host::RunOnCPUThread([]() { Achievements::Logout(); }, true);
		updateLoginState();
		return;
	}

	AchievementLoginDialog login(this, Achievements::LoginRequestReason::UserInitiated);
	int res = login.exec();
	if (res != 0)
		return;

	updateLoginState();

	// Login can enable achievements/hardcore.
	if (!m_ui.enable->isChecked() && Host::GetBaseBoolSettingValue("Achievements", "Enabled", false))
	{
		QSignalBlocker sb(m_ui.enable);
		m_ui.enable->setChecked(true);
		updateEnableState();
	}
	if (!m_ui.hardcoreMode->isChecked() && Host::GetBaseBoolSettingValue("Achievements", "ChallengeMode", false))
	{
		QSignalBlocker sb(m_ui.hardcoreMode);
		m_ui.hardcoreMode->setChecked(true);
	}
}

void AchievementSettingsWidget::onViewProfilePressed()
{
	const std::string username(Host::GetBaseStringSettingValue("Achievements", "Username"));
	if (username.empty())
		return;

	const QByteArray encoded_username(QUrl::toPercentEncoding(QString::fromStdString(username)));
	QtUtils::OpenURL(
		QtUtils::GetRootWidget(this),
		QUrl(QStringLiteral("https://retroachievements.org/user/%1").arg(QString::fromUtf8(encoded_username))));
}

void AchievementSettingsWidget::onAchievementsRefreshed(quint32 id, const QString& game_info_string)
{
	m_ui.gameInfo->setText(game_info_string);

	const auto lock = Achievements::GetLock();
	m_ui.exportRules->setEnabled(Achievements::HasAchievements());
}

void AchievementSettingsWidget::onExportRulesPressed()
{
	Error error;
	const std::string path = Achievements::ExportRules(&error);
	if (path.empty())
	{
		QMessageBox::warning(QtUtils::GetRootWidget(this), tr("Export Achievement Rules"), QString::fromStdString(error.GetDescription()));
		return;
	}

	QMessageBox::information(QtUtils::GetRootWidget(this), tr("Export Achievement Rules"),
		tr("Saved \"%1\".").arg(QtUtils::StringViewToQString(Path::GetFileName(path))));
	QtUtils::OpenURL(QtUtils::GetRootWidget(this), QUrl::fromLocalFile(QString::fromStdString(Achievements::GetRulesFolder())));
}

#include "moc_AchievementSettingsWidget.cpp"
