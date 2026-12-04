#pragma once
// The editor's auto-save and auto-backup files (2.2091): a backup is <key>_<name>_<YYYY-mm-dd_HH-MM-SS>.gdlvl in the backup
// directory, an auto-save autosave_<key>.gdlvl in the save folder. OpenDash's own folder unless the user picks another.
#include <string>
#include <vector>

// one record of 0xa8
struct BackupFile
{
	std::string file;    // +0x00
	std::string key;     // +0x20 the level's k126, empty for a file not named as a backup
	std::string name;    // +0x40
	std::string date;    // +0x60 "YYYY-mm-dd HH:MM:SS"
	std::string stamp;   // +0x80
	int size = 0;        // +0xa0
};

std::string backupDirectorySlash();                               // FUN_1400ccb10
int maxBackupsPerLevel();                                         // FUN_14009d120: gv 0236 - 1, 0 unset = 20
// FUN_1400ccdf0: the files with this prefix, newest first. .gdlvl.tmp leftovers go unless a write is running
std::vector<BackupFile> listBackups(const std::string& dirSlash, const std::string& prefix = "");
// FUN_1400cd7d0: past the newest `limit` of each level; count only with dryRun
int pruneBackups(const std::string& dirSlash, int limit, const std::string& prefix = "", bool dryRun = false);
std::string backupSummary(const std::vector<BackupFile>& files);  // FUN_1400ccb90
std::string fileSizeString(int bytes);                            // FUN_140481930

// LocalLevelManager +0x2a1: a save thread runs
bool backupWriteRunning();
// 0x409b40 / 0x4176f0: gzip level 1 (ZipUtils::compressString), .tmp + rename, then the prune for a backup; on a thread
void writeLevelFile(std::string path, std::string data, std::string pruneDir, std::string prunePrefix, int pruneLimit);

// AutoBackupPopup::create 0xc9650: the auto-backups of the created levels, opened from My Levels
void showAutoBackupPopup(int folder);
