#pragma once
#include <vector>

#include "GJKeybindManager.h"
#include "LevelControlConfig.h"

// The bind table a keybind editor edits (GD's KeybindSource: the global GJKeybindManager, or one level set); the Keybinds page and
// the level's Custom Keyboard / Controller editor share the same rows and Set / Remove.
class BindSource
{
public:
	virtual ~BindSource() = default;
	virtual std::vector<int> keysForAction(int action) const = 0;
	virtual std::vector<int> actionsForKey(int key) const = 0;
	// the picked key replaces the original one (0 = a new bind), GD KeybindCapturePopup Set
	virtual void setBind(int action, int key, int replacedKey) = 0;
	// GD KeybindCapturePopup Remove
	virtual void removeBind(int action, int key) = 0;
};

// the global table (GJKeybindManager): the Keybinds page's behaviour
class GlobalBindSource : public BindSource
{
public:
	std::vector<int> keysForAction(int action) const override { return GJKeybindManager::sharedState()->keysForAction(action); }
	std::vector<int> actionsForKey(int key) const override { return GJKeybindManager::sharedState()->actionsForKey(key); }
	void setBind(int action, int key, int replacedKey) override
	{
		if (replacedKey) GJKeybindManager::sharedState()->removeKeyPair(action, replacedKey);
		GJKeybindManager::sharedState()->addKeyPair(action, key);
	}
	void removeBind(int action, int key) override { GJKeybindManager::sharedState()->removeKeyPair(action, key); }
};

// one level set (LevelControlConfig keyboard or controller): both directions kept, edits mark the set changed (its
// KeybindSet flag, GD +0x20 / +0x40) so the editor keeps them on close
class LevelBindSource : public BindSource
{
public:
	explicit LevelBindSource(LevelKeybindSet* set) : _set(set) {}

	std::vector<int> keysForAction(int action) const override
	{
		std::vector<int> keys;
		auto it = _set->chordsByAction.find(action);
		if (it != _set->chordsByAction.end())
			keys.assign(it->second.begin(), it->second.end());
		return keys;
	}
	std::vector<int> actionsForKey(int key) const override
	{
		std::vector<int> actions;
		auto it = _set->actionsByChord.find(key);
		if (it != _set->actionsByChord.end())
			actions.assign(it->second.begin(), it->second.end());
		return actions;
	}
	void setBind(int action, int key, int replacedKey) override
	{
		if (replacedKey) removeBind(action, replacedKey);
		_set->bindChord(key, action);
		_set->flag = true;
	}
	void removeBind(int action, int key) override
	{
		auto ca = _set->chordsByAction.find(action);
		if (ca != _set->chordsByAction.end())
		{
			ca->second.erase(key);
			if (ca->second.empty()) _set->chordsByAction.erase(ca);
		}
		auto ac = _set->actionsByChord.find(key);
		if (ac != _set->actionsByChord.end())
		{
			ac->second.erase(action);
			if (ac->second.empty()) _set->actionsByChord.erase(ac);
		}
		_set->flag = true;
	}

private:
	LevelKeybindSet* _set;
};
