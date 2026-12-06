// LocalLevelManager's .gdlvl export (2.2091 0x46e780): see LocalLevelExport.h
#include "LocalLevelExport.h"

#include <cctype>
#include <string>

#include "AlertLayer.h"
#include "GJGameLevel.h"
#include "GameToolbox/filepicker.h"
#include "GameToolbox/gdsave.h"
#include "fmt/format.h"

// FUN_14046e340: "level" when empty; \ and the characters of mask 0xd400840400000000 (" * / : < > ?) and | become _; the upper
// case form's trailing spaces are checked against the reserved DOS names (CON PRN AUX NUL COMn LPTn): those get "_" in front
std::string safeLevelFileName(const std::string& name)
{
	std::string s = name.empty() ? "level" : name;
	for (char& ch : s)
	{
		const unsigned char c = (unsigned char)ch;
		if (c == 0x5c || c == 0x7c || (c < 0x40 && ((0xd400840400000000ULL >> c) & 1))) ch = '_';
	}
	std::string up = s;
	for (char& c : up) c = (char)std::toupper((unsigned char)c);
	while (!up.empty() && up.back() == ' ') up.pop_back();
	const bool reserved = up == "CON" || up == "PRN" || up == "AUX" || up == "NUL" ||
		(up.size() == 4 && (up.compare(0, 3, "COM") == 0 || up.compare(0, 3, "LPT") == 0) && std::isdigit((unsigned char)up[3]));
	if (reserved) s.insert(0, "_");
	return s + ".gdlvl";
}

void showNoFileDialog()
{
	AlertLayer::create("Error", "No file dialog was found.\nInstall <cy>zenity</c> or <cy>kdialog</c>.", "OK", 300.f, nullptr)->show();
}

void exportLevels(const std::vector<GJGameLevel*>& levels, std::function<void(int)> done)
{
	// the 88 keys of 0x8fe090 removed from each level's dict
	static const char* const kStrip[] = {"k1", "k5", "k6", "k60", "k15", "k16", "k98", "k99", "k41", "k42", "k47", "k67", "k14", "k65", "k61",
		"k62", "k63", "k9", "k10", "k11", "k22", "k24", "k27", "k75", "k7", "k26", "k25", "k76", "k74", "k77", "k78", "k82", "k84", "k83", "k18",
		"k154", "k36", "k85", "k86", "k87", "k88", "k89", "k19", "k71", "k90", "k20", "k68", "k107", "k115", "k117", "k121", "k119", "k108",
		"k116", "k118", "k122", "k120", "k111", "k123", "k124", "k128", "k130", "k132", "k131", "k129", "k109", "k110", "k133", "k134", "k135",
		"k136", "k137", "k138", "k139", "k142", "k143", "k145", "k146", "k140", "k141", "k151", "k152", "k69", "k93", "k73", "k112", "k126",
		"k127"};
	if (levels.empty())
	{
		done(0);
		return;
	}
	std::vector<filepicker::File> files;
	for (size_t i = 0; i < levels.size(); i++)
	{
		GameToolbox::DSWriter w;
		levels[i]->encodeWithCoder(w);
		for (const char* key : kStrip) w.removeKey(key);
		std::string out;
		if (!GameToolbox::gdCompress(w.saveRootSubDictToString(), out)) continue;
		const std::string name = levels.size() == 1 || !levels[i]->_levelName.empty() ? levels[i]->_levelName : fmt::format("level_{}", i);
		files.push_back({ safeLevelFileName(name), std::move(out) });
	}
	auto finish = [done](int n) {
		if (n == -2) showNoFileDialog();
		done(n);
	};
	if (files.empty()) done(0);
	else if (levels.size() == 1)
	{
		const std::string name = files[0].name;
		filepicker::saveFile("Export Level", "GD Level Files (*.gdlvl)", "gdlvl", name, std::move(files[0].data), finish);
	}
	else
		filepicker::saveFilesToFolder("Select Export Folder", std::move(files), finish);
}
