// SPDX-FileCopyrightText: 2002-2026 PCSX2 Dev Team
// SPDX-License-Identifier: GPL-3.0+

#include "MainWindow.h"
#include "QtHost.h"
#include "QtUtils.h"
#include "SettingWidgetBinder.h"
#include "Settings/GameCheatSettingsWidget.h"
#include "Settings/SettingsWindow.h"

#include "pcsx2/Patch.h"

#include "common/Error.h"
#include "common/HeterogeneousContainers.h"

#include <QtCore/QSortFilterProxyModel>
#include <QtGui/QMouseEvent>
#include <QtGui/QStandardItemModel>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QScrollBar>

GameCheatSettingsWidget::GameCheatSettingsWidget(SettingsWindow* settings_dialog, QWidget* parent)
	: SettingsWidget(settings_dialog, parent)
{
	setupTab(m_ui);

	m_model = new QStandardItemModel(this);

	QStringList headers;
	headers.push_back(tr("Name"));
	headers.push_back(tr("Author"));
	headers.push_back(tr("Description"));
	m_model->setHorizontalHeaderLabels(headers);

	m_model_proxy = new QSortFilterProxyModel(this);
	m_model_proxy->setSourceModel(m_model);
	m_model_proxy->setRecursiveFilteringEnabled(true);
	m_model_proxy->setAutoAcceptChildRows(true);
	m_model_proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);

	m_ui.cheatList->setModel(m_model_proxy);
	reloadList();

	m_ui.cheatList->expandAll();

	m_ui.cheatList->viewport()->installEventFilter(this);
	m_ui.cheatList->viewport()->setMouseTracking(true);

	SettingsInterface* sif = dialog()->getSettingsInterface();
	SettingWidgetBinder::BindWidgetToBoolSetting(sif, m_ui.enableCheats, "EmuCore", "EnableCheats", false);
	SettingWidgetBinder::BindWidgetToBoolSetting(sif, m_ui.allCRCsCheckbox, "EmuCore", "ShowCheatsForAllCRCs", false);
	updateListEnabled();

	connect(m_ui.enableCheats, &QCheckBox::checkStateChanged, this, &GameCheatSettingsWidget::updateListEnabled);
	connect(m_ui.cheatList, &QTreeView::doubleClicked, this, &GameCheatSettingsWidget::onCheatListItemDoubleClicked);
	connect(m_model, &QStandardItemModel::itemChanged, this, &GameCheatSettingsWidget::onCheatListItemChanged);
	connect(m_ui.reloadCheats, &QPushButton::clicked, this, &GameCheatSettingsWidget::onReloadClicked);
	connect(m_ui.loadCheatFile, &QPushButton::clicked, this, &GameCheatSettingsWidget::onLoadCheatFileClicked);
	m_ui.cheatList->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_ui.cheatList, &QTreeView::customContextMenuRequested, this, &GameCheatSettingsWidget::onCheatListContextMenuRequested);
	connect(m_ui.enableAll, &QPushButton::clicked, this, [this]() { setStateForAll(true); });
	connect(m_ui.disableAll, &QPushButton::clicked, this, [this]() { setStateForAll(false); });
	connect(m_ui.allCRCsCheckbox, &QCheckBox::checkStateChanged, this, &GameCheatSettingsWidget::onReloadClicked);
	connect(m_ui.searchText, &QLineEdit::textChanged, this, [this](const QString& text) {
		m_model_proxy->setFilterFixedString(text);
		m_ui.cheatList->expandAll();
	});
	connect(dialog(), &SettingsWindow::discSerialChanged, this, &GameCheatSettingsWidget::reloadList);

	dialog()->registerWidgetHelp(m_ui.enableCheats, tr("Enable Cheats"), tr("Unchecked"),
		tr("Enables loading cheats from pnach files."));
	dialog()->registerWidgetHelp(m_ui.loadCheatFile, tr("Load Cheat File"), tr("None"),
		tr("Copies a .pnach file to the cheats folder with the name this game needs. Right-click a cheat in the list to make it a favorite or to move it."));
	dialog()->registerWidgetHelp(m_ui.allCRCsCheckbox, tr("Show Cheats For All CRCs"), tr("Checked"),
		tr("Toggles scanning patch files for all CRCs of the game. With this enabled available patches for the game serial with different CRCs will also be loaded."));
}

GameCheatSettingsWidget::~GameCheatSettingsWidget() = default;

void GameCheatSettingsWidget::onCheatListItemDoubleClicked(const QModelIndex& index)
{
	const QModelIndex source_index = m_model_proxy->mapToSource(index);
	const QModelIndex sibling_index = source_index.sibling(source_index.row(), 0);
	QStandardItem* item = m_model->itemFromIndex(sibling_index);
	if (!item)
		return;

	if (item->hasChildren() && index.column() != 0)
	{
		const QModelIndex view_sibling_index = index.sibling(index.row(), 0);
		const bool isExpanded = m_ui.cheatList->isExpanded(view_sibling_index);
		if (isExpanded)
			m_ui.cheatList->collapse(view_sibling_index);
		else
			m_ui.cheatList->expand(view_sibling_index);
		return;
	}

	QVariant data = item->data(NAME_ROLE);
	if (!data.isValid())
		return;

	std::string cheat_name = data.toString().toStdString();
	const bool new_state = !(item->checkState() == Qt::Checked);
	item->setCheckState(new_state ? Qt::Checked : Qt::Unchecked);
	setCheatEnabled(std::move(cheat_name), new_state, true);
}

void GameCheatSettingsWidget::onCheatListItemChanged(QStandardItem* item)
{
	QVariant data = item->data(NAME_ROLE);
	if (!data.isValid())
		return;

	std::string cheat_name = data.toString().toStdString();
	const bool current_enabled =
		(std::find(m_enabled_patches.begin(), m_enabled_patches.end(), cheat_name) != m_enabled_patches.end());
	const bool current_checked = (item->checkState() == Qt::Checked);
	if (current_enabled == current_checked)
		return;

	setCheatEnabled(std::move(cheat_name), current_checked, true);
}

void GameCheatSettingsWidget::onCheatListItemHovered(const QModelIndex& index)
{
	const QModelIndex source_index = m_model_proxy->mapToSource(index);
	const QModelIndex sibling_index = source_index.siblingAtColumn(0);
	QStandardItem* item = m_model->itemFromIndex(sibling_index);
	if (!item || !item->isCheckable())
	{
		m_ui.appliedLabel->clear();
		return;
	}

	std::optional<Patch::patch_place_type> place;

	bool ok;
	int place_value = item->data(PLACE_ROLE).toInt(&ok);
	if (ok)
	{
		// The patch commands in the group are all applied at the same time.
		place = static_cast<Patch::patch_place_type>(place_value);
	}

	m_ui.appliedLabel->setText(tr("<strong>Applied:</strong> %1").arg(Patch::PlaceToString(place)));
}

void GameCheatSettingsWidget::onReloadClicked()
{
	reloadList();
	m_ui.cheatList->expandAll();

	// reload it on the emu thread too, so it picks up any changes
	g_emu_thread->reloadPatches();
}

void GameCheatSettingsWidget::onLoadCheatFileClicked()
{
	const QString path = QFileDialog::getOpenFileName(
		QtUtils::GetRootWidget(this), tr("Load Cheat File"), QString(), tr("Cheat Files (*.pnach)"));
	if (path.isEmpty())
		return;

	bool replace = false;
	if (m_model->rowCount() > 0)
	{
		QMessageBox mbox(QtUtils::GetRootWidget(this));
		mbox.setWindowTitle(tr("Load Cheat File"));
		mbox.setIcon(QMessageBox::Question);
		mbox.setText(tr("Do you want to add these cheats to the current ones, or replace all of them? Cheats with the same name are always replaced. The old files stay in the cheats folder as a backup."));
		const QPushButton* add_button = mbox.addButton(tr("Add"), QMessageBox::AcceptRole);
		const QPushButton* replace_button = mbox.addButton(tr("Replace"), QMessageBox::AcceptRole);
		mbox.addButton(QMessageBox::Cancel);
		mbox.exec();
		if (mbox.clickedButton() != add_button && mbox.clickedButton() != replace_button)
			return;
		replace = (mbox.clickedButton() == replace_button);
	}

	Error error;
	u32 num_cheats = 0;
	if (!Patch::ImportCheatFile(QDir::toNativeSeparators(path).toStdString(), dialog()->getSerial(), dialog()->getDiscCRC(), replace,
			*dialog()->getSettingsInterface(), &num_cheats, &error))
	{
		QMessageBox::critical(
			QtUtils::GetRootWidget(this), tr("Load Cheat File"), QString::fromStdString(error.GetDescription()));
		return;
	}

	// Cheats in the file could have been hidden in the quick menu before.
	dialog()->getSettingsInterface()->Save();
	onReloadClicked();
	QMessageBox::information(QtUtils::GetRootWidget(this), tr("Load Cheat File"),
		tr("%n cheat(s) loaded. Tick the ones that you want to use.", nullptr, static_cast<int>(num_cheats)));
}

void GameCheatSettingsWidget::onCheatListContextMenuRequested(const QPoint& pos)
{
	const QModelIndex source_index = m_model_proxy->mapToSource(m_ui.cheatList->indexAt(pos));
	QStandardItem* item = m_model->itemFromIndex(source_index.siblingAtColumn(0));
	if (!item || !item->data(NAME_ROLE).isValid())
		return;

	const std::string name = item->data(NAME_ROLE).toString().toStdString();
	SettingsInterface* si = dialog()->getSettingsInterface();
	const std::vector<std::string> favorites = si->GetStringList(Patch::CHEATS_CONFIG_SECTION, Patch::CHEAT_FAVORITE_CONFIG_KEY);
	const bool favorite = std::find(favorites.begin(), favorites.end(), name) != favorites.end();

	QMenu menu(this);
	const QAction* favorite_action = menu.addAction(favorite ? tr("Remove From Favorites") : tr("Add To Favorites"));
	menu.addSeparator();
	QAction* up_action = menu.addAction(tr("Move Up"));
	QAction* down_action = menu.addAction(tr("Move Down"));
	up_action->setEnabled(moveCheat(name, -1, true));
	down_action->setEnabled(moveCheat(name, 1, true));

	menu.addSeparator();
	const QAction* remove_action = menu.addAction(tr("Remove..."));

	const QAction* action = menu.exec(m_ui.cheatList->viewport()->mapToGlobal(pos));
	if (!action)
		return;

	if (action == remove_action)
	{
		if (QMessageBox::question(QtUtils::GetRootWidget(this), tr("Remove Cheat"),
				tr("Remove \"%1\" for good? It gets deleted from the cheat file, and has to be loaded again if you want it back.")
					.arg(QString::fromStdString(name))) != QMessageBox::Yes)
		{
			return;
		}

		Error error;
		if (!Patch::RemoveCheat(name, dialog()->getSerial(), dialog()->getDiscCRC(), m_ui.allCRCsCheckbox->isChecked(), *si, &error))
			QMessageBox::critical(QtUtils::GetRootWidget(this), tr("Remove Cheat"), QString::fromStdString(error.GetDescription()));
		saveAndRefreshList();
		g_emu_thread->reloadPatches();
		return;
	}

	if (action == favorite_action)
		Patch::SetCheatFavorite(*si, name, !favorite);
	else
		moveCheat(name, (action == up_action) ? -1 : 1, false);
	saveAndRefreshList();
}

bool GameCheatSettingsWidget::moveCheat(const std::string& name, int direction, bool only_check)
{
	SettingsInterface* si = dialog()->getSettingsInterface();
	const std::vector<std::string> favorites = si->GetStringList(Patch::CHEATS_CONFIG_SECTION, Patch::CHEAT_FAVORITE_CONFIG_KEY);
	const auto is_favorite = [&favorites](const std::string& it) {
		return std::find(favorites.begin(), favorites.end(), it) != favorites.end();
	};

	const auto it = std::find_if(m_patches.begin(), m_patches.end(), [&name](const Patch::PatchInfo& pi) { return pi.name == name; });
	if (it == m_patches.end())
		return false;

	// Groups are shown as folders here, so skip over the cheats that are in another one.
	const int index = static_cast<int>(std::distance(m_patches.begin(), it));
	for (int other = index + direction; other >= 0 && other < static_cast<int>(m_patches.size()); other += direction)
	{
		if (m_patches[other].GetNameParentPart() == it->GetNameParentPart() && is_favorite(m_patches[other].name) == is_favorite(name))
			return only_check || Patch::MoveCheat(*si, m_patches, name, other - index);
	}

	return false;
}

void GameCheatSettingsWidget::saveAndRefreshList()
{
	dialog()->getSettingsInterface()->Save();
	g_emu_thread->reloadGameSettings();

	const int scroll_position = m_ui.cheatList->verticalScrollBar()->value();
	reloadList();
	m_ui.cheatList->expandAll();
	m_ui.cheatList->verticalScrollBar()->setValue(scroll_position);
}

void GameCheatSettingsWidget::updateListEnabled()
{
	const bool cheats_enabled = dialog()->getEffectiveBoolValue("EmuCore", "EnableCheats", false);
	m_ui.cheatList->setEnabled(cheats_enabled);
	m_ui.enableAll->setEnabled(cheats_enabled);
	m_ui.disableAll->setEnabled(cheats_enabled);
	m_ui.reloadCheats->setEnabled(cheats_enabled);
	m_ui.loadCheatFile->setEnabled(cheats_enabled && !dialog()->getSerial().empty());
	m_ui.allCRCsCheckbox->setEnabled(cheats_enabled && !dialog()->getSerial().empty());
	m_ui.searchText->setEnabled(cheats_enabled);
}

void GameCheatSettingsWidget::disableAllCheats()
{
	SettingsInterface* si = dialog()->getSettingsInterface();
	// Keeps the favorites and the order.
	si->DeleteValue(Patch::CHEATS_CONFIG_SECTION, Patch::PATCH_ENABLE_CONFIG_KEY);
	si->Save();
}

bool GameCheatSettingsWidget::eventFilter(QObject* watched, QEvent* event)
{
	if (watched == m_ui.cheatList->viewport())
	{
		switch (event->type())
		{
			case QEvent::MouseMove:
			{
				QMouseEvent* mouse_event = static_cast<QMouseEvent*>(event);
				onCheatListItemHovered(m_ui.cheatList->indexAt(mouse_event->position().toPoint()));
				return true;
			}
			case QEvent::Leave:
			{
				onCheatListItemHovered(QModelIndex());
				return true;
			}
			default:
			{
			}
		}
	}

	return SettingsWidget::eventFilter(watched, event);
}

void GameCheatSettingsWidget::resizeEvent(QResizeEvent* event)
{
	QWidget::resizeEvent(event);
	QtUtils::ResizeColumnsForTreeView(m_ui.cheatList, {320, 100, -1});
}

void GameCheatSettingsWidget::setCheatEnabled(std::string name, bool enabled, bool save_and_reload_settings)
{
	SettingsInterface* si = dialog()->getSettingsInterface();
	auto it = std::find(m_enabled_patches.begin(), m_enabled_patches.end(), name);

	if (enabled)
	{
		si->AddToStringList(Patch::CHEATS_CONFIG_SECTION, Patch::PATCH_ENABLE_CONFIG_KEY, name.c_str());
		if (it == m_enabled_patches.end())
			m_enabled_patches.push_back(std::move(name));
	}
	else
	{
		si->RemoveFromStringList(Patch::CHEATS_CONFIG_SECTION, Patch::PATCH_ENABLE_CONFIG_KEY, name.c_str());
		if (it != m_enabled_patches.end())
			m_enabled_patches.erase(it);
	}

	if (save_and_reload_settings)
	{
		si->Save();
		g_emu_thread->reloadGameSettings();
	}
}

void GameCheatSettingsWidget::setStateForAll(bool enabled)
{
	// Temporarily disconnect from itemChanged to prevent redundant saves
	disconnect(m_model, &QStandardItemModel::itemChanged, this, &GameCheatSettingsWidget::onCheatListItemChanged);

	setStateRecursively(nullptr, enabled);
	dialog()->getSettingsInterface()->Save();
	g_emu_thread->reloadGameSettings();

	connect(m_model, &QStandardItemModel::itemChanged, this, &GameCheatSettingsWidget::onCheatListItemChanged);
}

void GameCheatSettingsWidget::setStateRecursively(QStandardItem* parent, bool enabled)
{
	const int count = parent ? parent->rowCount() : m_model->rowCount();
	for (int i = 0; i < count; i++)
	{
		QStandardItem* item = parent ? parent->child(i, 0) : m_model->item(i, 0);
		QVariant data = item->data(NAME_ROLE);
		if (data.isValid())
		{
			if ((item->checkState() == Qt::Checked) != enabled)
			{
				item->setCheckState(enabled ? Qt::Checked : Qt::Unchecked);
				setCheatEnabled(data.toString().toStdString(), enabled, false);
			}
		}
		else
		{
			setStateRecursively(item, enabled);
		}
	}
}

void GameCheatSettingsWidget::reloadList()
{
	u32 num_unlabelled_codes = 0;
	bool showAllCRCS = m_ui.allCRCsCheckbox->isChecked();
	m_patches = Patch::GetPatchInfo(dialog()->getSerial(), dialog()->getDiscCRC(), true, showAllCRCS, &num_unlabelled_codes);
	Patch::SortCheats(&m_patches, *dialog()->getSettingsInterface());
	const std::vector<std::string> favorites =
		dialog()->getSettingsInterface()->GetStringList(Patch::CHEATS_CONFIG_SECTION, Patch::CHEAT_FAVORITE_CONFIG_KEY);
	m_enabled_patches =
		dialog()->getSettingsInterface()->GetStringList(Patch::CHEATS_CONFIG_SECTION, Patch::PATCH_ENABLE_CONFIG_KEY);

	m_parent_map.clear();
	m_model->removeRows(0, m_model->rowCount());
	m_ui.allCRCsCheckbox->setEnabled(!dialog()->getSerial().empty() && m_ui.cheatList->isEnabled());

	for (const Patch::PatchInfo& pi : m_patches)
	{
		const bool enabled =
			(std::find(m_enabled_patches.begin(), m_enabled_patches.end(), pi.name) != m_enabled_patches.end());

		const std::string_view parent_part = pi.GetNameParentPart();
		QStandardItem* parent = getTreeViewParent(parent_part);
		QList<QStandardItem*> items = populateTreeViewRow(pi, enabled);
		if (std::find(favorites.begin(), favorites.end(), pi.name) != favorites.end())
			items.front()->setText(QStringLiteral("\u2605 %1").arg(items.front()->text()));
		if (parent)
			parent->appendRow(items);
		else
			m_model->appendRow(items);
	}

	// Hide root indicator when there's no groups, frees up some whitespace.
	m_ui.cheatList->setRootIsDecorated(!m_parent_map.empty());

	if (num_unlabelled_codes > 0)
	{
		QStandardItem* item = new QStandardItem();
		item->setText(tr("%1 unlabelled patch codes will automatically activate.").arg(num_unlabelled_codes));
		m_model->appendRow(item);
	}
}

QStandardItem* GameCheatSettingsWidget::getTreeViewParent(const std::string_view parent)
{
	if (parent.empty())
		return nullptr;

	auto it = m_parent_map.find(parent);
	if (it != m_parent_map.end())
		return it->second;

	std::string_view this_part = parent;
	QStandardItem* parent_to_this = nullptr;
	const std::string_view::size_type pos = parent.rfind('\\');
	if (pos != std::string::npos && pos != (parent.size() - 1))
	{
		// go up the chain until we find the real parent, then back down
		parent_to_this = getTreeViewParent(parent.substr(0, pos));
		this_part = parent.substr(pos + 1);
	}

	QStandardItem* item = new QStandardItem();
	item->setText(QString::fromUtf8(this_part.data(), this_part.length()));

	if (parent_to_this)
		parent_to_this->appendRow(item);
	else
		m_model->appendRow(item);

	m_parent_map.emplace(parent, item);
	return item;
}

QList<QStandardItem*> GameCheatSettingsWidget::populateTreeViewRow(const Patch::PatchInfo& pi, bool enabled)
{
	QList<QStandardItem*> items;

	QStandardItem* nameItem = new QStandardItem();
	const std::string_view name_part = pi.GetNamePart();
	nameItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemNeverHasChildren | Qt::ItemIsEnabled);
	nameItem->setCheckState(enabled ? Qt::Checked : Qt::Unchecked);
	nameItem->setData(QString::fromStdString(pi.name), NAME_ROLE);
	if (pi.place.has_value())
		nameItem->setData(static_cast<int>(*pi.place), PLACE_ROLE);
	if (!name_part.empty())
		nameItem->setText(QString::fromUtf8(name_part.data(), name_part.length()));

	QStandardItem* authorItem = new QStandardItem(QString::fromStdString(pi.author));
	QStandardItem* descriptionItem = new QStandardItem(QString::fromStdString(pi.description));
	descriptionItem->setToolTip(QString::fromStdString(pi.description));

	items.push_back(nameItem);
	items.push_back(authorItem);
	items.push_back(descriptionItem);
	return items;
}

#include "moc_GameCheatSettingsWidget.cpp"
