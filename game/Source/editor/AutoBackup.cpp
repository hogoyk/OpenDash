#include "AutoBackup.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <system_error>
#include <thread>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include <memory>
#include <set>

#include "AlertLayer.h"
#include "ButtonSprite.h"
#include "GDTextInput.h"
#include "GJSelectionStrip.h"
#include "LocalLevelManager.h"
#include "MenuItemToggler.h"
#include "PopupLayer.h"
#include "ScrollableContentLayer.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/ui/Scale9Sprite.h"
#include "GameManager.h"
#include "EditorPausePopups.h"
#include "GameToolbox/filepicker.h"
#include "GameToolbox/gdsave.h"
#include "GameToolbox/nodes.h"
#include "axmol/platform/FileUtils.h"
#include "fmt/format.h"
#include "fmt/printf.h"

namespace fs = std::filesystem;

namespace
{
	std::atomic<bool> s_writing{false};

	bool endsWith(const std::string& s, const char* end)
	{
		const size_t n = std::char_traits<char>::length(end);
		return s.size() >= n && s.compare(s.size() - n, n, end) == 0;
	}

	// "YYYY-mm-dd_HH-MM-SS": '-' at 4, 7, 13, 16, '_' at 10, else digits
	bool isStamp(const std::string& s)
	{
		if (s.size() != 19) return false;
		for (size_t i = 0; i < 19; i++)
		{
			if (i == 4 || i == 7 || i == 10 || i == 13 || i == 16)
			{
				if (s[i] != (i == 10 ? '_' : '-')) return false;
			}
			else if (!std::isdigit((unsigned char)s[i]))
				return false;
		}
		return true;
	}

	// a backup file gone: its copy in the linked folder (web / Android) too
	bool removeBackup(const std::string& dirSlash, const std::string& file)
	{
		if (std::remove((dirSlash + file).c_str()) != 0) return false;
		filepicker::linkedFolderRemove(file);
		return true;
	}

	// FUN_140073820
	bool writeAtomic(const std::string& path, const std::string& data)
	{
		const std::string tmp = path + ".tmp";
		std::FILE* f = std::fopen(tmp.c_str(), "wb");
		bool ok = false;
		if (f)
		{
			const size_t n = std::fwrite(data.data(), 1, data.size(), f);
			const int c = std::fclose(f);
			if (n == data.size() && c == 0)
			{
				std::error_code ec;
				fs::rename(fs::u8path(tmp), fs::u8path(path), ec);
				ok = !ec;
			}
		}
		if (!ok) std::remove(tmp.c_str());
		return ok;
	}
}

// FUN_14009d3c0: the chosen folder when it exists, else auto_backups in the save folder (made here)
std::string backupDirectory()
{
	const std::string chosen = GameManager::getInstance()->get<std::string>("autoBackupDir");
	std::error_code ec;
	if (!chosen.empty() && fs::is_directory(fs::u8path(chosen), ec)) return chosen;
	const std::string dir = ax::FileUtils::getInstance()->getWritablePath() + "auto_backups";
	fs::create_directories(fs::u8path(dir), ec);
	return dir;
}

std::string backupDirectorySlash()
{
	std::string dir = backupDirectory();
	if (!dir.empty() && dir.back() != '/' && dir.back() != '\\') dir += "/";
	return dir;
}

int maxBackupsPerLevel()
{
	const int v = GameManager::getInstance()->getIntGameVariable("0236");
	return v > 0 ? v - 1 : 20;
}

std::vector<BackupFile> listBackups(const std::string& dirSlash, const std::string& prefix)
{
	std::vector<BackupFile> out;
	const bool busy = s_writing;
	std::error_code ec;
	for (fs::directory_iterator it(fs::u8path(dirSlash), ec), end; !ec && it != end; it.increment(ec))
	{
		if (!it->is_regular_file(ec)) continue;
		const std::string file = it->path().filename().u8string();
		if (file.compare(0, prefix.size(), prefix) != 0) continue;
		if (endsWith(file, ".gdlvl.tmp"))
		{
			if (!busy) std::remove((dirSlash + file).c_str());
			continue;
		}
		if (!endsWith(file, ".gdlvl")) continue;
		BackupFile b;
		b.file = file;
		const std::string base = file.substr(0, file.size() - 6);
		bool named = base.size() >= 0x25 && base[16] == '_' && base[base.size() - 0x14] == '_';
		if (named) named = isStamp(base.substr(base.size() - 0x13));
		if (named)
		{
			b.key = base.substr(0, 16);
			b.name = base.substr(0x11, base.size() - 0x14 - 0x11);
			b.stamp = base.substr(base.size() - 0x13);
			b.date = b.stamp;
			b.date[10] = ' ';
			b.date[13] = ':';
			b.date[16] = ':';
		}
		else
			b.name = base;
		b.size = (int)it->file_size(ec);
		out.push_back(std::move(b));
	}
	// FUN_1400d0360: stamp, then the file name, both descending
	std::sort(out.begin(), out.end(), [](const BackupFile& a, const BackupFile& b) {
		if (a.stamp != b.stamp) return a.stamp > b.stamp;
		return a.file > b.file;
	});
	return out;
}

int pruneBackups(const std::string& dirSlash, int limit, const std::string& prefix, bool dryRun)
{
	if (limit < 1) return 0;
	int removed = 0;
	std::map<std::string, int> count;
	for (const BackupFile& b : listBackups(dirSlash, prefix))
	{
		if (b.key.empty()) continue;
		if (++count[b.key] <= limit) continue;
		if (dryRun || removeBackup(dirSlash, b.file)) removed++;
	}
	return removed;
}

std::string fileSizeString(int bytes)
{
	static const char* const kUnit[] = {"B", "KB", "MB"};
	float value = (float)bytes, next = value * 0.0009765625f;
	float rounded = std::roundf(next);
	int unit = 0;
	while (1.f <= rounded && unit < 2)
	{
		rounded = std::roundf(next * 0.0009765625f);
		value = next;
		next *= 0.0009765625f;
		unit++;
	}
	return fmt::sprintf("%0.1f %s", (double)value, kUnit[unit]);
}

std::string backupSummary(const std::vector<BackupFile>& files)
{
	int total = 0;
	for (const BackupFile& b : files) total += b.size;
	return fmt::format("{} backup{}, {}", files.size(), files.size() == 1 ? "" : "s", fileSizeString(total));
}

bool backupWriteRunning() { return s_writing; }

void writeLevelFile(std::string path, std::string data, std::string pruneDir, std::string prunePrefix, int pruneLimit)
{
	s_writing = true;
	auto job = [path = std::move(path), data = std::move(data), pruneDir = std::move(pruneDir), prunePrefix = std::move(prunePrefix), pruneLimit]() {
		std::string out;
		const bool written = GameToolbox::gdCompress(data, out, 1) && writeAtomic(path, out);
		// a backup is copied to the linked folder (web / Android)
		if (written && !pruneDir.empty()) filepicker::linkedFolderWrite(path.substr(path.find_last_of("/\\") + 1), out);
		if (!pruneDir.empty()) pruneBackups(pruneDir, pruneLimit, prunePrefix);
#ifdef __EMSCRIPTEN__
		// persist the browser storage now (shell_opendash.html Module.odSyncfs)
		EM_ASM({ if (Module.odSyncfs) Module.odSyncfs(); else FS.syncfs(false, function() {}); });
#endif
		s_writing = false;
	};
#if defined(__EMSCRIPTEN__)
	job();
#else
	std::thread(std::move(job)).detach();
#endif
}

USING_NS_AX;

// ---- AutoBackupPopup (2.2091 create 0xc9650, init 0xc9910, PagedListPopup base 0xc2dd0 / 0xc3280) ----
namespace
{
	class AutoBackupPopup : public PopupLayer
	{
	public:
		static AutoBackupPopup* create(int folder)
		{
			auto* r = new AutoBackupPopup();
			if (r->init(folder))
			{
				r->autorelease();
				return r;
			}
			delete r;
			return nullptr;
		}

	private:
		bool init(int folder)
		{
			if (!PopupLayer::init()) return false;
			_folder = folder;
			const Size win = Director::getInstance()->getCanvasSize();
			_c = Vec2(win.width * 0.5f, win.height * 0.5f);
			const float w = 400.f, h = 280.f;
			const std::string big = GameToolbox::getTextureString("bigFont.fnt");

			// FUN_1400c2ba0: GJ_square01 400 x 280, the menu at z 10
			auto bg = ui::Scale9Sprite::create(GameToolbox::getTextureString("GJ_square01.png"));
			bg->setContentSize(Size(w, h));
			bg->setPosition(_c);
			_mainLayer->addChild(bg, -2);
			_menu = GDMenu::create();
			_menu->setPosition(Vec2::zero);
			_mainLayer->addChild(_menu, 10);

			// FUN_1400c2dd0: the title, the summary line (hidden behind the header here), close, page arrows off
			auto title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Auto-Backups");
			title->setScale(0.7f);
			title->setAnchorPoint({1.f, 0.5f});
			const float rowY = (h * 0.5f + _c.y) - 35.f;
			title->setPosition({(w * 0.5f + _c.x) - 16.f, rowY});
			_mainLayer->addChild(title);
			auto summary = Label::createWithBMFont(big, " ");
			summary->setScale(0.4f);
			summary->setColor(Color32(0xff, 0xd2, 0x3c));
			summary->setAnchorPoint({1.f, 0.5f});
			const float bottomY = (_c.y - h * 0.5f) + 24.f;
			summary->setPosition({(w * 0.5f + _c.x) - 16.f, bottomY});
			_mainLayer->addChild(summary);
			_summary = summary;

			auto closeSpr = Sprite::createWithSpriteFrameName("GJ_closeBtn_001.png");
			closeSpr->setScale(0.72f);
			auto closeBtn = OnlineUI::item(closeSpr, [this](Node*) { close(); });
			closeBtn->setSizeMult(1.5f);
			_menu->addChild(closeBtn);
			closeBtn->setPosition(OnlineUI::toMenu(_menu, {(_c.x - w * 0.5f) + 4.f, (h * 0.5f + _c.y) - 8.f}));

			// +0x2e0, the base's page label: chatFont 0.4 (150, 150, 150), empty here
			auto pageLabel = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), "");
			pageLabel->setScale(0.4f);
			pageLabel->setColor(Color32(0x96, 0x96, 0x96));
			pageLabel->setPosition({_c.x, (_c.y - h * 0.5f) + 8.f});
			_mainLayer->addChild(pageLabel);

			// FUN_1400c3280(52, 44): the list between 52 under the top and 44 over the bottom, 30 narrower than the box
			const float top = (h * 0.5f + _c.y) - 52.f, bottom = (_c.y - h * 0.5f) + 44.f;
			_listW = w - 30.f;
			_listH = top - bottom;
			_listC = Vec2(_c.x, (top + bottom) * 0.5f);
			auto listBg = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02_small.png"));
			listBg->setColor(Color32(0, 0, 0));
			listBg->setOpacity(0x50);   // (after the colour: setColor clobbers opacity)
			listBg->setContentSize(Size(_listW, _listH));
			listBg->setPosition(_listC);
			_mainLayer->addChild(listBg, -1);
			_list = ScrollableContentLayer::create(Size(_listW, _listH));
			_list->setPosition(_listC - Vec2(_listW * 0.5f, _listH * 0.5f));
			_list->setThumbOffset(Vec2(2.f, 0.f));
			_mainLayer->addChild(_list, 1);

			// the search box
			const float left = (_c.x - w * 0.5f) + 32.f, boxX = left + 90.f;
			auto box = ui::Scale9Sprite::create(GameToolbox::getTextureString("square02b_small.png"));
			box->setContentSize(Size(180.f, 22.f));
			box->setColor(Color32(0x5d, 0x34, 0x1f));
			box->setPosition({boxX, rowY});
			_mainLayer->addChild(box, 1);
			_search = GDTextInput::create(170.f, 22.f, "Search backups...", big);
			_search->setLabelPlaceholderColor(Color32(0x96, 0x96, 0x96));
			_search->setLabelPlaceholderScale(0.45f);
			_search->setMaxLabelScale(0.45f);
			_search->setMaxLabelWidth(160.f);
			_search->setCharLimit(0x3c);
			_search->setPosition({boxX, rowY + 1.f});
			_search->onTextChanged = [this](GDTextInput* in) { textChanged(in->getString()); };
			_mainLayer->addChild(_search, 5);
			auto clearSpr = Sprite::createWithSpriteFrameName("GJ_longBtn07_001.png");
			clearSpr->setScale(0.45f);
			_clear = OnlineUI::item(clearSpr, [this](Node*) { _search->setString(""); textChanged(""); });
			_menu->addChild(_clear);
			_clear->setPosition(OnlineUI::toMenu(_menu, {left + 180.f + 14.f, rowY}));
			_clear->setVisible(false);

			auto optSpr = Sprite::createWithSpriteFrameName("GJ_optionsBtn_001.png");
			optSpr->setScale(0.54f);
			auto options = OnlineUI::item(optSpr, [this](Node*) { showAutoSaveSettings(); });
			_menu->addChild(options);
			options->setPosition(OnlineUI::toMenu(_menu, {(w * 0.5f + _c.x) - 4.f, (h * 0.5f + _c.y) - 8.f}));

			_strip = std::make_unique<GJSelectionStrip>(_menu, _mainLayer, Vec2((_c.x - w * 0.5f) + 26.f, bottomY), 0.715f,
				[this](Node*) { onSelectAll(); });
			_strip->addCountLabel(27.f, 10);
			_strip->addSelectionButton(_strip->addButton("threadBtn_delete_001.png", 53.f, [this](Node*) { onDeleteSelected(); }, 1.2f));

			reload();
			return true;
		}

		// FUN_1400ca880: under two characters is no search
		void textChanged(const std::string& text)
		{
			_clear->setVisible(!text.empty());
			std::string q = text;
			for (char& c : q) c = (char)std::tolower((unsigned char)c);
			if ((int)q.size() < 2) q.clear();
			if (q == _query) return;
			_query = q;
			refresh();
		}

		// FUN_1400ca0c0 + FUN_1400ca220: several levels of one name are told apart by "Rev: n", in the order of their newest
		// backup
		void reload()
		{
			_dir = backupDirectorySlash();
			_all = listBackups(_dir);
			std::map<std::string, std::map<std::string, std::string>> byName;
			for (const BackupFile& b : _all)
				if (!b.key.empty())
				{
					std::string& newest = byName[b.name][b.key];
					if (newest.empty() || newest < b.stamp) newest = b.stamp;
				}
			_rev.clear();
			for (const auto& [name, keys] : byName)
				if (keys.size() > 1)
				{
					std::vector<std::pair<std::string, std::string>> order;
					for (const auto& [key, stamp] : keys) order.emplace_back(stamp, key);
					std::sort(order.begin(), order.end());
					for (size_t i = 0; i < order.size(); i++) _rev[order[i].second] = (int)i + 1;
				}
			refresh();
		}

		// FUN_1400cabe0
		void refresh()
		{
			if (_rows) _rows->removeFromParent();
			if (_empty) _empty->removeFromParent();
			_rows = nullptr;
			_empty = nullptr;
			_togglers.clear();
			_shown.clear();
			for (const BackupFile& b : _all)
			{
				std::string name = b.name;
				for (char& c : name) c = (char)std::tolower((unsigned char)c);
				if (_query.empty() || name.find(_query) != std::string::npos) _shown.push_back(b);
			}
			if (_summary) _summary->setString(backupSummary(_all));
			if (_summary) GameToolbox::limitLabelWidth(_summary, 400.f - 150.f, 0.4f, 0.2f);
			// a selection keeps only what is still listed
			std::set<std::string> kept;
			for (const BackupFile& b : _shown)
				if (_selected.count(b.file)) kept.insert(b.file);
			_selected = std::move(kept);
			_strip->update((int)_selected.size());

			if (_shown.empty())
			{
				_empty = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), _all.empty() ? "No backups yet" : "No matching backups");
				_empty->setScale(0.6f);
				_empty->setColor(Color32(0x96, 0x96, 0x96));   // (+0x300, the base's default)
				_empty->setPosition(_listC);
				_mainLayer->addChild(_empty);
				_list->setContentHeight(0.f);
				return;
			}
			const float rowW = _listW - 10.f - 10.f;
			_rows = Node::create();
			const float total = _shown.size() * 40.f;
			auto menu = GDMenu::create();
			menu->setPosition(Vec2::zero);
			_rows->addChild(menu, 2);
			for (int i = 0; i < (int)_shown.size(); i++)
			{
				const BackupFile& b = _shown[i];
				const float y = total - (i * 40.f + 20.f);
				auto on = Sprite::createWithSpriteFrameName("GJ_checkOn_001.png");
				auto off = Sprite::createWithSpriteFrameName("GJ_checkOff_001.png");
				on->setScale(0.6f);
				off->setScale(0.6f);
				auto toggler = MenuItemToggler::create(off, on, [this, i](MenuItemToggler* t) { onToggle(i, t); });
				toggler->toggle(_selected.count(b.file) != 0);
				toggler->_dontToggle = true;
				toggler->setSizeMult(1.3f);
				toggler->setPosition({17.f, y});
				menu->addChild(toggler);
				_togglers.push_back(toggler);

				auto restoreSpr = ButtonSprite::create("Restore", 50, 0, 0.4f, true, GameToolbox::getTextureString("bigFont.fnt"),
					GameToolbox::getTextureString("GJ_button_01.png"), 22.f);
				auto restore = OnlineUI::item(restoreSpr, [this, i](Node*) { onRestore(i); });
				restore->setPosition({rowW - 25.f, y});
				menu->addChild(restore);

				auto delSpr = Sprite::createWithSpriteFrameName("threadBtn_delete_001.png");
				delSpr->setScale(22.f / delSpr->getContentSize().height);
				const float delW = delSpr->getScale() * delSpr->getContentSize().width;
				float x = (rowW - 50.f) - 10.f - 10.f;
				auto del = OnlineUI::item(delSpr, [this, i](Node*) { onDeleteOne(i); });
				del->setPosition({x - delW * 0.5f, y});
				menu->addChild(del);
				x -= delW;

				auto name = Label::createWithBMFont(GameToolbox::getTextureString("bigFont.fnt"), b.name);
				name->setAnchorPoint({0.f, 0.5f});
				name->setScale(0.45f);
				GameToolbox::limitLabelWidth(name, (x - 34.f) - 10.f, 0.45f, 0.2f);
				name->setPosition({34.f, y + 8.f});
				_rows->addChild(name, 1);

				std::string info = b.date + "   " + fileSizeString(b.size);
				auto rev = _rev.find(b.key);
				if (rev != _rev.end()) info += fmt::format("   Rev: {}", rev->second);
				auto dateLabel = Label::createWithBMFont(GameToolbox::getTextureString("chatFont.fnt"), info);
				dateLabel->setAnchorPoint({0.f, 0.5f});
				dateLabel->setScale(0.5f);
				dateLabel->setOpacity(0xa0);
				GameToolbox::limitLabelWidth(dateLabel, (x - 34.f) - 10.f, 0.5f, 0.2f);
				dateLabel->setPosition({34.f, y - 9.f});
				_rows->addChild(dateLabel, 1);
			}
			_list->ensureOwnedContentNode()->addChild(_rows);
			_list->setContentHeight(total);
		}

		// FUN_1400cc500
		void onToggle(int i, MenuItemToggler* t)
		{
			if (i >= (int)_shown.size()) return;
			const std::string& file = _shown[i].file;
			const bool had = _selected.count(file) != 0;
			if (had) _selected.erase(file);
			else _selected.insert(file);
			t->toggle(!had);
			_strip->update((int)_selected.size());
		}

		// FUN_1400cc5f0
		void onSelectAll()
		{
			if (_shown.empty()) return;
			const bool all = _selected.size() == _shown.size();
			_selected.clear();
			for (size_t i = 0; i < _shown.size(); i++)
			{
				if (!all) _selected.insert(_shown[i].file);
				if (i < _togglers.size()) _togglers[i]->toggle(!all);
			}
			_strip->update((int)_selected.size());
		}

		// FUN_1400cb880: one local level from the file, in the folder of the screen; LevelsImportedNotification closes
		void onRestore(int i)
		{
			if (i >= (int)_shown.size()) return;
			const std::string path = _dir + _shown[i].file;
			if (LocalLevelManager::sharedState()->importLevelFiles({path}, _folder) < 1)
			{
				AlertLayer::create("Error", "Could not read this backup.", "OK", 250.f, nullptr)->show();
				return;
			}
			Director::getInstance()->getEventDispatcher()->dispatchCustomEvent("LevelsImportedNotification");
			close();
		}

		// FUN_1400cbe50 -> FLAlert_Clicked 0xcc350
		void onDeleteOne(int i)
		{
			if (i >= (int)_shown.size()) return;
			const BackupFile b = _shown[i];
			auto alert = AlertLayer::create("Delete Backup", fmt::format("Delete the backup <cy>{}</c> from {}?", b.name, b.date), "Cancel", "Delete", 250.f, nullptr, nullptr);
			alert->setBtn2Callback([this, alert, b](Node*) {
				alert->close();
				removeBackup(_dir, b.file);
				reload();
			});
			alert->show();
		}

		// FUN_1400cc750 -> FLAlert_Clicked tag 3
		void onDeleteSelected()
		{
			if (_selected.empty()) return;
			int bytes = 0;
			for (const BackupFile& b : _shown)
				if (_selected.count(b.file)) bytes += b.size;
			const int n = (int)_selected.size();
			auto alert = AlertLayer::create("Delete Backups",
				fmt::format("Delete <cy>{}</c> selected backup{} ({})?\n<cy>This cannot be undone.</c>", n, n == 1 ? "" : "s", fileSizeString(bytes)),
				"Cancel", "Delete", 380.f, nullptr, nullptr);
			alert->setBtn2Callback([this, alert](Node*) {
				alert->close();
				for (const std::string& file : _selected) removeBackup(_dir, file);
				_selected.clear();
				reload();
			});
			alert->show();
		}

		int _folder = 0;
		Vec2 _c, _listC;
		float _listW = 0.f, _listH = 0.f;
		GDMenu* _menu = nullptr;
		Label* _summary = nullptr;
		Label* _empty = nullptr;
		Node* _rows = nullptr;
		ScrollableContentLayer* _list = nullptr;
		GDTextInput* _search = nullptr;
		MenuItemSpriteExtra* _clear = nullptr;
		std::unique_ptr<GJSelectionStrip> _strip;
		std::vector<MenuItemToggler*> _togglers;
		std::string _dir, _query;
		std::vector<BackupFile> _all, _shown;
		std::set<std::string> _selected;
		std::map<std::string, int> _rev;
	};
}

void showAutoBackupPopup(int folder)
{
	AutoBackupPopup::create(folder)->show();
}
