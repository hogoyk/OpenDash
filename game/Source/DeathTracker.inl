// GD 2.2091 Death Tracker + death markers, the PlayLayer half (included by PlayLayer.cpp; Android 2.2091 build).
// The level data half is DeathTracker.cpp. GD's uploadDeathData is not ported.

namespace
{
// tryShowDeathMarkers' tables (UNK_0129c3c0..0129c4a0), indexed by the marker frequency (gv 0205: unset -> 2, else
// min(v - 1, 5))
constexpr float kDtMinPctFactor[6] = {0.f, 1.f, 0.75f, 0.5f, 0.f, 0.f};
constexpr float kDtDecay[6] = {1.f, 0.95f, 0.92f, 0.88f, 0.84f, 1.f};
constexpr int kDtCountNear[6] = {0, 6, 4, 3, 2, 0};
constexpr float kDtGlobalFactor[6] = {0.f, 0.6f, 0.45f, 0.3f, 0.2f, 0.f};
constexpr int kDtPlatRadius[6] = {0, 150, 100, 75, 50, 0};
constexpr int kDtPlatSeconds[6] = {0, 900, 600, 300, 180, 0};
constexpr int kDtPctAdd[6] = {1, 5, 3, 2, 1, 1};
constexpr int kDtCooldown[6] = {0, 60, 30, 0, 0, 0};

int dtNow() { return (int)std::time(nullptr); }
}

// PlayLayer::dtCommitPlaytime (0xc3638c): the attempt's whole seconds since the last commit join the level's playtime
// (not in practice); the session's last activity is now
void PlayLayer::dtCommitPlaytime()
{
	if (!_level || _replay.active) return;
	if (!tracksPercent() || _usedIgnoreDamage || dtSpeedChanged() || isEditor()) return;
	auto& d = _level->_deathData;
	if (!_isPracticeMode) DeathTracker::addPlaytime(_level, (int)std::lround(_attemptTime - _dtLastCommit));
	_dtLastCommit = _attemptTime;
	d.sessionLast = dtNow();
	if (d.sessionStart == 0) d.sessionStart = d.sessionLast;
}

// PlayLayer::dtLoadCells (0xc36438): the level's saved marker cells (k140) into the live vector
void PlayLayer::dtLoadCells()
{
	_dtCells.clear();
	_dtCellsDirty = false;
	if (_level) DeathTracker::scoreStringToVector(_level->_deathData.markerCells, _dtCells);
}

// PlayLayer::dtFlushCells (0xc3647c)
void PlayLayer::dtFlushCells()
{
	if (!_dtCellsDirty || !_level) return;
	DeathTracker::setCells(_level, _dtCells);
	_dtCellsDirty = false;
}

// PlayLayer::dtCellKnown (0xc364b4): the cell (clamped 0..0xffff) already has a marker
bool PlayLayer::dtCellKnown(int x, int y) const
{
	x = std::clamp(x, 0, 0xffff);
	y = std::clamp(y, 0, 0xffff);
	for (size_t i = 0; i + 4 <= _dtCells.size(); i += 4)
		if (_dtCells[i] == x && _dtCells[i + 1] == y) return true;
	return false;
}

// PlayLayer::dtMarkerVisibleRect (0xc36534): the camera (m_cameraPosition, m_cameraWidth / m_cameraHeight) grown by 20
ax::Rect PlayLayer::dtMarkerVisibleRect() const
{
	const float zoom = _cf[82] > 0.f ? _cf[82] : 1.f;
	const Size win = Director::getInstance()->getVisibleSize();
	return Rect(m_obCamPos.x - 20.f, m_obCamPos.y - 20.f, win.width / zoom + 40.f, win.height / zoom + 40.f);
}

// PlayLayer::dtDeathIsBarren (0xc36588): no marker on screen to show - no global record in view, and no local cell in
// view other than the death's own cell unless that one already holds 3+ deaths
bool PlayLayer::dtDeathIsBarren(int x, int y, bool local, bool global) const
{
	const Rect r = dtMarkerVisibleRect();
	auto inView = [&](int cx, int cy) {
		const float px = (float)(cx * 10) + 5.f;
		if (r.getMinX() > px || px > r.getMaxX()) return false;
		const float py = (float)(cy * 10) + 5.f;
		return r.getMinY() <= py && py <= r.getMaxY();
	};
	if (global)
		for (size_t i = 0; i + 9 <= _dtGlobalCells.size(); i += 9)
			if (inView(_dtGlobalCells[i], _dtGlobalCells[i + 1])) return false;
	if (local)
		for (size_t i = 0; i + 4 <= _dtCells.size(); i += 4)
		{
			if (_dtCells[i] == x && _dtCells[i + 1] == y)
			{
				if (_dtCells[i + 2] > 2) return false;
			}
			else if (inView(_dtCells[i], _dtCells[i + 1]))
				return false;
		}
	return true;
}

// GJBaseGameLayer::syncDeathMarkerFlip (0x9a420c): the labels follow the mirror (m_cameraFlip == -1)
void PlayLayer::syncDeathMarkerFlip()
{
	const bool flipped = _flipDir == -1.f;
	if (_localMarkers) _localMarkers->setFlipped(flipped);
	if (_globalMarkers) _globalMarkers->setFlipped(flipped);
}

// PlayLayer::dtUpdateLiveMarkers (0xc367a8, from updateVisibility): live markers mount the sections in view
void PlayLayer::dtUpdateLiveMarkers()
{
	if (!_dtLiveMarkers || (!_localMarkers && !_globalMarkers)) return;
	syncDeathMarkerFlip();
	const Rect r = dtMarkerVisibleRect();
	if (_globalMarkers) _globalMarkers->updateVisibility(r);
	if (_localMarkers) _localMarkers->updateVisibility(r);
}

// PlayLayer::dtBumpCell (0xc3684c): the cell's count + 1, or a new "x, y, 1, pct" cell (at most 8000 cells)
bool PlayLayer::dtBumpCell(int x, int y, int pct)
{
	x = std::clamp(x, 0, 0xffff);
	y = std::clamp(y, 0, 0xffff);
	pct = std::clamp(pct, 0, 100);
	for (size_t i = 0; i + 4 <= _dtCells.size(); i += 4)
		if (_dtCells[i] == x && _dtCells[i + 1] == y)
		{
			_dtCellsDirty = true;
			_dtCells[i + 2]++;
			return true;
		}
	if ((int)(_dtCells.size() >> 2) >= 8000) return false;
	_dtCells.insert(_dtCells.end(), {x, y, 1, pct});
	_dtCellsDirty = true;
	return true;
}

// PlayLayer::dtLocalCellTriples (0xc36b10): the cells as "x, y, count" for the local marker layer
void PlayLayer::dtLocalCellTriples(std::vector<int>& out) const
{
	out.reserve((_dtCells.size() >> 2) * 3);
	for (size_t i = 0; i + 4 <= _dtCells.size(); i += 4)
		out.insert(out.end(), {_dtCells[i], _dtCells[i + 1], _dtCells[i + 2]});
}

void PlayLayer::dtRemoveMarkerLayers()
{
	if (_globalMarkers)
	{
		_globalMarkers->removeFromParent();
		_globalMarkers = nullptr;
	}
	if (_localMarkers)
	{
		_localMarkers->removeFromParent();
		_localMarkers = nullptr;
	}
}

// GJBaseGameLayer::addDeathMarkerLayer (0x9a3f2c): label container (tag -9999, z 1401), then the global layer (z 1399, white, stride 9)
// or the local one (z 1400, stride 3, tinted with the player's colour 1 with gv 0204 else colour 2)
DeathMarkerLayer* PlayLayer::addDeathMarkerLayer(bool global, const std::vector<int>& cells, bool animate,
												 const Rect& rect, int deathX, int deathY, float durMin, float durMax,
												 float window, int sound)
{
	if (!_objectLayer || cells.empty()) return nullptr;
	if (!_markerContainer)
	{
		_markerContainer = Node::create();
		_markerContainer->setTag(-9999);
		_objectLayer->addChild(_markerContainer, BaseGameLayer::packGdZ(1401, 0, 0));
	}
	const bool flipped = _flipDir == -1.f;
	DeathMarkerLayer* l;
	if (global)
		l = DeathMarkerLayer::create(cells, Color32(255, 255, 255), true, animate, rect, deathX, deathY, durMin, durMax, window,
									 sound, 9, _markerContainer, _dtGlobalMore, flipped);
	else
	{
		auto* gm = GameManager::getInstance();
		const Color32 c = GameToolbox::colorForIdx(gm->getGameVariable("0204") ? gm->_playerColor : gm->_playerColor2);
		l = DeathMarkerLayer::create(cells, c, false, animate, rect, deathX, deathY, durMin, durMax, window, sound, 3,
									 _markerContainer, _dtGlobalMore, flipped);
	}
	if (!l) return nullptr;
	l->setTag(-9999);
	_objectLayer->addChild(l, BaseGameLayer::packGdZ(global ? 1399 : 1400, 0, 0));
	return l;
}

// PlayLayer::dtRebuildLiveMarkers (0xc36d00): live mode shows every marker, unanimated, all the time
void PlayLayer::dtRebuildLiveMarkers()
{
	dtRemoveMarkerLayers();
	auto* gm = GameManager::getInstance();
	if (!_dtLiveMarkers || gm->getGameVariable("0207")) return;
	const bool local = gm->getGameVariable("0200");
	const bool global = gm->getGameVariable("0202");
	if (!local && !global) return;
	const Rect r = dtMarkerVisibleRect();
	std::vector<int> triples;
	if (local) dtLocalCellTriples(triples);
	if (global) _globalMarkers = addDeathMarkerLayer(true, _dtGlobalCells, false, r, INT_MIN, INT_MIN, 0.f, 0.f, 0.f, 0);
	if (local) _localMarkers = addDeathMarkerLayer(false, triples, false, r, INT_MIN, INT_MIN, 0.f, 0.f, 0.f, 0);
	if (gm->getGameVariable("0208"))
	{
		if (_globalMarkers) _globalMarkers->setLabelsVisible(false);
		if (_localMarkers) _localMarkers->setLabelsVisible(false);
	}
}

// PlayLayer::dtLiveMarkersChanged (0xc36f5c): live markers with gv 0216 in practice mode or an editor level
void PlayLayer::dtLiveMarkersChanged()
{
	const bool live = GameManager::getInstance()->getGameVariable("0216") && !isEditor() && (_isPracticeMode || isEditorLevel());
	if (!live)
	{
		const bool was = _dtLiveMarkers;
		_dtLiveMarkers = false;
		if (!was) return;
	}
	else
		_dtLiveMarkers = true;
	dtRebuildLiveMarkers();
}

// PlayLayer::setupHasCompleted (0x707868, after processStartPosObjects): the server's death data (the cached download,
// else the copy saved with the level) and the level's own cells
void PlayLayer::dtSetupLevel()
{
	if (!_level) return;
	std::string blob = GameLevelManager::getInstance()->getDeathDisplayData(_level->_levelID);
	if (blob.empty()) blob = _level->_deathData.globalBlob;
	_dtGlobalMore = DeathTracker::parseGlobalBlob(blob, _dtGlobalCells);
	_dtGlobalMax = 0;
	for (size_t i = 2; i < _dtGlobalCells.size(); i += 9)
		if (_dtGlobalMax < _dtGlobalCells[i]) _dtGlobalMax = _dtGlobalCells[i];
	dtLoadCells();
	dtLiveMarkersChanged();
}

// destroyPlayer (0x6ff190, :107-168): the death's record. A death in a cell that already has a marker counts only when a button was
// held through the respawn (+0x7b0) or it is a new cell. Returns whether the markers may show (bVar2).
bool PlayLayer::dtRecordDeath(PlayerObject* player, int pct)
{
	bool skip = false;
	if (!_dtHeldAtReset)
	{
		if (!_isPracticeMode)
		{
			skip = true;
			int x, y;
			DeathTracker::cellForPosition(player->getPosition(), x, y);
			if (!dtCellKnown(x, y) && (_dtLastDeathX != x || _dtLastDeathY != y))
			{
				_dtLastDeathX = x;
				_dtLastDeathY = y;
				skip = false;
			}
		}
	}
	else
	{
		_dtLastDeathX = INT_MIN;
		_dtLastDeathY = INT_MIN;
	}
	if (tracksPercent())
	{
		if (_usedIgnoreDamage || dtSpeedChanged()) return false;
		if (isEditor()) return dtBumpAndShow(player, pct, skip);
		if (!_isPracticeMode && !skip && _commandIndex >= 30)
		{
			DeathTracker::recordDeath(_level, _dtStartPct, pct, _activeStartPos != nullptr);
			if (!_activeStartPos && _dtSessionBest < pct) _dtSessionBest = pct;
		}
		_level->_deathData.version = 2;
		dtCommitPlaytime();
	}
	if (_usedIgnoreDamage || dtSpeedChanged()) return false;
	return dtBumpAndShow(player, pct, skip);
}

// destroyPlayer (:LAB_007ff378): not in the editor or practice, not from a start position, and 30+ commands into the
// attempt - the marker cell counts the death and the markers may show
bool PlayLayer::dtBumpAndShow(PlayerObject* player, int pct, bool skip)
{
	if (isEditor() || _isPracticeMode || _activeStartPos || _commandIndex < 30) return false;
	if (!skip)
	{
		int x, y;
		DeathTracker::cellForPosition(player->getPosition(), x, y);
		dtBumpCell(x, y, pct);
		_level->_deathData.version = 2;
		_level->_deathData.dirty = true;
	}
	return true;
}

// PlayLayer::tryShowDeathMarkers (0xc36fe4): whether this death shows the markers (beats the threshold %, frequency 5, or deaths pile
// up: countNear within 8 cells / global hot spot), and the extra respawn time; a cooldown applies at frequency 1-2.
float PlayLayer::tryShowDeathMarkers(const Vec2& pos, int pct, bool newBest)
{
	int cx, cy;
	DeathTracker::cellForPosition(pos, cx, cy);
	auto* gm = GameManager::getInstance();
	const int fv = gm->getIntGameVariable("0205");
	const int freq = fv < 1 ? 2 : std::min(fv - 1, 5);
	if (gm->getGameVariable("0207")) return 0.f;
	const bool local = gm->getGameVariable("0200");
	bool showGlobal;
	if (!gm->getGameVariable("0202"))
	{
		if (_dtLiveMarkers)
		{
			if (local) dtRebuildLiveMarkers();
			return 0.f;
		}
		if (freq == 0 || !local) return 0.f;
		showGlobal = false;
	}
	else
	{
		if (_dtLiveMarkers)
		{
			dtRebuildLiveMarkers();
			return 0.f;
		}
		if (freq == 0) return 0.f;
		showGlobal = true;
	}

	const float minPct = kDtMinPctFactor[freq] * (float)_level->getNormalPercent();
	const float decay = kDtDecay[freq];
	const float thr = std::max(_dtMarkerMinPct, minPct);
	const bool plat = isPlatformer();
	const bool notPlat = !plat;
	const bool above = thr <= (float)pct;
	_dtRecentDeaths.push_back(cx);
	_dtRecentDeaths.push_back(cy);
	const int need = kDtCountNear[freq];
	const int near_ = DeathTracker::countDeathsNear(_dtRecentDeaths, cx, cy, 8);
	bool hot = false;
	const float gf = kDtGlobalFactor[freq];
	if (showGlobal && gf > 0.f && _dtGlobalMax > 0)
	{
		float sum = 0.f;
		int maxC = 0;
		DeathTracker::accumulateDeathsInRadius(_dtGlobalCells, cx, cy, 8, sum, maxC);
		if (maxC > 4) hot = (float)_dtGlobalMax * gf <= (float)maxC;
		hot = hot && DeathTracker::countDeathsNear(_dtShownHot, cx, cy, 8) < 1;
	}
	const int now = dtNow();

	// the decision: 0 = no show (the threshold may decay), 1 = show
	auto decayThreshold = [&]() { _dtMarkerMinPct = std::max(thr * decay, minPct); };
	bool show = false;
	bool forced = false;   // LAB_00d376a8: the threshold / frequency / platformer path that ignores the barren check at 5
	bool barrenCheck = false;
	if (!plat || kDtPlatRadius[freq] < 1)
	{
		if ((notPlat && above) || freq > 4) forced = true;
		else if (hot || (need <= near_ && need > 0)) barrenCheck = true;
		else
		{
			if (!plat && !above) decayThreshold();
			return 0.f;
		}
	}
	else
	{
		const int r = kDtPlatRadius[freq];
		bool recent = false;
		for (size_t i = 0; i + 3 <= _dtPlatRecent.size(); i += 3)
		{
			const int dx = _dtPlatRecent[i] - cx, dy = _dtPlatRecent[i + 1] - cy;
			if (dy * dy + dx * dx <= r * r && now - _dtPlatRecent[i + 2] < kDtPlatSeconds[freq])
			{
				recent = true;
				break;
			}
		}
		if (recent)
		{
			// LAB_00d37368 with a platformer level: only the threshold / frequency 5 / pile-up paths remain
			if ((notPlat && above) || freq > 4) forced = true;
			else if (hot || (need <= near_ && need > 0)) barrenCheck = true;
			else return 0.f;
		}
		else
			forced = true;
	}
	if (barrenCheck || (forced && freq != 5))
	{
		if (dtDeathIsBarren(cx, cy, local, showGlobal))
		{
			if (!plat && !above) decayThreshold();
			return 0.f;
		}
	}
	const int cooldown = kDtCooldown[freq];
	if (cooldown < 1 || newBest || cooldown <= now - _dtLastMarkerTime)
	{
		if (!plat)
		{
			if (!above) decayThreshold();
			else _dtMarkerMinPct = (float)(pct + kDtPctAdd[freq]);
		}
		show = true;
	}
	else
	{
		if (!plat && !above) decayThreshold();
		return 0.f;
	}
	if (!show) return 0.f;

	_dtLastMarkerTime = now;
	DeathTracker::clearDeathsNear(_dtRecentDeaths, cx, cy, 8);
	if (hot) _dtShownHot.insert(_dtShownHot.end(), {cx, cy});
	if (plat) _dtPlatRecent.insert(_dtPlatRecent.end(), {cx, cy, now});
	std::vector<int> triples;
	if (local) dtLocalCellTriples(triples);
	dtRemoveMarkerLayers();
	const Rect r = dtMarkerVisibleRect();
	const bool animate = !gm->getGameVariable("0201");
	const float ts = DeathMarkerLayer::timescale();
	// (the marker sound actions: EditorSFXManager has none bound in OpenDash - 0)
	if (showGlobal) _globalMarkers = addDeathMarkerLayer(true, _dtGlobalCells, animate, r, cx, cy, ts * 0.5f, ts * 1.5f, ts, 0);
	if (local) _localMarkers = addDeathMarkerLayer(false, triples, animate, r, cx, cy, ts * 0.5f, ts * 1.5f, ts, 0);

	// the respawn waits for the longer reveal, plus the selected global badge's read time, plus one timescale
	const bool labelsHidden = gm->getGameVariable("0208");
	if (labelsHidden)
	{
		if (_globalMarkers) _globalMarkers->setLabelsVisible(false);
		if (_localMarkers) _localMarkers->setLabelsVisible(false);
	}
	const float g = _globalMarkers ? _globalMarkers->duration() : 0.f;
	const float l = _localMarkers ? _localMarkers->duration() : 0.f;
	float delay = std::max(g, l);
	if (_globalMarkers && _globalMarkers->selected() >= 0 && !labelsHidden)
	{
		delay += ts * 0.5f;
		const auto* s = _globalMarkers->selectedCell();
		if (s->stars > 0 || s->skull > 1 || s->wall > 1) delay += 0.2f * ts;
	}
	return delay + ts;
}

// PlayLayer::resetLevel (0x711020). start: shown markers go (live ones rebuilt), ignore-damage latch taken outside a plain practice /
// platformer respawn. end (after updateCamera): attempt clock restarts, session rolls once per PlayLayer (gv 0198 minutes, default 1800 s)
void PlayLayer::dtResetLevel(bool start)
{
	if (start)
	{
		if (!_dtLiveMarkers) dtRemoveMarkerLayers();
		else if (!_localMarkers && !_globalMarkers) dtRebuildLiveMarkers();
		if (_resetFromStart || (!isPlatformer() && !_isPracticeMode))
		{
			if (!_usedIgnoreDamage) _usedIgnoreDamage = _ignoreDamageOn;
			else if (!_ignoreDamageOn)
			{
				_usedIgnoreDamage = false;
				toggleIgnoreDamage(false);
			}
			_speedChanged = _editorTimeSpeed != 1.f;   // PC resetLevel: +0x39fa = (+0x3560 != 1)
			updateTestModeLabel();
		}
		_attemptTime = 0.0;    // :1154-1155
		_dtLastCommit = 0.0;
		return;
	}
	if (_level && !_dtSessionRolled && tracksPercent() && !_replay.active)
	{
		_dtSessionRolled = true;
		const int v = GameManager::getInstance()->getIntGameVariable("0198");
		DeathTracker::rollSession(_level, dtNow(), v < 1 ? 1800 : v * 60);
		_dtSessionBest = DeathTracker::getSessionBest(_level);
	}
	if (_level) _dtStartPct = (int)std::floor(getCurrentPercent());   // getCurrentPercentInt
	_dtHeldAtReset = _buttonHeld || _player1->_holdingLeft || _player1->_holdingRight ||
					 (_player2 && (_player2->_holdingLeft || _player2->_holdingRight));
}
