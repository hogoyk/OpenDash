#pragma once
// File dialogs on every platform: Windows' common dialogs, zenity / kdialog on Linux, the browser's file input,
// downloads and directory picker on the web, the system document picker on Android. Every callback runs on the main
// thread (on Windows before the call returns, the dialogs being modal there).
#include <functional>
#include <string>
#include <vector>

namespace filepicker
{
	enum class Status
	{
		Picked,
		Cancelled,
		Unavailable,   // no dialog on this system (Linux without zenity and kdialog)
	};

	struct File
	{
		std::string name;
		std::string data;
	};

	// Files the player picks, as paths fopen / FileUtils can read. The web and Android give copies: discardPicked
	// removes them once read. exts without the dot; mime is Android's filter ("*/*" when the type has none).
	void openFiles(const std::string& title, const std::string& description, const std::vector<std::string>& exts,
				   const std::string& mime, bool multiple, std::function<void(std::vector<std::string> paths, Status status)> done);
	void discardPicked(const std::vector<std::string>& paths);

	// data saved under a name the player picks (the web without a save dialog: a download). done(1) saved, 0 failed,
	// -1 cancelled, -2 no dialog
	void saveFile(const std::string& title, const std::string& description, const std::string& ext,
				  const std::string& suggestedName, std::string data, std::function<void(int)> done);

	// each file written into a folder the player picks, a name already there getting _2, _3... (Android: the
	// document provider's own numbering; browsers without a directory picker download each file). done(count written),
	// -1 cancelled, -2 no dialog
	void saveFilesToFolder(const std::string& title, std::vector<File> files, std::function<void(int)> done);

	// a folder path (Windows / Linux); "" when cancelled. status Unavailable on the web, Android and Linux without dialogs
	void pickFolder(const std::string& title, std::function<void(std::string path, Status status)> done);
	// the folder in the system file manager (Windows / Linux)
	bool openFolder(const std::string& path);

	// ---- a linked folder (web with a directory picker, Android): files are copied into it as they are written ----
	// reads the web's linked folder back from IndexedDB (and asks for its permission again when the browser forgot it)
	void init();
	bool linkedFolderSupported();
	// done(the folder's name, "" when cancelled or failed)
	void linkFolder(std::function<void(std::string name)> done);
	void unlinkFolder();
	std::string linkedFolderName();
	void linkedFolderWrite(const std::string& name, const std::string& data);
	void linkedFolderRemove(const std::string& name);
	// the linked folder in the system file manager (Android); false when nothing opens it
	bool openLinkedFolder();
}
