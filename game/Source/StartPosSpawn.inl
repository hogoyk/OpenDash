// The start-position spawn (#included by PlayLayer.cpp after StartPos.inl), from GD 2.2091 Android: the speed-object
// timeline (posForTime / timeForPos), the trigger fast-forward (loadUpToPosition) and the start position's level start.

namespace
{
// GameObject::isSpeedObject (Android 0x772a18)
bool isSpeedObjectId(int id)
{
	switch (id)
	{
	case 200: case 201: case 202: case 203: case 1334: case 1917: case 1934: case 1935: case 2900: case 2902: case 3022:
	case 3027:
		return true;
	default:
		return false;
	}
}

// LevelTools::valueForSpeedMod (Android 0x72c004): the x speed of a speed mod (1 slow, 2 fast, 3 faster, 4 fastest)
float valueForSpeedMod(int mod)
{
	static const float kTable[4] = {251.16008f, 387.42014f, 468.00015f, 576.00018f};   // DAT_01222f70
	return (unsigned)(mod - 1) < 4u ? kTable[mod - 1] : 311.58011f;
}

// EffectGameObject::updateSpeedModType (Android 0x8774c4); key 117 turns any of them into a reverse (-1)
short speedModType(int id, bool k117)
{
	short t;
	switch (id)
	{
	case 200: t = 1; break;
	case 202: t = 2; break;
	case 203: t = 3; break;
	case 1334: t = 4; break;
	case 1917: return -1;
	case 1934: t = -3; break;
	case 1935: t = -2; break;
	case 2900: t = -4; break;
	case 2902: case 3022: case 3027: t = -5; break;
	default: t = 0; break;
	}
	return k117 ? -1 : t;
}
}

// keys PlayLayer::addObject / sortSpeedObjects read from a speed object (customObjectSetup: 11 +0x5c0 touch triggered, 13 +0x6e8
// "checked", 115 / 170 channel order / channel, 117 +0x6f4, 369 +0x5c2, 120 warp; rotate keys 166 / 167 / 171-173: getSaveString 0x9b3f5c)
void PlayLayer::captureSpeedKey(GameObject* o, int key, std::string_view value)
{
	SpeedKeys& k = _speedKeys[o];
	switch (key)
	{
	case 11: k.touch = GameToolbox::stoi(value) != 0; break;
	case 13: k.checked = GameToolbox::stoi(value) != 0; break;
	case 115: k.order = GameToolbox::stoi(value); break;
	case 117: k.k117 = GameToolbox::stoi(value) != 0; break;
	case 120: k.warp = GameToolbox::stof(value); break;
	case 166: k.moveDir = GameToolbox::stoi(value); break;
	case 167: k.groundDir = GameToolbox::stoi(value); break;
	case 170: k.channel = GameToolbox::stoi(value); break;
	case 171: k.changeChannel = GameToolbox::stoi(value) != 0; break;
	case 172: k.noRotate = GameToolbox::stoi(value) != 0; break;
	case 173: k.targetChannel = GameToolbox::stoi(value); break;
	case 369: k.k369 = GameToolbox::stoi(value) != 0; break;
	default: break;
	}
}

// PlayLayer::addObject (0x6f4170) + LevelTools::sortSpeedObjects (0x72cc30): checked speed objects ordered like sortChannelOrderObjects,
// then touch-activated ones moved to the leading edge of their rect. Teleport destination: first object of its target group (GD: randomObject).
void PlayLayer::buildSpeedObjects()
{
	_speedObjects.clear();
	for (GameObject* o : _pObjects)
	{
		if (!o || !isSpeedObjectId(o->getID())) continue;
		auto it = _speedKeys.find(o);
		const SpeedKeys k = it != _speedKeys.end() ? it->second : SpeedKeys{};
		if (!k.checked) continue;
		SpeedObj s;
		s.obj = o;
		s.type = speedModType(o->getID(), k.k117);
		s.pos = o->getStartPosition();
		s.warp = k.warp;
		s.order = k.order;
		s.channel = k.channel;
		s.moveDir = k.moveDir;
		s.groundDir = k.groundDir;
		s.targetChannel = k.targetChannel;
		s.noRotate = k.noRotate;
		s.changeChannel = k.changeChannel;
		s.touch = k.touch;
		s.k369 = k.k369;
		s.ignoreX = o->coldc()._tpIgnoreX;
		s.ignoreY = o->coldc()._tpIgnoreY;
		s.uid = o->_uniqueID;
		if (s.type == -5)
		{
			s.target = s.pos;
			auto g = _groups.find(o->coldc()._teleportTargetGroup);
			if (g != _groups.end() && !g->second._objects.empty() && g->second._objects.front())
				s.target = g->second._objects.front()->getStartPosition();
		}
		_speedObjects.push_back(s);
	}
	_speedKeys.clear();
	auto sortChannelOrder = [&]() {
		std::stable_sort(_speedObjects.begin(), _speedObjects.end(), [](const SpeedObj& a, const SpeedObj& b) {
			const int ak = (int)((float)a.order + a.pos.x), bk = (int)((float)b.order + b.pos.x);
			if (ak != bk) return ak < bk;
			return a.uid < b.uid;
		});
	};
	sortChannelOrder();
	bool vertical = false, reversed = false;
	for (SpeedObj& s : _speedObjects)
	{
		bool snap;
		switch (s.obj->getID())
		{
		case 36: case 84: case 141: case 1022: case 1330: case 1333: case 1594: case 1704: case 1751: case 3027:
			snap = false;
			break;
		case 200: case 201: case 202: case 203: case 1334: case 2902:
			snap = true;
			break;
		default:
			snap = s.touch;
			break;
		}
		if (snap && !s.k369)
		{
			const Rect r = s.obj->gdObjectRect();
			Vec2 p(r.origin.x + r.size.width * 0.5f, r.origin.y + r.size.height * 0.5f);
			if (!vertical && !reversed) p.x = (p.x - r.size.width * 0.5f) - 15.f;
			else if (!vertical && reversed) p.x = p.x + r.size.width * 0.5f + 15.f;
			else if (vertical && reversed) p.y = (p.y - r.size.height * 0.5f) - 15.f;
			else p.y = p.y + r.size.height * 0.5f + 15.f;
			s.pos = p;
		}
		if (s.type == -4)
		{
			if (!s.noRotate)
			{
				vertical = (unsigned)(s.moveDir - 3) < 2u;
				reversed = (s.groundDir & ~2) == 1;
			}
		}
		else if (s.type == -1)
			reversed = !reversed;
	}
	sortChannelOrder();
}

// LevelTools::posForTimeInternal (Android 0x72c030; posForTime = (t, objects, start speed, platformer, false, false, channel 0, 0)):
// walks the speed objects of the channel: speed changes, time warps, reverses, gameplay rotations and teleports
Vec2 PlayLayer::posForTime(float t)
{
	const bool platformer = isPlatformer();
	float speed = platformer ? 311.58011f : valueForSpeedMod(_levelSettings.speed);
	if (_speedObjects.empty() || platformer) return Vec2(t * speed, 0.f);
	float warp = 1.f;
	Vec2 cur(0.f, 0.f);
	int channel = 0;
	bool reversed = false, vertical = false;
	float tAcc = 0.f;
	for (const SpeedObj& s : _speedObjects)
	{
		const float sx = s.pos.x > 0.f ? s.pos.x : 0.f;
		const float sy = s.pos.y > 0.f ? s.pos.y : 0.f;
		float dx = sx - cur.x, dy = sy - cur.y, dist;
		const bool oldVertical = vertical;
		if (!reversed)
		{
			if (!vertical) { if (!(dx > 0.f)) dx = 0.f; dist = std::fabs(dx); }
			else { if (dy >= 0.f) dy = 0.f; dist = std::fabs(dy); }
		}
		else
		{
			if (vertical) { if (dy <= 0.f) dy = 0.f; dist = std::fabs(dy); }
			else { if (dx >= 0.f) dx = 0.f; dist = std::fabs(dx); }
		}
		if (s.channel != channel)
		{
			dx = dy = 0.f;
			dist = 0.f;
		}
		const float tNew = tAcc + dist / (speed * warp);
		if (t <= tNew)
		{
			float d = (t - tAcc) * speed * warp;
			if (reversed != vertical) d = -d;
			if (!vertical) cur.x += d;
			else cur.y += d;
			return cur;
		}
		Vec2 delta(0.f, 0.f);
		switch (s.type)
		{
		case -5:
			delta = s.target - s.pos;
			if (s.ignoreX) delta.x = 0.f;
			if (s.ignoreY) delta.y = 0.f;
			break;
		case -4:
			if (!s.noRotate)
			{
				vertical = (unsigned)(s.moveDir - 3) < 2u;
				reversed = (s.groundDir & ~2) == 1;
			}
			if (s.changeChannel) channel = s.targetChannel;
			break;
		case -3:
			break;
		case -2:
			warp = s.warp;
			break;
		case -1:
			reversed = !reversed;
			break;
		default:
			speed = valueForSpeedMod(s.type);
			break;
		}
		if (!(oldVertical && vertical)) cur.x += dx;
		if (vertical != oldVertical || oldVertical) cur.y += dy;
		cur += delta;
		tAcc = tNew;
	}
	float d = (t - tAcc) * speed * warp;
	if (vertical != reversed) d = -d;
	if (!vertical) cur.x += d;
	else cur.y += d;
	return cur;
}

// LevelTools::timeForPos (Android 0x7319c8; PlayLayer::timeForPos passes the start speed, the platformer flag, false, false): the walk
// stops at the segment holding pos once the target channel / order (a start position's kA26 / kA19) is reached
float PlayLayer::timeForPos(Vec2 pos, int order, int channel, bool withSong, int uid)
{
	if (pos.x <= 0.f) return 0.f;
	const bool platformer = isPlatformer();
	float speed = platformer ? 311.58011f : valueForSpeedMod(_levelSettings.speed);
	if (_speedObjects.empty() || platformer) return pos.x / speed;
	float warp = 1.f;
	bool vertical = false, reversed = false;
	Vec2 cur(0.f, 0.f);
	std::map<int, int> chMax;
	int ch = 0;
	float tAcc = 0.f;
	bool found = false;
	float segSpeed = speed * warp;
	for (const SpeedObj& s : _speedObjects)
	{
		segSpeed = speed * warp;
		if (!withSong && s.type == -3) continue;
		const int before = chMax[ch];
		if (chMax[ch] < s.order) chMax[ch] = s.order;
		if (uid > 0 && s.uid == uid) found = true;
		float dx = (s.pos.x > 0.f ? s.pos.x : 0.f) - cur.x;
		float dy = (s.pos.y > 0.f ? s.pos.y : 0.f) - cur.y;
		float dist;
		if (!reversed)
		{
			if (!vertical) { if (dx <= 0.f) { dx = 0.f; dist = 0.f; } else dist = std::fabs(dx); }
			else { if (dy < 0.f) dist = std::fabs(dy); else { dy = 0.f; dist = 0.f; } }
		}
		else
		{
			if (vertical) { if (dy <= 0.f) { dy = 0.f; dist = 0.f; } else dist = std::fabs(dy); }
			else { if (dx < 0.f) dist = std::fabs(dx); else { dx = 0.f; dist = 0.f; } }
		}
		const float tSeg = dist / segSpeed;
		if (found || ((ch == channel || channel == -1) && (order < 1 || chMax[ch] >= order || before == order)))
		{
			bool inSeg;
			if (!vertical)
				inSeg = (pos.x >= cur.x && s.pos.x >= pos.x) || (pos.x <= cur.x && s.pos.x <= pos.x);
			else
				inSeg = (cur.y <= pos.y && pos.y <= s.pos.y) || (pos.y <= cur.y && s.pos.y <= pos.y);
			if (inSeg) return std::fabs(vertical ? cur.y - pos.y : cur.x - pos.x) / segSpeed + tAcc;
		}
		Vec2 delta(0.f, 0.f);
		const bool oldVertical = vertical;
		switch (s.type)
		{
		case -5:
			delta = s.target - s.pos;
			if (s.ignoreX) delta.x = 0.f;
			if (s.ignoreY) delta.y = 0.f;
			break;
		case -4:
			if (!s.noRotate)
			{
				vertical = (unsigned)(s.moveDir - 3) < 2u;
				reversed = (s.groundDir & ~2) == 1;
			}
			if (s.changeChannel) ch = s.targetChannel;
			break;
		case -3:
			break;
		case -2:
			warp = s.warp;
			segSpeed = warp * speed;
			break;
		case -1:
			reversed = !reversed;
			break;
		default:
			speed = valueForSpeedMod(s.type);
			segSpeed = speed * warp;
			break;
		}
		tAcc += tSeg;
		if (!(oldVertical && vertical)) cur.x += dx;
		if (vertical != oldVertical || oldVertical) cur.y += dy;
		cur += delta;
	}
	return tAcc + std::fabs(vertical ? cur.y - pos.y : cur.x - pos.x) / segSpeed;
}

// GJBaseGameLayer::loadUpToPosition (Android 0x9ebbf8): the triggers run from the start up to the start position in
// 1/60 s steps (at most 3600 s) with the player carried along posForTime, then the player goes back
void PlayLayer::loadUpToPosition(float x, int order, int channel)
{
	_startPosSongTime = 0.f;   // resetSongTriggerValues: the song time
	_levelTime = 0.0;   // m_levelTime (2.2081 :139684): counted up to the start position below and kept afterwards
	const float t = timeForPos(Vec2(x, 0.f), order, channel, false, 0);
	float steps = 216000.f, tmax = 3600.f;
	if (t <= 3600.f)
	{
		steps = t / 0.016666668f;
		tmax = t;
	}
	const int n = (int)((float)(int)steps + 1.f);
	const Vec2 saved = _player1->getPosition();
	_player1->setPosition(Vec2(0.f, 0.f));
	const double savedTimer = _playTimer;
	const float savedFrameDt = _effectFrameDt, savedFxDt = _effectsDt;
	float acc = 0.f;
	for (int i = 0; i < n; i++)
	{
		float next = acc + 0.016666668f;
		float d = 0.016666668f;
		double dd = 0.01666666753590107;
		if (tmax < next)
		{
			d = tmax - acc;
			dd = (double)d;
			next = d + acc;
		}
		acc = next;
		_startPosSongTime += (float)dd;
		_levelTime += dd;   // m_levelTime += step (:139707), with m_totalTime
		_playTimer += dd;   // (the level time: platformer position triggers walk posForTime(level time))
		_player1->_totalTime += dd;
		if (_player2) _player2->_totalTime += dd;
		const Vec2 p = posForTime(acc);
		const Vec2 delta = p - _player1->getPosition();
		_player1->setPosition(p);
		_effectFrameDt = d;
		_effectsDt = d;
		stepEffectActions(d);   // updateEffects first (:469482)
		processPendingSpawns(dd);   // updateSpawnTriggers + updateTimers
		_effectManager->setPlayerAccel(delta.x, delta.y);
		_effectManager->setCameraAccel(delta.x, delta.y);
		_effectManager->prepareMoveActions(d, false);
		processMoveActionsStep(d);
		measureCollisionActions();   // updateCollisionBlocks
		firePositionTriggers(d);     // checkSpawnObjects, twice
		firePositionTriggers(d);
		updateCollisionActions();    // postCollisionCheck
		processStateObjects();
		gdUpdateTweens(d);
		processColors(true);
	}
	_player1->setYVel(0.0);
	_effectManager->setPlayerAccel(0.f, 0.f);
	_effectManager->setCameraAccel(0.f, 0.f);
	_player1->setPosition(saved);
	_playTimer = savedTimer;
	_effectFrameDt = savedFrameDt;
	_effectsDt = savedFxDt;
	_commandIndex = (int)(((double)tmax + (double)tmax) / 0.004166666666666667 + 0.5);
	_currentProgress = _commandIndex;
}

// GJBaseGameLayer::setupLevelStart (Android 0x9e8008) with a start position's settings
void PlayLayer::setupLevelStartFromStartPos(const StartPosSettings& s)
{
	_player1->flipGravity(s.flipGravity, true);
	_player1->doReversePlayer(s.reverse);
	_player1->_isSideways = s.rotateGameplay;   // rotateGameplayOnly (+0x97b)
	_player1->updatePlayerArt();
	if (s.dual)
	{
		_cameraInstant = true;
		toggleDualMode(true, nullptr, _player1, true);
		_cameraInstant = false;
		if (s.dualGroup > 0)
			if (GameObject* o = tryGetMainObject(s.dualGroup)) _player2->setPosition(o->getRealPosition());
	}
	_player1->toggleMini(s.mini);
	if (_isDualMode)
	{
		_player2->toggleMini(s.mini);
		_player2->flipGravity(!_player1->isGravityFlipped(), true);
		_player2->doReversePlayer(_player1->_isGoingLeft);
	}
	for (PlayerObject* p : {_player1, _player2})
	{
		p->setScaleX(p->_vehicleSize);
		p->setScaleY(p->_vehicleSize);
		p->updatePlayerArt();
	}
	int mode = s.gamemode;
	if ((s.platformer || isPlatformer()) && (mode == 4 || mode == 7)) mode = 0;
	static const PlayerGamemode kModes[8] = {PlayerGamemodeCube, PlayerGamemodeShip, PlayerGamemodeBall, PlayerGamemodeUFO,
											 PlayerGamemodeWave, PlayerGamemodeRobot, PlayerGamemodeSpider, PlayerGamemodeSwing};
	const PlayerGamemode gm = (unsigned)mode < 8u ? kModes[mode] : PlayerGamemodeCube;
	_cameraInstant = true;
	changeGameMode(_player1, _player1, gm);
	if (_isDualMode) changeGameMode(_player1, _player2, gm);
	_cameraInstant = false;
	if (s.kA49) setGroundHidden(true);   // +0x311: no ground (updateDualGround animates it out)
	if (s.mirror && !isEditor()) toggleFlipped(true, true);
	// updateTimeMod 0.7 / 1.1 / 1.3 / 1.6 for speeds 1-4; 0 leaves the reset's normal speed
	changePlayerSpeed(s.speed >= 1 && s.speed <= 4 ? s.speed : 0);
	if (s.yVelocity != 0.f)
	{
		const float v = std::clamp(s.yVelocity, -100.f, 100.f);
		_player1->setYVel(v);
		if (_isDualMode) _player2->setYVel(-v);
	}
	if (s.spawnGroup > 0) spawnGroup(s.spawnGroup, 0.f, 0.0);
}

// GJBaseGameLayer::loadStartPosObject (Android 0x9ebfc0): un-reverse / un-rotate player 1, loadUpToPosition with its target
// order / channel, clear the static camera's tween targets (kA35 "Reset Camera": also offsets and screen rotation), setupLevelStart
void PlayLayer::loadStartPosObject()
{
	if (!_activeStartPos || !_activeStartPos->coldc()._startPos) return;
	const StartPosSettings& s = *_activeStartPos->coldc()._startPos;
	_player1->doReversePlayer(false);
	_player1->_isSideways = false;
	_player1->updatePlayerArt();
	loadUpToPosition(_player1->getPositionX(), s.targetOrder, s.targetChannel);
	_cf[120] = _cf[121] = 0.f;   // (+0x240)
	gdStopTween(12);
	gdStopTween(13);
	_cf[100] = _cf[101] = 0.f;   // (+0x1f0)
	_cf[128] = _cf[129] = 0.f;   // (+0x260)
	if (s.resetCamera)
	{
		_cf[177] = _cf[178] = 0.f;   // updateScreenRotation(0)
		_cf[104] = _cf[105] = 0.f;   // (+0x200)
		gdResetStaticCamera(true, true);
	}
	setupLevelStartFromStartPos(s);
}
