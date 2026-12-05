// Start positions (StartPosObject 31), #included at the end of PlayLayer.cpp. GD 2.2091: all go into m_startPosObjects, sorted at
// setup; only an editor level activates the last enabled one; elsewhere via the pause menu / keybinds in practice mode (kA50).

// LevelSettingsObject::objectFromDict (Android 0x7a9fe4): the keys a start position uses
void PlayLayer::parseStartPosKey(GameObject* startPos, std::string_view key, std::string_view value)
{
	if (!startPos->coldc()._startPos) registerStartPos(startPos);
	StartPosSettings& s = *startPos->coldc()._startPos;
	const int i = GameToolbox::stoi(value);
	if (key == "kA2") s.gamemode = i;
	else if (key == "kA3") s.mini = i != 0;
	else if (key == "kA4") s.speed = i;
	else if (key == "kA8") s.dual = i != 0;
	else if (key == "kA63") s.mirror = i != 0;
	else if (key == "kA29") s.rotateGameplay = i != 0;
	else if (key == "kA22") s.platformer = i != 0;
	else if (key == "kA11") s.flipGravity = i != 0;
	else if (key == "kA20") s.reverse = i != 0;
	else if (key == "kA19") s.targetOrder = i;
	else if (key == "kA26") s.targetChannel = i;
	else if (key == "kA35") s.resetCamera = i != 0;
	else if (key == "kA49") s.kA49 = i != 0;
	else if (key == "kA21") s.disabled = i != 0;
	else if (key == "kA50") s.allowInPractice = i != 0;
	else if (key == "kA51") s.dualGroup = i;
	else if (key == "kA54") s.spawnGroup = i;
	else if (key == "kA52") s.yVelocity = GameToolbox::stof(value);
	else if (key == "kA53") s.name = std::string(value);
}

// PlayLayer::addObject (Android 0x6f4170, id 31): m_startPosObjects->addObject
void PlayLayer::registerStartPos(GameObject* startPos)
{
	if (startPos->coldc()._startPos) return;
	_startPosSettings.push_back(std::make_unique<StartPosSettings>());
	startPos->cold()._startPos = _startPosSettings.back().get();
	_startPosObjects.push_back(startPos);
}

// GJBaseGameLayer::findStartPosWinnerInArray (Android 0x99d89c): the highest Target Order (kA19) wins; on a tie the
// furthest right (a reversed one, kA20: the furthest left)
static GameObject* findStartPosWinner(const std::vector<GameObject*>& objects)
{
	GameObject* winner = nullptr;
	int bestOrder = -1;
	float bestX = 0.f;
	for (GameObject* o : objects)
	{
		const float x = o->getPositionX();
		const int order = o->coldc()._startPos->targetOrder;
		const bool reverse = o->coldc()._startPos->reverse;
		bool take;
		if (order > bestOrder) take = true;
		else
		{
			const bool tie = order == bestOrder;
			if (!reverse && tie) take = bestX < x;
			else take = reverse && bestX > x && tie;
		}
		if (take)
		{
			winner = o;
			bestOrder = order;
			bestX = x;
		}
	}
	return winner;
}

// GJBaseGameLayer::sortStartPosObjects (Android 0x99da10): the repeated winner taken out, added back to front
void PlayLayer::sortStartPosObjects()
{
	if (_startPosObjects.size() < 2) return;
	std::vector<GameObject*> rest = _startPosObjects, ranked;
	while (GameObject* w = findStartPosWinner(rest))
	{
		ranked.push_back(w);
		rest.erase(std::find(rest.begin(), rest.end(), w));
	}
	_startPosObjects.assign(ranked.rbegin(), ranked.rend());
}

// PlayLayer::updateTestModeLabel (Android 0x6ffd94): init only creates the label for an editor level (not with gv 0174)
void PlayLayer::updateTestModeLabel()
{
	if (!_testModeLabel) return;
	const bool show = _usedIgnoreDamage || _speedChanged || _activeStartPos != nullptr || _editorTimeSpeed != 1.f;
	_testModeLabel->setVisible(show);
	std::string text;
	if (_ignoreDamageOn) text = "Ignore Damage";
	else if (_usedIgnoreDamage) text = "Used Ignore Damage";
	else if (_activeStartPos) text = "Testmode";
	// PC 0x505ed0: the time speed (+0x3560) on its own line, or "Used Speed Change" once it is back at 1
	if (_editorTimeSpeed != 1.f || _speedChanged)
	{
		if (!text.empty()) text += "\n";
		text += (_speedChanged && _editorTimeSpeed == 1.f) ? std::string("Used Speed Change")
														   : fmt::format("Speed: {:.1f}x", _editorTimeSpeed);
	}
	_testModeLabel->setString(text);
}

// PlayLayer::switchToStartPosObject (Android 0x710fa4): the same one resets the level; another becomes active and the
// level restarts from it; then startMusic
void PlayLayer::switchToStartPosObject(GameObject* startPos)
{
	if (_activeStartPos == startPos)
		resetLevel();
	else
	{
		_activeStartPos = startPos;
		_isTestMode = startPos != nullptr;   // (m_isTestMode: the saves are gated on it)
		resetLevelFromStart();
		updateTestModeLabel();
	}
}
