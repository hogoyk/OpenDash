#pragma once
#include "GameToolbox/scenetime.h"
#include "OdThread.h"
#include <cfloat>
#include <functional>
#include <string_view>
#include <unordered_map>
#include <vector>
#include <deque>
#include <thread>
#include <mutex>
#include <atomic>
#include <unordered_set>
#include <map>
#include <memory>

#include "axmol/base/KeyboardEvent.h"
#include "BaseGameLayer.h"
#include "GDShaderLayer.h"
#include "GDGradientLayer.h"
#include "GDMiddleground.h"
#include "axmol/base/Scheduler.h"
#include "GameToolbox/audio.h"


enum PlayerGamemode;

class GJGameLevel;
class GameObject;
class EffectGameObject;
class UILayer;
class PlayerObject;
class GroundLayer;
class MenuItemSpriteExtra;
struct LevelCheckpoint;   // LevelCheckpoint.inl
class DeathMarkerLayer;

namespace ax 
{ 
	class Event; 
	class Sprite;
	class Label;
}


class PlayLayer : public BaseGameLayer
{
	friend class VisualCapture;
	friend class K1Export;   // tools/k1 printer-game export (K1Export.cpp)
	friend struct CheckpointAccess;   // practice checkpoints (LevelCheckpoint.inl)
public:
	bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects);   // PlayLayer::init (2.2081 0x3a5b00, public as GD's)
protected:
	void onEnter() override;
	void onExit() override;
	void showDebugWindow(bool show);   // OpenDash's ImGui window (F), not GD's
	void drawDebugWindow();
	virtual void onKeyPressed(ax::EventKeyboard::KeyCode keyCode, ax::Event* event);
	virtual void onKeyReleased(ax::EventKeyboard::KeyCode keyCode, ax::Event* event);

	ax::Node* cameraFollow;

	ax::Sprite* m_pBG;
	GroundLayer *_bottomGround, *_ceiling;
	
	ax::Vec2 m_obCamPos;

	// the player's translation over the previous substep (GD m_playerVelocity), for lock-to-player MOVE triggers
	ax::Vec2 _lockDelta = {0.f, 0.f};
	ax::Vec2 _lockEndPos = {0.f, 0.f};   // the player where the previous update ended (top-of-update jumps = pos - this)
	float _lockRawY = 0.f;               // the previous update's y translation before the warp guard

	ax::DrawNode* dn;

public:
	std::vector<GameObject*> _pObjects;
protected:
	bool _exitStarted = false;   // exit() ran (it releases the objects: never twice)
	bool _exitToEditor = false;  // exit() goes to the level's editor (exitToEditor)
	const std::vector<GameObject*>& levelObjects() override { return _pObjects; }

	float m_fCameraYCenter;
	float m_lastObjXPos = 0.f;   // GD m_realLevelLength (+10672): the furthest object start x (PlayLayer::addObject)

	ax::Label* m_pPercentage;

	// the debug window's Freeze: updateFrame returns before anything steps, the audio paused
	bool m_freezePlayer;
public:   // (GJBaseGameLayer m_isPlatformer / loadLevelSettings, m_objects)
	bool m_platformerMode = false;   // the level's kA22 (LevelSettingsObject +281), set once the settings are read
	void loadLevelSettings();   // GJBaseGameLayer::loadLevelSettings (PlayLayer.cpp)
protected:
	float _maxGameplayY = 2790.f;
	// spawn channels: a position trigger fires only in the live channel (key 170); a Rotate
	// Gameplay trigger (2900, key 171) switches to its key 173 and sets the axis (166 3/4 = sideways, 167 2/3 = reversed)
	std::vector<std::pair<bool, bool>> _channelAxis;   // channel -> {sideways, reversed}
	std::vector<EffectGameObject*> _pendingPosTriggers;   // reached this substep, fired after the collisions
	int _queuedSpeed = -1;   // GJBaseGameLayer +984: a speed portal's speed, applied at the next substep's start
	bool _queuedSpeedNoEffects = false;   // the speed portal's Disable Effects (key 116): updateTimeMod's noEffects
	bool screenBand() const;
	float gdMinPortalY() const;
	// GJBaseGameLayer +0x764: getMaxPortalY after the last update's rotation pass, read by checkCollisions
	float _prevMaxPortalY = 0.f;
	float gdMaxPortalY() const;
	void firePositionTriggers(float dt);
	std::vector<std::vector<EffectGameObject*>> _channelTriggers;   // per spawn channel, in GD's fire order
	std::vector<size_t> _channelIndex;                              // each channel's cursor (GD m_spawnIndex)
	void buildChannelTriggers();
  public:
	int _liveChannel = 0;
  protected:   // GJBaseGameLayer +11456 (updateMaxGameplayY)

	// the last update's wall-clock delta (s): updateVisibility spins auto-rotating objects by it (gdclone: real frame time)
	float _lastFrameDt = 0.f;
	// replay speed > 1: undrawn virtual frames skip updateVisibility's object walk (GD's speedhack runs it once per drawn
	// frame) and the drawn one catches up.
	bool _visSkip = false;
	float _visSkipDt = 0.f;
	bool _visPending = false;   // a walk was skipped and none has run since (PlayLayer::visit catches it up)

	bool m_bEndAnimation;

	// Audio beat pulse: one source per level (setupHasCompleted PC 0x3a6bec): songID != 0 || audioTrack >= 20 -> FMOD
	// metering, else the AudioEffectsLayer timetable of the audio track (audioEffects.json)
	int _songAudioID = -1;
	std::string _songAudioPath;            // the file channel 0 plays (a channel-0 Song trigger swaps it for its own)
	bool _useMetering = false;               // PlayLayer +11884
	std::vector<std::pair<float, float>> _audioFx;  // the timetable: (song time, beat value)
	size_t _audioFxIdx = 0;                  // queue head (entries before it already fired)
	float _audioFxTime = 0.f;                // AudioEffectsLayer +452: accumulated modified dt, 0 per attempt
	double _modDtCarry = 0.0;                // GJBaseGameLayer +10984: getModifiedDelta remainder
	float _audioScale = 0.1f;                // GD m_audioScale: 0.1 rest .. 1.1 cap
	float _audioScaleTarget = 0.1f;          // last accepted tween target (GD +456)
	bool _audioScaleGoingDown = false;       // decay phase flag (GD +460)
	// the running Sequence(ActionTween 0.05, CallFunc, ActionTween 0.2) with cocos2d step semantics
	bool _audioTweenActive = false, _audioTweenFirst = false;
	float _audioTweenFrom = 0.1f, _audioTweenTo = 0.1f, _audioTweenElapsed = 0.f;
	void loadAudioEffectsTimeline();
	void audioStep(float dt);
	void stepAudioTween(float realDt);
	void triggerAudioEffect(float value);

	// FMOD metering = the peak of the last 512-sample block at 44.1 kHz, L/R averaged (FMODAudioEngine::update PC
	// 0x553c0); pre-decoded (axmol has no live metering), the detector steps when >= 1/60 s accumulated
	std::vector<float> _audioEnv;            // per 512/44100 s block: (peakL + peakR) / 2, clipped to 1
	bool _audioEnvBuilt = false;
	// GD +10992 (startGame): physics and music run only once the level has started; the visuals update before that
	bool _gameStarted = false;
	float _preStartFxTime = 0.f;   // the effects' time before startGame (the start delay): the replay's reset there catches it up
	// a platformer respawn's restart (resetLevel -> 0.2 s -> startGameDelayed), pending: a reset in between still restarts
	static constexpr int kPlatformerStartTag = 0x5054;
	bool _platformerStartPending = false;
	void startMusic();
	void startMusicFade(int dir);        // FMODAudioEngine::fadeInMusic / fadeOutMusic (2 s), dir +1 / -1
	void stepMusicFade(float realDt);
	void applyMusicVolume();
	float _musicFade = 1.f;              // 0..1 multiplier on the song volume (kA15 / kA16)
	int _musicFadeDir = 0;
	float _musicFadeSeconds = 2.f;       // the ramp length (2 s from fadeInMusic; a Song trigger's fade is in ms)
public:
	// ---- Song (1934) / Song Edit (3605) / SFX (3602) triggers ---- GJBaseGameLayer::activateSongTrigger: (re)start a
	// music channel from a song or a segment of it (keys: songTrigger)
	void songTrigger(EffectGameObject* t);
	// activateSongEditTrigger (2.2081 win 0x241940) -> applySFXEditTrigger(channel key 432, mode 2)
	void songEditTrigger(EffectGameObject* t);
	// activateSFXTrigger (win 0x241c50) -> GameManager::playSFXTrigger (0x17bcc0) -> playEffectAdvanced (0x56f30)
	void playSFX(EffectGameObject* t);
	// activateSFXEditTrigger (win 0x241e50) -> applySFXEditTrigger (0x242130)
	void sfxEditTrigger(EffectGameObject* t);
	// FMODAudioEngine::stopAllEffects / the extra music channels on reset
	void stopAudioVoices(bool music, bool effects);
protected:
	// A playing FMOD channel GD can still edit (every SFX voice, every song on a channel other than 0). Tweens: updateChannelTweens
	// 0x567f0, linear from the current value, a new one on the same channel + kind replaces the old.
	struct AudioTween { float from = 0.f, to = 0.f, t = 0.f, dur = 0.f; bool on = false; };
	struct AudioVoice
	{
		int audioId = -1;
		bool music = false;
		int channel = 0;      // music: key 432
		int trigUid = 0;      // SFX: the trigger's unique id (GJBaseGameLayer +0x768 map: uid -> channels)
		int uniqueId = 0;     // SFX: key 416 when key 415 is set (channelIDForUniqueID)
		int group = 0;        // SFX: key 455 (sfx group)
		float vol = 1.f, speed = 1.f;
		AudioTween volTw, spTw;
		float age = 0.f, fadeIn = 0.f, fadeOut = 0.f, length = -1.f;   // real seconds; length < 0 = no timed stop
	};
	std::vector<AudioVoice> _audioVoices;
	void stepAudioVoices(float realDt);
	void applySFXEdit(AudioVoice* v, bool mainSong, EffectGameObject* t);   // applySFXEditTrigger for one channel
	AudioVoice* startAudioVoice(const std::string& path, bool music, float speed, float volume, int startMs, int endMs,
								int fadeInMs, int fadeOutMs, bool loop);
	static std::string sfxSegmentFile(const std::string& path, int startMs, int endMs);
	float _songSpeed = 1.f;               // channel 0's FMOD pitch (Song key 404 / Song Edit 419)
	AudioTween _songVolTw, _songSpTw;     // channel 0's updateChannel tweens
	std::map<int, EffectGameObject*> _preparedSongs;   // Song key 399 'prep' per channel, played by key 400
	bool _playingPrepared = false;
	float _musicVolume = 1.f;            // the Song / Song Edit trigger's music-channel volume (1 = as authored)
	float _songStopAt = -1.f;            // seconds into the song file when this segment ends (key 410); -1 = to the end
	float _songStopFade = 0.f;           // the fade out of that stop, seconds (key 411)
	bool _songStopping = false;
	void stepSongSegment(float realDt);  // fades out / stops at _songStopAt
public:
	bool _songResumePending = false;     // respawn: the song is positioned and paused, resumes with tryResumeAudio
	ax::ActionManager* _hudActions = nullptr;   // HUD popups (new best): resetLevel clears the director's ActionManager
	ax::ActionManager* hudActions();
	OdThread _audioEnvThread;             // decodes the song during the 1 s start delay
	void clearGameManagerLayers();   // GameManager m_playLayer / m_levelEditorLayer / m_gameLayer -> null if this
	public: ~PlayLayer() { clearGameManagerLayers(); freeCheckpoints(); scenetime::mark("~PlayLayer (children released after this)"); _audioEnvStop = true; if (_audioEnvThread.joinable()) _audioEnvThread.join(); } protected:
	std::mutex _audioEnvMutex;                // guards _audioEnv while the decoder appends
	std::atomic<bool> _audioEnvStop{false};
	std::vector<float> _audioEnvPending;
	float _songClock = 0.f;                  // seconds into the song file (songOffset + played time)
	bool _musicRunning = false;              // false while dead (GD pauses the music) / before start
	float _meterOut = 0.1f;                  // FMODAudioEngine pulse2 (+0x214): detector output
	float _meterPeak = 0.f;                  // pulse3 (+0x218): last beat peak
	int _meterCount = 0;                     // +0x21c: updates since the last beat
	float _meterAcc = 0.f;                   // +0x270: accumulated dt (zeroed after an update)
	// decodes into _audioEnv progressively (the music never waits for the whole song); stops on _audioEnvStop
	void decodeAudioEnvelope(const std::string& fullPath);
	void buildAudioEnvelope();
	void stepMetering(float realDt);
	// Sampled ONCE per frame into _audioScaleFrame.
	float sampleAudioScale();
	float _audioScaleFrame = 0.1f;           // this frame's audioScale (GD updateVisibility's v25)

	void setInstance();
	void clearInstance();   // this layer leaves: getInstance must not keep pointing at it
public:
	// The enter-effect code of every enter channel (object key 343) per screen side (GJBaseGameLayer +1216 / +1228,
	// updateActiveEnterEffect): -2 = none, -15 = the channel's custom effects (3017-3021, getCustomEnterEffects)
	int _enterCodes[2][101];   // [0] left, [1] right
	std::unordered_map<int, std::vector<GameObject*>> _customEnter[2];
	// GJBaseGameLayer::generateVisibilityGroups (:457154): class id -> its member objects (the 3662 links)
	std::unordered_map<int, std::vector<GameObject*>> _visibilityGroups;
	void generateVisibilityGroups();
	int enterCode(const GameObject* obj, bool left) const;
	void updateActiveEnterEffect(GameObject* trigger);
	void stopCustomEnterEffect(GameObject* trigger);   // GJBaseGameLayer::stopCustomEnterEffect (:467641), id 3023
	void resetEnterCodes();
	// PlayLayer::applyCustomEnterEffect (:90646): opacity factor (fadeOnly) or the whole effect, for one side
	float applyCustomEnterEffect(GameObject* obj, bool right, bool fadeOnly);
	// GJBaseGameLayer::processAreaVisualActions (:470151): area tint (3010) on the frame's colours
	void processAreaTints();

	int _groundID = 1;
	int _lineType = 1;                        // kA17 (LevelSettingsObject +336): floorLine_01 / _02 / stretched
	int _bgID = 1;

	UILayer* m_pHudLayer;

	int _secondsSinceStart;
	int _attempts = 0;   // levels test "attempts == 1" (Item Compare mode 5) for their intro
	int attemptCount() const override { return _attempts; }
	double levelTime() const override { return _playTimer; }
	int _jumps;
	bool _testMode = false;

	// --- coins / level rewards ------------------------------------------
	// GJBaseGameLayer +10940 m_pickedUpItems: coins picked up this run by coin index (pickupItem), cleared by resetLevel
	std::map<int, GameObject*> _pickedUpItems;
	bool hasItem(int coinIndex) const { return _pickedUpItems.count(coinIndex) != 0; }   // GJBaseGameLayer::hasItem
	void setupCoins();       // createObjectsFromSetupFinished (:102136-102157) + updateUserCoin for 142 / 1329
	void processItems();     // GJBaseGameLayer::processItems (:420676-420770)
	bool isEditorLevel() const;   // GD levelType 2 (OpenDash: an editor playtest, _testMode)

	// 2.2091 pause menu / start positions. PlayLayer::tracksPercent (Android 0x6f6010, PC !+0x317e || +0x3b80): not platformer,
	// or a platformer level holding a Progress (3663) object.
	bool tracksPercent() const { return !isPlatformer() || _hasProgressObject; }
	bool _hasProgressObject = false;           // +0x3b80 (Android +0x38f0): set by PlayLayer::addObject for id 3663
	std::vector<GameObject*> _startPosObjects; // GJBaseGameLayer +0x3098 m_startPosObjects (sortStartPosObjects order)
	std::vector<std::unique_ptr<StartPosSettings>> _startPosSettings;   // the objects' settings (GameObject::_startPos)
	void parseStartPosKey(GameObject* startPos, std::string_view key, std::string_view value);
	void registerStartPos(GameObject* startPos);   // PlayLayer::addObject: StartPosObject -> m_startPosObjects
	void sortStartPosObjects();                     // GJBaseGameLayer::sortStartPosObjects (Android 0x99da10)
	void updateTestModeLabel();                     // PlayLayer::updateTestModeLabel (Android 0x6ffd94)
	ax::Label* _testModeLabel = nullptr;            // +0x3778
	GameObject* _activeStartPos = nullptr;     // +0x3090 m_startPosObject (setActiveStartPosObject)
	// GJBaseGameLayer::getStartPosObjectsForCurrentMode (Android 0x99d7f0): editor levels - all of them; otherwise only in
	// practice mode, and only the ones whose settings allow it (kA50)
	std::vector<GameObject*> getStartPosObjectsForCurrentMode() const;
	// PlayLayer::switchToStartPosObject (Android 0x710fa4): the same one resets the level, another becomes active and the
	// level restarts from it; then the music starts as resetLevel would
	void switchToStartPosObject(GameObject* startPos);
	// Start-position spawn (StartPos.inl): the speed-object timeline (GJBaseGameLayer +0x37b0 m_speedObjects: addObject adds
	// every isSpeedObject with key 13, LevelTools::sortSpeedObjects 0x72cc30 orders them)
	struct SpeedObj
	{
		GameObject* obj = nullptr;
		short type = 0;               // +0x6f6: 0..4 a speed (valueForSpeedMod), -1 reverse, -2 time warp, -3 song, -4 rotate, -5 teleport
		ax::Vec2 pos;                 // +0x6f8 (getStartPos; touch objects moved to their rect's leading edge -/+ 15)
		ax::Vec2 target;              // +0x76c a teleport's destination (its target group's object)
		float warp = 1.f;             // +0x6e4 key 120
		int order = 0, channel = 0;   // +0x6ec key 115 / +0x6f0 key 170
		int moveDir = 0, groundDir = 0, targetChannel = 0;   // +0x730 key 166 / +0x734 key 167 / +0x748 key 173
		bool noRotate = false, changeChannel = false;        // +0x745 key 172 / +0x744 key 171
		bool ignoreX = false, ignoreY = false;               // +0x761 / +0x762 (teleport keys 352 / 353)
		bool touch = false, k369 = false;                    // +0x5c0 key 11 / +0x5c2 key 369 (sortSpeedObjects' edge snap)
		int uid = 0;
	};
	struct SpeedKeys { bool touch = false, checked = false, k117 = false, k369 = false, noRotate = false, changeChannel = false;
					   int order = 0, channel = 0, moveDir = 0, groundDir = 0, targetChannel = 0; float warp = 1.f; };
	std::vector<SpeedObj> _speedObjects;
	std::unordered_map<GameObject*, SpeedKeys> _speedKeys;   // (load time: the keys the speed objects need)
	void captureSpeedKey(GameObject* o, int key, std::string_view value);
	void buildSpeedObjects();                                     // addObject's speed objects + sortSpeedObjects
	ax::Vec2 posForTime(float t);                                 // PlayLayer::posForTime 0x6f2be4 -> posForTimeInternal 0x72c030
	float timeForPos(ax::Vec2 pos, int order, int channel, bool withSong, int uid);   // PlayLayer::timeForPos 0x6f2b38 -> 0x7319c8
	void loadUpToPosition(float x, int order, int channel);      // GJBaseGameLayer::loadUpToPosition 0x9ebbf8
	void loadStartPosObject();                                    // GJBaseGameLayer::loadStartPosObject 0x9ebfc0
	void setupLevelStartFromStartPos(const StartPosSettings& s); // GJBaseGameLayer::setupLevelStart 0x9e8008 (start-pos settings)
	// PlayLayer +0x37a0: the checkpoint taken when the music first starts from a start position (startMusic), loaded on every
	// later respawn there instead of a new fast-forward; with the song time it started at
	std::unordered_map<int, std::pair<LevelCheckpoint*, float>> _startPosCheckpoints;
	float _startPosSongTime = 0.f;   // the fast-forwarded time (loadUpToPosition), where the song starts
	// StartPosObject::getDisplayName (Android 0x888b48): the base64 name (kA53), "Unnamed" without one
	static std::string startPosDisplayName(GameObject* startPos);
	// PlayLayer::toggleIgnoreDamage (Android 0x6fff8c): +0x8a2 on, +0x39f9 "used" latch, both players' m_ignoreDamage
	void toggleIgnoreDamage(bool on);
	bool _ignoreDamageOn = false;              // +0x8a2 (Android +0x7ba)
	bool _usedIgnoreDamage = false;            // +0x39f9 (Android +0x3769): latched at each reset from _ignoreDamageOn

	// --- 2.2091 Death Tracker / death markers (DeathTracker.inl; Android offsets) ------------------------------------------
	bool isEditor() const { return _isEditor; }    // GJBaseGameLayer +0x2fcc m_isEditor (LevelEditorLayer only)
	virtual void recordClick() {}
	bool _editorMusicForced = false;           // (EditorUI::onPlayback)
	float _editorSongStart = 0.f;              // (EditorUI +0x2d0: the time the music button starts from)
	bool _isEditor = false;                    // (set by LevelEditorLayer before PlayLayer::init)
	bool _editorView = false;                  // the editor's edit mode: no edge fade / enter effects (LevelEditorLayer::updateVisibility)
	bool dtSpeedChanged() const { return _speedChanged; }   // +0x376a (PC +0x39fa): the attempt ran at a game speed != 1
	double _attemptTime = 0.0;                 // +0x3970 m_attemptTime (updateAttemptTime; resetLevel zeroes it)
	DeathMarkerLayer* _localMarkers = nullptr; // +0x798
	DeathMarkerLayer* _globalMarkers = nullptr;// +0x7a0
	ax::Node* _markerContainer = nullptr;      // +0x7a8 the shared label node (tag -9999, object layer z 1401)
	bool _dtHeldAtReset = false;               // +0x7b0 a button was held through the respawn
	bool _dtGlobalMore = false;                // +0x7b1 the server blob's flag after '|' (coloured badge icons)
	int _dtStartPct = 0;                       // +0x376c the attempt's start % (start positions)
	bool _dtSessionRolled = false;             // +0x3770 rollSession ran for this PlayLayer
	std::vector<int> _dtGlobalCells;           // +0x3850 the server's records (9 ints each)
	std::vector<int> _dtCells;                 // +0x3868 the level's marker cells (x, y, count, pct)
	bool _dtCellsDirty = false;                // +0x3880
	int _dtSessionBest = 0;                    // +0x3884
	double _dtLastCommit = 0.0;                // +0x3888 the attempt time at the last playtime commit
	int _dtLastDeathX = 0, _dtLastDeathY = 0;  // +0x3890 / +0x3894
	int _dtGlobalMax = 0;                      // +0x3898 the highest global count
	float _dtMarkerMinPct = 0.f;               // +0x389c the % a death must reach to show the markers
	std::vector<int> _dtRecentDeaths;          // +0x38a0 (x, y) of deaths since the markers last showed
	int _dtLastMarkerTime = 0;                 // +0x38b8 time(0) the markers last showed
	bool _dtLiveMarkers = false;               // +0x38bc
	std::vector<int> _dtShownHot;              // +0x38c0 the global hot spots already shown
	std::vector<int> _dtPlatRecent;            // +0x38d8 platformer (x, y, time) of the shown markers
	void dtCommitPlaytime();                   // 0xc3638c
	void dtLoadCells();                        // 0xc36438
	void dtFlushCells();                       // 0xc3647c
	bool dtCellKnown(int x, int y) const;      // 0xc364b4
	ax::Rect dtMarkerVisibleRect() const;      // 0xc36534
	bool dtDeathIsBarren(int x, int y, bool local, bool global) const;   // 0xc36588
	void dtUpdateLiveMarkers();                // 0xc367a8
	bool dtBumpCell(int x, int y, int pct);    // 0xc3684c
	void dtLocalCellTriples(std::vector<int>& out) const;   // 0xc36b10
	void dtRebuildLiveMarkers();               // 0xc36d00
	void dtLiveMarkersChanged();               // 0xc36f5c
	float tryShowDeathMarkers(const ax::Vec2& pos, int pct, bool newBest);   // 0xc36fe4: the extra respawn time
	DeathMarkerLayer* addDeathMarkerLayer(bool global, const std::vector<int>& cells, bool animate, const ax::Rect& rect,
										  int deathX, int deathY, float durMin, float durMax, float window, int sound);   // 0x9a3f2c
	void syncDeathMarkerFlip();                // 0x9a420c
	void dtRemoveMarkerLayers();
	void dtSetupLevel();                       // setupHasCompleted's death-data part
	bool dtRecordDeath(PlayerObject* player, int pct);   // destroyPlayer's record (returns whether markers may show)
	bool dtBumpAndShow(PlayerObject* player, int pct, bool skip);
	void dtResetLevel(bool start);             // resetLevel's parts (start: the top, else the end)
	// PlayLayer +11916 m_jumps (session, = _jumps), +11920 m_hasJumped, +11924 m_uncommittedJumps
	bool _hasJumped = false;
	int _uncommittedJumps = 0;
	void incrementJumps();   // PlayLayer::incrementJumps (:92519), from PlayerObject::incrementJumps
	void commitJumps();      // PlayLayer::commitJumps (:92555): stat "1"
	int _lastDeathPercent = 0;       // +11932 (the "%i%%" of showNewBest)
	bool _isNewStarLevel = false;    // +11936
	int _orbsAwarded = 0;            // +11940
	int _diamondsAwarded = 0;        // +11944
	bool _keyAwarded = false;        // +11948
	bool _resetArmed = false;        // +11930: delayedResetLevel only resets while armed
	void delayedResetLevel();        // PlayLayer::delayedResetLevel (:107313)
	void currencyWillExit();         // PlayLayer::currencyWillExit (:107335): the CurrencyRewardLayer delegate

	bool _isDualMode;
	// GJBaseGameLayer +0x860 (Options 2899 key 160 "Unlink Dual Gravity", processOptionsTrigger 0x223d50; zeroed by
	// resetLevelVariables 0x23b040): the dual players' gravities stop mirroring each other
	bool _unlinkDualGravity = false;

	// GJBaseGameLayer / PlayLayer::destroyPlayer (2.2081 0x3b39d0): object = what killed the player, null for a squeeze
	// (postCollision) or the out-of-bounds / band kill (checkCollisions)
	virtual void destroyPlayer(PlayerObject* player, GameObject* object);
	// a crash into a solid: without a PlayLayer (GM +0x230) GD only flags the player (+0x98c, collidedWithObjectInternal
	// 0x4f1a30), the rest of the frame runs
	virtual void playerCrashed(PlayerObject* player, GameObject* object) { destroyPlayer(player, object); }

	void loadLevel(std::string_view levelStr);
	// the level load in parts (GD prepare / processCreateObjectsFromSetup chunks / ...Finished), see PlayLayer::init
	void loadLevelBegin(std::string_view levelStr);
	void loadLevelObjects(size_t count);
	bool loadWouldRunOut(std::string& why);   // (OpenDash: see the function)
	void abandonLoad(const std::string& why);
	bool _loadAbandoned = false;
	std::string _loadAbandonedWhy;
	bool _giantLevel = false;   // (>= 1,000,000 objects: what only such a level can afford is skipped - see the uses)
	// one object of the level string, created and registered (nullptr: none made); the editor's object factory too
	GameObject* loadObjectString(std::string_view data, bool ldmOn, int& userCoinCount);
	// the editor's view of the load: (piece index in the level string, the object made or null, the first _pObjects index the
	// piece added - linked objects included)
	std::function<void(size_t, GameObject*, size_t)> _onObjectLoaded;
	void loadLevelEnd();
	void finishInit();
	std::string _loadStr;                        // the level string the object views point into, while loading
	std::vector<std::string_view> _loadObjData;
	size_t _loadNext = 0;
	int _loadUserCoins = 0;
	bool _loadingObjects = false;                // objects still being created over frames: no update / input yet


	void showEndLayer();
	virtual void showCompleteText();

	void updateGame(float delta) override;   // GJBaseGameLayer::update's body (BaseGameLayer::update)
	virtual void postUpdate(float dt);       // PlayLayer::postUpdate (2.2081 0x3b4ba0)
	void updatePerfless(float delta);   // update() minus the OPENDASH_PERFLOG timing
	void updateFrame(float delta);   // one rendered frame of gameplay (update() may run several)

	// solution replay harness (OPENDASH_REPLAY): plays <id>-solution.txt (240 Hz ticks where the button flips) on fixed 1/60 s
	// virtual frames, writes a simtool --trace line per tick to OPENDASH_REPLAY_TRACE, then the result and quits.
	struct ReplayState
	{
		bool active = false;
		bool finished = false;
		std::vector<int> toggles;
		size_t next = 0;
		bool held = false;   // the replayed BUTTON (the recorded toggles flip it), not the player's m_bIsHolding
		int tick = 0;
		int speed = 60;
		std::ofstream* trace = nullptr;
		std::string tracePath;
		// <OPENDASH_REPLAY_DIR>/<id>-attempt.txt = N: the toggles belong to attempt N, attempts 1..N-1 play without input
		// and die (reset-time triggers read the attempt count); the tick clock, toggles, trace and capture restart on retry
		int attempt = 1;
		bool retrying = false;
		// platformer directions (toggle text `f1,f2,...|f:d,...|f:d,...`): from tick f the
		// direction is d (0 none, 1 left, 2 right) - player 1's after the first bar, player 2's own after the second
		struct DirChange { int frame, dir; };
		std::vector<DirChange> dirs, dirs2;
		size_t dirNext = 0, dir2Next = 0;
		int dir = 0, dir2 = 0;
	};
	// GJBaseGameLayer m_randomSeed (+0x32e0): the attempt's fast_rand seed, drawn by every resetLevel - or real GD's for
	// a captured attempt (visual_compare rng.txt, _resetSeedKnown)
	uint32_t _resetSeed = 0;
	bool _resetSeedKnown = false;
	bool _rngFixed = false;         // the harness fixed the state at init (a replay / a reference dump)
	ReplayState _replay;
	void replayBeginTick();
	// GJBaseGameLayer::handleButton's tail (:463999): every press/release of player 1's button reaches the
	// registered touch actions while player 1 is alive. `_buttonHeld` = the physical button (edges only).
	void buttonEdge(bool down);
	// Click Between Steps / Click On Steps (gv 0177 / 0176): presses go into the timestamped queue (+0x3300), processQueuedButtons
	// applies the due ones; Click Between Steps splits a step in two on a press in its second half (GJBaseGameLayer::update).
	struct QueuedButton { bool down; double t; int button = 1; bool player1 = true; };   // button: PlayerButton 1 jump, 2 left, 3 right
	std::vector<QueuedButton> _queuedButtons;
	// UILayer +0x242/+0x243 (a jump key held) / +0x248/+0x24c (the touch holding the jump): the PHYSICAL jump input,
	// whatever the players did with it. resetLevel queues {jump, held} from it (2.2081 :404171-404195).
	std::unordered_set<intptr_t> _jumpPointersHeld;
	std::unordered_set<int> _jumpKeysHeld;
	bool physicalJumpHeld() const;
	void removeReleasedButtons();
	double _inputTimeBase = 0.0;            // +0x3790: the time the next physics step starts at
	bool _latPending = false;      // OPENDASH_LATLOG: a press applied in its callback, not yet taken by a physics step
	double _latStepStart = 0.0;    // OPENDASH_LATLOG: the real-time start of the step processQueuedButtons runs for
	bool _clickBetweenSteps = false;         // +0x3799
	bool _clickOnSteps = false;              // +0x379a
	bool _inQueuedButton = false;            // applying a queued press inside a step (recorder tick)
	bool queueButton(bool down, bool mouse, int vk, int button = 1, bool player1 = true);   // false: not queued, apply it now
	void applyButton(bool down);
	// GJBaseGameLayer::handleButton (2.2081 0x2338e0) for PlayerButton 2 (left) / 3 (right); push / release game events
	// (71 / 73, 72 / 74) and touch triggers (GJEffectManager::playerButton) follow
	void applyDirection(bool down, int button, bool player1);
	void releaseAllDirections();   // releaseAllButtons' direction half (pause / resume / restart)
	// Touch controls' buttons (UILayer::queueButton -> GJBaseGameLayer::queueButton): 1 jump, 2 left, 3 right, 5 both directions
	// (release lets go of both, PlayerObject::releaseButton(5)); applied by applyAnyButton
	void uiButton(int button, bool down, bool player1);
	void applyAnyButton(int button, bool down, bool player1);
	// GJBaseGameLayer::handleButton (2.2081 0x2338e0): every button of the level goes through here - processCommands'
	// queued ones and the ones applied at once
	void handleButton(bool down, int button, bool isPlayer1);
	bool _dualTouchTrigger = false;   // m_dualTouchTrigger (+0x307c): the press found a dual-mode Touch trigger
	bool _p2ButtonBlocked = false;    // (inside handleButton: player 2 is not pressed while m_dualTouchTrigger)
	void handleJumpButton(bool down, bool player1);   // handleButton(1) with its player routing (two-player levels)
	// GJBaseGameLayer::processQueuedButtons (2.2081 0x231d10), from processCommands every tick player 1 is alive: the queued
	// presses due in this step (Click Between / On Steps: by their timestamps; all of them on the frame's last update)
	void processQueuedButtons(float dt, bool clearInputQueue);
	void processQueuedButtonsUntil(double stepEnd, bool force);   // every press due before stepEnd (all when forced)
	bool multiActivateTouch(GameObject* obj, PlayerObject* player);
	// Input recorder: every attempt's button flips as 240 Hz tick indices (the solution format), written to
	// <writable>/recordings/<level>/attempt-<n>.txt (+ .info: how it ended) on death / completion
	int _recTick = 0;
	std::vector<int> _recToggles;
	void writeRecording(const char* how, PlayerObject* p);
	bool _buttonHeld = false;
	void replayEndTick();
	void replayFinish(const char* what, PlayerObject* p);
	static int replayQueueFirst();   // first level id of OPENDASH_REPLAY_QUEUE (0 = none)
	virtual void updateCamera(float dt);
	// GJBaseGameLayer::updateCamera (:449342), run per physics substep with the 60-scaled step (0 = snap)
	void stepCamera(float a2);
	void startBandCamera(float center, float height, bool instant);
	void endBandCamera(bool instant);
	bool _bandActive = false;                 // a fly band is "in" (ground animated in)
	float _bandCenter = 240.f;                // band centre the camera sits on
	float _camTweenFrom = 0.f, _camTweenTo = 0.f, _camTweenDur = 0.f, _camTweenElapsed = 0.f;
	bool _camTweenActive = false;
	// ground factor f (GJBaseGameLayer +872): 0 = normal floor, 1 = band floor/ceiling fully in
	float _groundFactor = 0.f, _gfFrom = 0.f, _gfTo = 0.f, _gfDur = 0.f, _gfElapsed = 0.f, _gfRate = 2.f;
	bool _gfActive = false;
	bool _cameraInstant = false;              // changeGameMode from resetLevel: no tweens
	float _lastRenderedCamX = 0.f;            // for the per-frame BG/ground scroll
	float _lastRenderedCamY = 0.f;
	ax::Vec2 _bgScreenPos{0.f, 0.f};          // the background sprite's (0,0)-anchor screen position (updateCameraBGArt)
	bool _bgCropped = false;                  // m_pBG's texture rect is the ground-to-ceiling band of GJBaseGameLayer::visit
	bool ang0Bg(float floorScreen, float ceilScreen, float H, ax::Vec2 shakeOff, float z);
	float bgScale() const;                    // AppDelegate::bgScale = getScreenScaleFactorMax
	float _pendingBandHeight = 300.f;         // band height of the mode portal being taken
	void updateVisibility();
	// GJBaseGameLayer::updateVisibility(float) (virtual): the frame's visibility pass with the frame's seconds (_lastFrameDt:
	// the auto-rotating objects' spin) - the editor adds its player path
	void updateVisibility(float dt) override;
	void changeGameMode(GameObject* obj, PlayerObject* player, PlayerGamemode gameMode);
	// GJBaseGameLayer::playerWillSwitchMode / canBeActivatedByPlayer with GD's signatures
	void playerWillSwitchMode(PlayerObject* player, GameObject* obj);
	bool canBeActivatedByPlayer(PlayerObject* player, GameObject* obj);
	int _modeSwitchTarget = -1;   // changeGameMode's mode while playerWillSwitchMode runs (else: the portal's)
	virtual void resetLevel();
	void resetLevelFromStart();   // PlayLayer::resetLevelFromStart (:107412): +10957 = 1, then resetLevel
	// GD 2.2 ShaderLayer (GJBaseGameLayer +10840; GDShaderLayer.h): the shader triggers 2904-2924
	// GD 2.2 gradient trigger 2903 (GDGradientLayer.h): GJBaseGameLayer +10832 (CCDictionary by gradient id)
	std::map<int, GDGradientLayer*> _gradientLayers;
	ax::Node* _gradScreenBelow = nullptr;   // screen-space parent for BG / MG gradients (GD m_objectParent z -54 / -14)
	// screen-space parent of the gravity sweep (playGravityEffect): GD adds it to the game layer at z 0, above m_objectParent
	// (z -1, the parent of m_objectLayer and so of every object and the player) and below the ground / UI
	ax::Node* _gravityFxLayer = nullptr;
	void triggerGradientCommand(EffectGameObject* o);   // :436326
	void updateGradientLayers();                        // :423485
	void resetGradientLayers();                         // :422204
	// GD 2.2 middleground (GDMiddleground.h): level setting kA25, the MG offset trigger 2999 (tween 20 -> _cf[151]),
	// the BG / MG art speeds +692/+696 (_cf[173/174]) and +700/+704 (_cf[175/176])
	GDMGLayer* _mg = nullptr;
	int _mgID = 0, _levelBgID = 1, _levelMgID = 0;
	int _levelGroundID = 1;                   // the level's own ground id, restored on respawn (3030 swaps it)
	float _lastRenderedZoom = 1.f;
	void createMiddleground(int id);   // GJBaseGameLayer::createMiddleground (:418214)
	void swapBackground(int id);       // the BG texture of createBackground (:418042) for a new id (3029)
	void preloadArtTextures();         // (OpenDash: the 3029 / 3030 / 3031 swaps' textures into the cache at load)
	void swapGround(int id);           // GJBaseGameLayer::swapGround (:418154) for a new ground id (3030)
	void createGroundLayer(int ground, int line);   // GJBaseGameLayer::createGroundLayer (2.2091 0x311df0)
	void resetArtState();              // resetLevelVariables :462922-462923 + the level's own BG / MG
	float _frameWarp = 1.f;   // the time scale this frame's scheduler delta carried
	// GJBaseGameLayer::applyTimeWarp (:416307): +724 = warp, CCScheduler time scale = warp (once the game started)
	void applyTimeWarp(float w)
	{
		if ((_appliedWarp == w && !_timeSpeedPending) || !_gameStarted) return;
		_appliedWarp = w;
		_timeSpeedPending = false;
		ax::Director::getInstance()->getScheduler()->setTimeScale(w * _editorTimeSpeed);
	}
	// LevelEditorLayer +0x3560 / +0x3564: the pause screen's Time slider in a playtest (0x33efbe: warp x it; 0x33f044:
	// the music's time scale)
	float _editorTimeSpeed = 1.f, _editorMusicSpeed = 1.f;
	// PauseLayer's TimeSpeedControl (2.2091 0x66dc50 / 0x66ddd0) sets +0x3560 / +0x3564: the song takes the pitch now, the
	// scheduler the time speed at the next applyTimeWarp (GD's runs every update and compares the scheduler's scale)
	void setEditorSpeeds(float timeSpeed, float musicSpeed);
	bool _timeSpeedPending = false;
	bool _speedChanged = false;   // +0x39fa: a time speed != 1 was used (the slider; resetLevel latches it)
	float songPitch() const { return _songSpeed * _editorMusicSpeed; }
	GDShaderLayer _shader;
	GDShaderRenderer _shaderRender;
	void triggerShaderCommand(EffectGameObject* o);    // GJBaseGameLayer::triggerShaderCommand (:422254)
	void updateShaderLayer(float dt);                  // GJBaseGameLayer::updateShaderLayer (:424443)
	ax::Vec2 positionForShaderTarget(int target);      // :424325
	ax::Vec2 speedForShaderTarget(int target);         // :424376
	void dumpShaderState(const std::string& file);     // visual_compare: the same JSON as tools/gdcapture
	void visit(ax::Renderer* renderer, const ax::Mat4& parentTransform, uint32_t parentFlags) override;
	void exit(bool playQuitSound = true);
	// PauseLayer::goEdit: the exit, to the level's editor instead of the last scene (GD: GJGameLoadingLayer::
	// transitionToLoadingLayer(level, true))
	void exitToEditor();
	// frees a quit level's objects (and the layer) over the next frames, a time budget per frame
	static void scheduleLevelTeardown(PlayLayer* layer, const std::vector<GameObject*>& objects);
	static void flushLevelTeardown();
	// OpenDash Draw Divide (Director g_axLoopSkippable): an undrawn loop whose summed delta holds no 1/240 s step
	static bool loopSkippable(float pendingDt);

	// --- pause (PlayLayer::pauseGame / resume / resumeAndRestart / onQuit) ----------------------------------------
	// GD pauses by calling the layer's own onExit (stops every scheduler and action under it); resume calls onEnter.
	bool canPauseGame();
	// PlayLayer::showRetryLayer (Android 2.2091 0x6f716c): Auto-Retry off - the cursor shows, the buttons are let go of, the
	// HUD menu hides, +0x392d (canPauseGame false) is set and RetryLevelLayer comes up
	void showRetryLayer();
	bool _retryLayerShown = false;   // +0x392d (Android): cleared by resetLevel
	static void setGameplayCursor(bool playing);   // gv 0024 / 0128 cursor while playing
	void pauseGame(bool unfocused);
	void resume() override;   // GD PlayLayer::resume (Node::onEnter runs resumeSchedulerAndActions, as CCNode's)
	void resumeAndRestart(bool fromStart);
	void onQuit();
	void togglePracticeMode(bool practice);
	void fullReset();         // 0x3b8bf0
	void toggleDebugDraw();   // 0x3a7900
	void updateDebugDraw();   // GJBaseGameLayer::updateDebugDraw 0x210800 (LevelCheckpoint.inl)
	bool _gdDebugDraw = false;   // the debug node shows (toggleDebugDraw: hitboxes or the hitbox trail on)
	ax::DrawNode* _debugDraw = nullptr;
	// the hitbox trail (2.209: GJBaseGameLayer +0x38d0/+0x38e8 ring buffers of 20-byte entries, +0x3900/+0x3904 write
	// indices, +0x38b8 its DrawNode - a child of the debug node; LevelCheckpoint.inl)
	struct HitboxTrailEntry
	{
		ax::Vec2 pos;     // the player's object rect centre
		float size;       // its width
		float rotation;   // getObjectRotation (= getRotation)
		bool dashing;
	};
	std::vector<HitboxTrailEntry> _hitboxTrail[2];
	int _hitboxTrailIdx[2]{};
	bool _trailDirty = false;            // +0x3908
	bool _trailDrawn = false;            // +0x3909
	bool _trailHighlightDrawn = false;   // +0x391c
	bool _trailDeadDrawn = false;        // +0x391d
	ax::Rect _trailView;                 // +0x390c
	ax::DrawNode* _trailDraw = nullptr;
	virtual bool debugDrawEnabled();       // vtable +0x488
	virtual bool hitboxTrailEnabled();     // vtable +0x490
	bool hitboxTrailRecording();   // vtable +0x498
	void recordHitboxTrail(PlayerObject* p, int which);
	void drawHitboxTrail(int which, const ax::Rect& view);
	void recordHitboxTrails();

	// ---- practice mode checkpoints (LevelCheckpoint.inl; GD PlayLayer::createCheckpoint 2.2081 0x3b4fc0, storeCheckpoint
	// 0x3b74a0, markCheckpoint 0x3b7570, removeCheckpoint 0x3b7f00, loadFromCheckpoint 0x3b7640, processCheckpoints 0x3b4910)
	std::vector<LevelCheckpoint*> _checkpoints;     // +0x3888 m_checkpointArray, oldest first, at most 50 (storeCheckpoint)
	LevelCheckpoint* _pendingCheckpoint = nullptr;  // player 1 +0x890: a flying checkpoint waiting to be stored (tryPlaceCheckpoint)
	bool _tryPlaceCheckpoint = false;               // +0x3a64: UILayer::onCheck / the Place Checkpoint key, taken in postUpdate
	bool _practiceMusicSync = false;                // +0x31f1 (toggleMusicInPractice): the level song plays in practice
	// GJGameState +0x238 m_commandIndex (every processCommands: +2, +1 for half a step) and +0x240 m_currentProgress (the
	// same while player 1 is alive): a checkpoint keeps the index (+0x1258) and tryPlaceCheckpoint spaces them by the progress
	int _commandIndex = 0;
	int _currentProgress = 0;
	LevelCheckpoint* createCheckpoint();
	void storeCheckpoint(LevelCheckpoint* c);
	LevelCheckpoint* markCheckpoint();
	void removeCheckpoint(bool first);
	void removeAllCheckpoints();
	void removePendingCheckpoint();   // PlayerObject::removePendingCheckpoint (0x3a3250)
	void loadFromCheckpoint(LevelCheckpoint* c);
	void processCheckpoints();
	// a platformer Checkpoint object (2063) the player touched this update (+0x3a68, PlayLayer::checkpointActivated 0x3b4fa0:
	// only in a platformer level); processCheckpoints turns it into a checkpoint
	GameObject* _activatedCheckpoint = nullptr;
	void checkpointActivated(GameObject* obj);       // PlayLayer 0x3b4fa0 + GJBaseGameLayer::checkpointActivated 0x246ac0
	void checkpointObjectTouched(GameObject* obj);
	void spawnCheckpointRespawn(LevelCheckpoint* c);   // CheckpointGameObject::triggerActivated (0x4b9e30): swap + pop + shine
	void toggleMusicInPractice();     // 0x3b2900
	void startPracticeMusic();
	void stopPracticeMusic();
	int _practiceMusicID = -1;   // the practice music's channel (StayInsideMe / the chosen practice song), looped
	void freeCheckpoints();
	void captureCheckpointBase();
	bool ckptBaseValid() const;
	void destroyCheckpoint(LevelCheckpoint* c);
	LevelCheckpoint* lastCheckpoint() const { return _checkpoints.empty() ? nullptr : _checkpoints.back(); }
	static int checkpointCommandIndex(const LevelCheckpoint* c);
	struct CkptTest;
	CkptTest* _ckptTest = nullptr;
	int getPlayTimerMilli() const { return (int)(_playTimer * 1000.0); }
	bool isPlatformer() const { return m_platformerMode; }
	// level-music base gain, the same constant as the menu music's (1.0 x the slider, GD :93610)
	static constexpr float kLevelMusicGain = GameToolbox::kMusicGain;
	void setMusicVolume(float volume);   // FMODAudioEngine::setBackgroundMusicVolume: live on the song
	bool _isPaused = false;              // +12031
	bool _isPracticeMode = false;        // +10908 (2.2091 PlayLayer +0x32e0)
	bool _levelCompleted = false;        // +11304: set by levelComplete, blocks pausing
	bool _musicMuted = false;            // +11804: music volume <= 0 -> audioScale pinned at 0.5
	int _resumeTimer = 0;                // GJBaseGameLayer +11044: frames of zero delta after a resume
	bool _resumeAudioPending = false;    // GJBaseGameLayer +11602: tryResumeAudio once the timer runs out
	int _pauseCount = 0;                 // +1524: UILayer::onPause only pauses while <= 2
	int _pauseCountTimer = 0;            // +1528: one count leaks away every 121 ticks
	double _playTimer = 0.0;             // GJBaseGameLayer +11296 (getPlayTimerMilli), platformer time
	double _levelTime = 0.0;             // GJGameState m_levelTime (2.2081 +0x3d0): every substep, unwarped (update tail)
	bool _isTestMode = false;            // GJBaseGameLayer m_isTestMode (2.2081 +0x3230): from a start position, no saving
	GameObject* _lastActivatedPortal[2] = {nullptr, nullptr};   // GJGameState m_lastActivatedPortal1/2 (changeGameMode)
	void tickPauseCount();               // GJBaseGameLayer::processCommands tail (:464136-464148)
	// GJBaseGameLayer::processCommands (2.2081 0x239c60), once per update (half steps and a warp's extra updates too)
	void processCommands(float dt, bool isHalfTick, bool isLastTick);
	bool _cmdQueuedInput = false;        // (the update's: Click Between / On Steps presses are timed)
	bool _isHalfTick = false;            // GJBaseGameLayer m_isHalfTick (+0x3798): this update is half a step
	double _cmdStepSec = 0.0;            // (the update's real-time length, for the timed presses)
	// GJBaseGameLayer::getModifiedDelta (2.2081 0x2377b0)
	double getModifiedDelta(float dt);

	// --- HUD progress bar / percentage / info label (PlayLayer::setupHasCompleted :106073-106330,
	// toggleProgressbar :91596, updateProgressbar :91503, toggleInfoLabel / updateInfoLabel :102884) ---
	ax::Sprite* _progressGroove = nullptr;   // +11844 slidergroove2
	ax::Sprite* _progressFill = nullptr;     // +11848 sliderBar2, player colour 1
	float _progressWidth = 0.f;              // +11852 groove width - 4
	float _progressHeight = 8.f;             // +11856
	ax::Label* _infoLabel = nullptr;         // +12036 chatFont, top-left
	bool _decimalPercent = false;            // +11840 gv 0126
	int _taps = 0;                           // +10704 presses this attempt
	bool _jumping = false;                   // +0x3088 m_jumping: handleButton sets it on a jump press (GD reads it nowhere)
	float levelLength() const;               // +10944: max(last object x + 340, screen right + 300)
	float getCurrentPercent() const;         // :0-100
	void toggleProgressbar();
	void relayoutForWindow();   // the window was resized (WindowLayout)
	void updateProgressbar();
	void toggleInfoLabel();
	void updateInfoLabel();

	// Player y (GD centre) at which the floor / ceiling band clamps a non-cube player (checkCollisions, spider teleport)
	float bandFloorPosY(PlayerObject* player);
	// Spider band bottom (GD y), fixed when the portal is taken: GD's band edges come from the portal
	// (getMinPortalY / getMaxPortalY), not from the eased camera
	float _spiderBandBottom = 90.f;
	float _bandBottom = 90.f, _bandHeight = 300.f;   // the fly band of the last mode portal (GD coords)
	float bandCeilPosY(PlayerObject* player);
	// GD spiderTestJumpInternal: the player position Y the
	// spider teleports to (nearest surface in the new fall direction, else the band edge).
	float spiderTeleportY(PlayerObject* player);
	// GJBaseGameLayer::staticObjectsInRect (IDA :419454): the solids, breakables and slopes whose GD rect meets `r` (GD
	// space) - the platformer squeeze escape's probe (PlayerObject::platformerSqueezeEscape)
	void staticSolidsInRect(const ax::Rect& r, std::vector<GameObject*>& out);
	// Collision boxes for the player's current mode (wave 10, spider 27, else 30) at its position.
	void updatePlayerBounds(PlayerObject* player);

	// dt?
	int checkCollisions(PlayerObject* player, float delta, bool ignoreDamage);   // GJBaseGameLayer::checkCollisions
	// GJBaseGameLayer::collisionCheckObjects: one collision cell of checkCollisions' walk (PlayLayer.cpp), with the walk's
	// lists in _collisionWalk while it runs (died: a slope killed the player - checkCollisions returns)
	void collisionCheckObjects(PlayerObject* player, std::vector<GameObject*>* sectionObjects, int objectCount, float dt);
	struct CollisionWalk
	{
		std::vector<GameObject*>* solids;
		std::vector<GameObject*>* hazards;
		ax::Rect* outerBounds;
		bool died = false;
	};
	CollisionWalk* _collisionWalk = nullptr;
	void renderRect(ax::Rect rect, ax::Color32 col);

	void applyEnterEffect(GameObject* obj);
	std::vector<GameObject*> _frameList;         // updateVisibility candidates: sections around the camera + _uiObjects (reused every tick)
	// Object sleeping (updateVisibility)
	std::vector<uint32_t> _frameHotIdx;
	std::vector<uint32_t> _uiHot;   // _uiObjects' record indices
	unsigned int _sleepFrame = 0;
	uint64_t _sleepGpuMoves = 0;    // (perf log) moved-only sleepers drawn displaced by the vertex shader
	uint64_t _sleepEnterOnly = 0;
	uint64_t _sleepRecolor = 0;     // (perf log) recolour light paths
	uint64_t _sleepPose = 0;        // (perf log) pose light paths
	uint64_t _enterWhy[16] = {};   // (perf log) enter-ramp light paths
	ax::Color32 _odLBG;
	void scanSleepInputs();
	// channels whose blending flipped since the last walk (scanSleepInputs) and the arrival counter of the objects they move
	// between batches (reparentBlendFlips)
	std::vector<const SpriteColor*> _blendFlipped;
	uint32_t _blendSeq = 0;
	void reparentBlendFlips(bool useHot, size_t nCand);
	ax::Size gdObjectRectSizeUncached(GameObject* o);
	uint32_t hotChanSig(const HotObj& h) const;
	uint32_t hotComboSig(HotObj& h);
	uint64_t _sleepWakes = 0, _sleepSkips = 0, _sleepSigWakes = 0, _sleepMovedOnly = 0, _sleepAnimOnly = 0, _sleepFadeOnly = 0;
	uint64_t _sleepWhy[16] = {};
	uint64_t _bandWhy[16] = {};   // (perf log: edge-band light path verdicts at refresh, b0 = taken)
	std::vector<GameObject*> _lingerParticles;   // particle objects' systems fading out after deactivation
	std::unordered_set<ax::Node*> _shaderSnapshot;   // object-layer children at GD's last shader reparent (updateShaderLayer)
	ax::Vector<ax::Node*> _shaderSnapshotKeep;       // ...retained: a freed member's address reused by a new streak read as "old"
	void updateLingerParticles();
	void unlingerParticle(GameObject* o);
	// GJBaseGameLayer's particle pools (createParticle :458886): at most 40 systems per particle key (+10752), the rest
	// claim none until one is handed back. Claimed systems per key (pruned when detached).
	static constexpr size_t kParticlePoolSize = 40;
	std::unordered_map<std::string, std::vector<ax::RefPtr<ax::Node>>> _particlePools;
	bool claimParticleSlot(GameObject* o);
	void updateEdgeFade(GameObject* obj);
	static bool isIntrinsicDontFade(int id);
	static bool isSolidColorBlock(int id);
	bool inCameraRect(GameObject* obj);
	std::vector<uint8_t> _olBands;   // visit: each object-layer child's shader pass (0 below / 1 inside / 2 above)
	struct OlBandsKey
	{
		uint32_t epoch = 0, snapshot = 0;
		size_t count = 0;
		int minZ = 0, maxZ = 0, minL = 0;
		ax::Node* ghost1 = nullptr;
		ax::Node* ghost2 = nullptr;
		bool operator==(const OlBandsKey&) const = default;
	} _olBandsKey;
	uint32_t _shaderSnapshotVer = 0;   // bumped whenever _shaderSnapshot changes
	bool inCameraRect(GameObject* obj, const ax::Rect& view);   // view = visibleWorldRect(), hoisted out of a loop
	float _camTeleportEase = 0.f;   // GJBaseGameLayer +1016: after a key-55 teleport the camera Y eases at 30
	int addGuideArt(GameObject* obj);
	void updateLightBGColors(bool stepEffects = false);
	ax::Size gdTexRectSize(GameObject* obj);
	ax::Size gdObjectRectSize(GameObject* obj);
	void startGame();
	void stepStartDelay(float dt);
	bool _startDelayActive = false, _startDelayFirst = false;
	float _startDelayElapsed = 0.f;
	std::shared_ptr<bool> _songLoaded;   // the level song's preload finished (null: not waited for)
	float _songLoadWait = 0.f;
	bool _waitingForSong = false;   // start delay over, song still loading
	void deactivateObject(GameObject* obj);
	// GJBaseGameLayer::positionUIObjects (:444377), once per level session: lays every 3613 UI Settings trigger's target
	// groups out in screen space and marks them as UI objects (GameObject::_isUIObject)
	void positionUIObjects();
	void updateInvisibleBlock(GameObject* obj);   // PlayLayer::updateInvisibleBlock (IDA :91356)

	int sectionForPos(float x);

	void changePlayerSpeed(int speed, bool noEffects = true);
	void changeGravity(PlayerObject* player, bool gravityFlipped);
	// PlayLayer::playGravityEffect (:94033): the gravity-line sweep across the screen. flipped = the new gravity.
	void playGravityEffect(bool flipped);
	// Ring power state (RingObject::powerOnObject / updateState): one tick per physics substep.
	int _ringTick = 0;
	std::vector<GameObject*> _poweredRings;
	void powerOffUntouchedRings();
	void lightningFlash(ax::Vec2 to, ax::Color32 color);
	float _colorFlashTime = -1.f;   // the colour-flash node's clock (GJBaseGameLayer +10916)
	bool colorFlashVisible() const;
	static ax::Color32 colorFlashTransform(ax::Color32 c);
	void playSpeedParticle(float speed);
	// GJBaseGameLayer camera shake (shakeCamera :430753, applyShake :431250, countdown in update :470046): +1048 duration,
	// +1052 strength (<= 100), +1056 interval, +1064 last roll time, +1072 offset, +10976 "corners" (death: +-strength per axis).
	void shakeCamera(float duration, float strength, float interval);
	// PlayLayer glitter (init :107009-107025, toggleGlitter :87773, updateEffectPositions :91807)
	ax::ParticleSystemQuad* _glitter = nullptr;
	void toggleGlitter(bool on);
	bool _glitterEnabled = false;     // GD +12028: the level/gamemode wants glitter
	bool _bgEffectDisabled = false;   // GD +12029: a BG Effect Off trigger (1819) holds it off
	// Hide/Show Player triggers 1612/1613 -> GJBaseGameLayer::togglePlayerVisibility (:429707/:429715)
	void gdTogglePlayerVisibility(bool show);
	// BG Effect On/Off triggers 1818/1819 -> PlayLayer::toggleBGEffectVisibility (:92292)
	void gdToggleBGEffectVisibility(bool on);
	// GameObject::playDestroyObjectAnim's coin part (2.2081 0x1aa4a0): the pickup particle, the two circle waves and the copy
	// that flies off spinning on the collected-before frames when hasUniqueCoin (queried live)
	void playCoinDestroyAnim(GameObject* coin);
	void playGlassDestroyAnim(GameObject* obj);   // (a breakable block 143's: glassDestroy01)
	GDParticleSystem* spawnParticle(const char* plist, int zOrder, int positionType, ax::Vec2 position);
	// GJBaseGameLayer::hasUniqueCoin (0x216700): the coin was collected before (GameStatsManager::hasUniqueCoin by level type)
	bool hasUniqueCoin(GameObject* coin);
	// GJBaseGameLayer::pickupItem (0x2161b0): a coin picked up on this run (m_pickedUpItems by coin index; processItems
	// stores it when the level is completed)
	void pickupItem(GameObject* item);
	// end portal + level-complete sequence (EndPortalObject :325715-326380, playEndAnimationToPos :89666,
	// levelComplete :92580, showCompleteEffect :88807, showCompleteText :88523, spawnFirework :87191)
	ax::Node* _endPortal = nullptr;
	ax::ParticleSystemQuad* _endPortalParticle = nullptr;
	ax::Sprite* _endPortalBar = nullptr;
	bool _endPortalPlaced = false;
	bool _playerLocked = false;
	// end flight camera: updateStaticCameraPos(pos, staticY, 1.2 s, EaseInOut 1.8) (PC 0x3abbd2) tweens the
	// static camera centre Y to the portal; it stays static afterwards. +388 / tween 0xB.
	bool _endCamStatic = false;
	bool _endCamTweening = false;
	float _endCamFrom = 0.f, _endCamTo = 0.f, _endCamElapsed = 0.f;   // camera centre Y values
	float _camLastTargetX = 0.f;                                      // updateCamera +352 (previous X target)
	ax::Vec2 _lockedPrevPos{0.f, 0.f};
	// Lock to Camera (move keys 141/142): updateCameraBGArt keeps oldCentre - newCentre of the zoom-corrected camera
	// centre; update hands its negation to the next tick's moves. Unset after a reset.
	ax::Vec2 _camCentrePrev{0.f, 0.f}, _camLockDelta{0.f, 0.f};
	bool _camCentreHave = false;                                // player 1 position at the last locked tick
	void createEndPortal();
	// mirror portals (GJBaseGameLayer::toggleFlipped :449092, screenFlipObject :~95580, updateCamera flip
	// direction :450596-450608, flipFinished :433152): +860 target, +864 flip value, +10924 direction
	bool _flipped = false;
	float _flipValue = 0.f, _flipDir = 1.f;
	bool _flipTweening = false;
	float _flipFrom = 0.f, _flipTo = 0.f, _flipTime = 0.f;
	bool _flipRestore = false;   // +10948: restore every object's own flips/rotation once
	void toggleFlipped(bool on, bool instant = false);   // GJBaseGameLayer::toggleFlipped(flip, noEffects)
	// dual / solo portals (GJBaseGameLayer::toggleDualMode :462616-462705)
	bool _hasDualPortal = false;          // +848 set
	ax::Vec2 _dualPortalPos{0.f, 0.f};
	bool _hasCameraPortal = false;        // +844 (processCameraObject)
	ax::Vec2 _cameraPortalPos{0.f, 0.f};
	void toggleDualMode(bool on, GameObject* portal, PlayerObject* player, bool noEffects);
	// portal camera settings (GJBaseGameLayer::updateCameraMode :451188; reset in resetCamera :451335-451340)
	bool _freeCameraMode = false;   // +689: no ground band, no fly-band bounds, free Y follow
	bool _camNoGridSnap = false;    // +690: band bottom not floored to 30
	float _camPadding = 0.5f;       // +620 (float 155): free-follow dead zone factor, 0..1
	float _camEasing = 10.f;        // +624 (float 156): free-follow Y easing, 1..40
	void updateCameraMode(GameObject* portal);
	// teleport portals / orb / trigger (GJBaseGameLayer::teleportPlayer :462274-462489)
	GameObject* spawnLinkedObject(GameObject* src, int id, const char* frame);
	void addPortalExtras(GameObject* obj);
	// PlayLayer::addObject (2.2081 0x3add70): the slope direction and the portal extras, once per level object (the
	// sections, groups and start positions are filed while loading)
	void addObject(GameObject* obj) override;
	void addToGroups(GameObject* obj, bool duplicateTrigger);
	void addToSection(GameObject* obj);
	void createPlayer();
	int _ballFrame = 0;   // PlayLayer +11824: rod ball style 1..3, random per PlayLayer (init :107006)
	GameObject* getPortalTarget(GameObject* portal);
	void teleportPlayer(GameObject* portal, PlayerObject* player);
	// GJBaseGameLayer::destroyObject (0x216090): a coin is collected for the attempt and hidden with its glow and idle
	// particle, a breakable block destroyed; then GameObject::playDestroyObjectAnim
	void destroyObject(GameObject* obj);
	void collectObject(GameObject* obj);   // collectibles (type 30): pickup effects + destroy
	void playCollectibleDestroyAnim(GameObject* obj);   // GameObject::playDestroyObjectAnim's type-30 copy flight
	std::map<std::pair<int, int>, ax::Vec2> _pickupRand;   // GJBaseGameLayer +0x3010: (rx, ry) per item position
	void updateTextLabels();              // TextGameObject 914 / LabelGameObject 1615 BMFont labels
	// GJBaseGameLayer::updateSpecialLabels (IDA :446203): the counters with a special id - from resetLevelVariables and,
	// in platformer, every frame (GJBaseGameLayer::update 2.2081 :157154)
	void updateSpecialLabels();
	// GJBaseGameLayer::updatePlatformerTime (IDA :446122, 2.2081 0x2396c0): the HUD time (updateTimeLabel) and the -1 labels
	void updatePlatformerTime();
	// PlayLayer::updateTimeLabel (IDA :87024, 2.2081 0x3b2560): the percentage label carries the platformer time
	void updateTimeLabel(int seconds, int centis, bool decimals);
	int _specialPoints = -1;   // +11308: the points the -2 labels last showed
	// GameToolbox::pointsToString (IDA): |points| >= 1000 gets a ',' every three digits from the right, then the '-'
	static std::string pointsToString(int points);
	static std::string timerLabelText(double t, bool secondsOnly);   // GJBaseGameLayer::updateTimerLabels' text
	std::vector<GameObject*> _textObjects;
	void showHint();
	// PlayLayer::showNewBest(newReward, orbs, diamonds, demonKey, noRetry, noTitle) (:88991-89587)
	void showNewBest(bool newReward, int orbs, int diamonds, bool demonKey, bool noRetry, bool noTitle);
	bool _hintShown = false;           // +11841
	void checkCameraLimitAfterTeleport(PlayerObject* player, float margin);
	void lightningFlash(ax::Vec2 from, ax::Vec2 to, ax::Color32 color, float width, float duration, int displacement,
									bool flash, float opacity);
	using BaseGameLayer::init;
	bool _colorFlashNoBlink = false;   // displacement != 0: Delay(0.08) -> Hide, no CCBlink
	uint32_t _portalRandSeed = 0;      // qword_A9C810 (getPortalTarget's LCG)
	ax::Color32 _beastGlowColor{255, 255, 255};
	double _animClock = 0.0;           // GJBaseGameLayer +792: the frame-animation clock
	bool _camSnapNext = false;         // +1368/+1369: the next camera update snaps (factor 1)

	// GD camera (updateCamera :449342), _cf[i] = slot i (byte offset / 4): 82 zoom, 83 target zoom, 84/85 offset, 96/97 static pos,
	// 98/99 its target, 118/119 static on, 145/147 gameplay offset, 156 easing, 164 last zoom, 177/178 angle, 213/214 pos, 226-229 edges
	float _cf[260] = {};
	bool _cb576 = false, _cb584 = false, _cb592 = false, _cb688 = false, _cb1036 = false, _cb1037 = false;
	bool _cb1368 = false, _cb1369 = false;
	// GJGameState tweens (tweenValue :448905, updateTweenActions :451654, GJValueTween::step): one per id, the value
	// written to the slot updateTweenAction (:417615) maps the id to
	struct GDTween { float from, to, dur, elapsed, value; int ease; float rate; bool done; };
	std::map<unsigned, GDTween> _gdTweens;
	void gdTweenValue(float from, float to, unsigned id, float dur, int ease, float rate);
	void gdStopTween(unsigned id);
	void gdUpdateTweens(float dt);
	float* gdTweenSlot(unsigned id);
	static float gdEasedValue(float t, int ease, float rate);   // GameToolbox::getEasedValue (:44226)
	void gdUpdateCamera(float a2);                               // GJBaseGameLayer::updateCamera (:449342)
	void gdResetCamera();                                        // resetCamera (:451326 region)
	void gdUpdateStaticCameraPos(ax::Vec2 pos, bool x, bool y, bool noTween, float dur, int ease, float rate);   // :450937
	void gdUpdateStaticCameraPosToGroup(int group, bool x, bool y, bool follow, float followEasing, float dur, int ease,
										float rate, bool smooth, float velMod);   // :451473
	void gdExitStaticCamera(bool x, bool y, float dur, int ease, float rate, bool smooth, float velMod, bool instant);   // :451385
	void gdResetStaticCamera(bool x, bool y);                    // :448856
	void gdUpdateZoom(float zoom, float dur, int ease, float rate);           // :451250
	void gdUpdateCameraOffsetX(float v, float dur, int ease, float rate);     // :449227
	void gdUpdateCameraOffsetY(float v, float dur, int ease, float rate);     // :449265
	void gdUpdateScreenRotation(float deg, bool add, bool snap, float dur, int ease, float rate);   // :449176
	void gdUpdateCameraEdge(int dir, int group) { if (dir >= 1 && dir <= 4) _cf[225 + dir] = (float)group; }   // :429901
	float gdCameraEdgeValue(int dir);                            // :429937
	float cameraZoom() const { return _cf[82] > 0.f ? _cf[82] : 1.f; }
	ax::Vec2 cameraPosition() const { return m_obCamPos; }   // GJGameState camera position (layer +0x410)
	float cameraAngle() const { return _cf[177]; }
	ax::Vec2 _lastGroundedPosCam;
	bool _camRotated = false;
	ax::Rect visibleWorldRect() const;   // the player's +2076 (lastGroundedPos), for the zoom floor pin
	// +10957 "reset from start" and +10958 = its copy for the running attempt: a fresh attempt keeps the camera's left
	// edge at 15 (updateCamera :449614) and skips the spawn blink; a respawn after a death does neither
	bool _resetFromStart = true;
	bool _freshStart = true;
	void playExitDualEffect(PlayerObject* p);
	float groundHeightFor(PlayerGamemode m, PlayerObject* player) const;
	void updateDualGround(PlayerGamemode m, bool modePortal, ax::Vec2 portalPos, PlayerObject* player);
	void flipGravityShared(PlayerObject* player, bool flip, bool noEffects);   // GJBaseGameLayer::flipGravity
	void checkRepellPlayer();
	void updateFlip(float dt);
	void screenFlipObject(GameObject* obj);
	void applyPlayerScreenFlip();
	void restorePlayerScreenFlip();
	struct FlipSaved { bool active = false; ax::Vec2 pos; float scaleX = 1.f, rotation = 0.f; bool mirrored = false; };
	FlipSaved _flipSaved[2];
	bool isFlipping() const { return _flipValue != 0.f && _flipValue != 1.f; }
	void updateEndPortal();
	// PlayLayer::getEndPosition (2.2091, inlined in levelComplete 0x5070ca): the end portal's position in a classic
	// level not ended by an End trigger (+0x3cd8), else +0x3ccc (playPlatformerEndAnimationToPos' target)
	ax::Vec2 getEndPosition() const;
	ax::Vec2 endPortalPosition() const;   // the portal (checkForEnd measures from it alone, 2.2091 0x513e60)
	void playEndAnimationToPos(ax::Vec2 pos);
	// PlayLayer::activatePlatformerEndTrigger (:93034): the End trigger (3600) of any level, unless the player is dead or
	// the level already ending; remapKeys = the firing spawn chain's (the caller spawns the target group with them)
	bool canActivatePlatformerEnd() const;
	void activatePlatformerEndTrigger(EffectGameObject* trigger, const std::vector<int>& remapKeys);
	// PlayLayer::playPlatformerEndAnimationToPos (:92922): each player locked and flown (1 s Bezier + RotateBy, EaseIn
	// 1.8) to `pos` unless 487 Instant; levelComplete after player 1's flight
	void playPlatformerEndAnimationToPos(ax::Vec2 pos, bool instant);
	EffectGameObject* _platformerEndTrigger = nullptr;   // +12120
	ax::Vec2 _platformerEndPos{0.f, 0.f};                  // +12112
	// Options trigger 2899 key 161: hide / show the ground (GJBaseGameLayer vtable+664)
	void setGroundHidden(bool hidden);
	bool _groundShown = true;   // GJGroundLayer +0x1c9 (both layers), reset to shown by resetLevelVariables
	void levelComplete();
	void updateAttempts();
	void checkForEnd();
	void showCompleteEffect();
	void spawnEndCircle();
	void spawnFirework();
	// "Attempt N" (setupHasCompleted :106298, updateAttempts :92437)
	ax::Label* _attemptLabel = nullptr;
	// +0x3920 m_doNot: gv 0095 "Do Not..." as PlayLayer::init (2.2081 0x3a5b00) read it - the attempt label upside down
	// (setupHasCompleted :106301), the death taunts (showNewBest), the flipped level-complete text (EndLevelLayer)
	bool _doNot = false;
	// PlayLayer +0x37bf (2.2081): Options trigger 2899 key 532 "Hide Attempts" (toggleHideAttempts 0x3b37c0). Never reset
	// per attempt; resetLevel re-applies it to the label (0x3b9d..: hidden while set).
	bool _hideAttempts = false;
	void toggleHideAttempts(bool hide);
	bool attemptLabelShown(int attempts);
	void stopCameraShake() { _shakeDuration = 0.f; _shakeCorners = false; }
	float _shakeDuration = 0.f, _shakeStrength = 0.f, _shakeInterval = 0.f;
	double _shakeLast = 0.0, _shakeClock = 0.0;
	bool _shakeCorners = false;
	ax::Vec2 _shakeOffset{0.f, 0.f};
	ax::Vector<ax::Node*> _gravityEffectPool;   // GD this+11872 (4 GravityEffectSprites, 2 on low-end)
	int _gravityEffectIdx = 0;                   // GD this+11868 (next pool slot)
	int _gravityEffectActive = 0;                // GD this+11864 (running sweeps, capped at pool size)
	// GJBaseGameLayer::init (2.2081 :139276-139287): +0x8c0, an invisible node bobbing 0 -> -3 -> 0 (two 0.6 s MoveBys,
	// EaseInOut 1.5, forever) whose y every collectible hovers by (updateInteractiveHover)
	ax::Node* _hoverNode = nullptr;

	void incrementTime();

	ax::Color32 getLightBG();

	// this frame's music beat amplitude (0.1 at rest .. 1.1 cap): the wave-trail pulse and pulsing objects' scale
	float getAudioScale() const { return _audioScaleFrame; }

	// Left edge of the camera in level coordinates — the wave trail culls points behind it.
	float getCameraLeftX() const { return m_obCamPos.x; }

	// PlayLayer::scene (2.2091 0x503930); the one-argument form picks dontCreateObjects for a menu entry
	static ax::Scene* scene(GJGameLevel* level, bool useReplay, bool dontCreateObjects);
	static ax::Scene* scene(GJGameLevel* level);

	static PlayLayer* getInstance();

	// GD's PlayLayer never moves (GJBaseGameLayer::updateCamera moves and zooms m_objectLayer only), so a node added to it
	// is in screen space. This layer IS the camera here, so those children take its camera transform back off (visit).
	std::vector<ax::RefPtr<ax::Node>> _screenChildren;
	using ax::Layer::addChild;
	void addChild(ax::Node* child, int localZOrder, int tag) override;
	void addChild(ax::Node* child, int localZOrder, std::string_view name) override;

};