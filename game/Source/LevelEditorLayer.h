// GD 2.2091's LevelEditorLayer. The editor is a PlayLayer frozen in _editorView; each object also has a gdobj::GDObj (editor/GDObjectCode.h)
// the level string is written from. A playtest runs that string in a second layer, driven by EditorUI via GD's +0x89c states (0 edit, 1 run, 2 pause).
#pragma once

#include "PlayLayer.h"
#include "axmol/2d/Menu.h"
#include <map>
#include <memory>
#include <set>
#include <unordered_map>

namespace gdobj { struct GDObj; struct GDLevelSettings; }
class EditorUI;
class OBB2D;

// GD's UndoCommand (the UndoObject command +0x40)
enum class EditorUndoCommand { Delete = 1, New = 2, Paste = 3, DeleteMulti = 4, Transform = 5, Select = 6 };

// One level object = GD's GameObject: `gd` holds its 2.2091 bytes at GD's offsets, `nodes` what PlayLayer drew for it.
// A removed entry is kept for undo (re-added with a new uniqueID, handleAction 0x3f2580); only its nodes go.
struct EditorObjectEntry
{
	int handle = 0;                        // stable (never reused)
	std::unique_ptr<gdobj::GDObj> gd;
	std::vector<GameObject*> nodes;
	ax::Label* label = nullptr;            // GameObject +0x?: updateObjectLabel's number
	float labelOffsetY = 0.f;
	bool live = false;                     // in the level (its section, m_objects); false = removed, kept for undo
	EditorObjectEntry* twin = nullptr;     // the same object in a paused playtest's game layer (edits go to both)
	ax::Color32 selectColor{0, 255, 0, 255};   // GameObject::selectObject's colour while +0x475 is set
	GameObject* main() const { return nodes.empty() ? nullptr : nodes[0]; }
	int uniqueID() const;                  // +0x39c m_uniqueID
	int id() const;                        // +0x40c m_objectID
	int objectType() const;                // +0x3a0 (getType, vtable +0x670)
	ax::Vec2 getPosition() const;          // CCNode +0x4c
	float getRotation() const;             // CCNode::getRotation = m_fRotationX (+0x38)
	float getRotationX() const;            // +0x38
	float getRotationY() const;            // +0x3c
	bool isFlipX() const;                  // +0x2c9 (vtable +0x4f8)
	bool isFlipY() const;                  // +0x2ca (+0x500)
	// getRScaleX / Y (vtable +0x520 / +0x528, 0x2957b0): getScaleX x (flipped ? -1 : 1), i.e. m_scaleX (+0x488)
	float getRScaleX() const;
	float getRScaleY() const;
	bool isSelected() const;               // +0x475
	~EditorObjectEntry();
};
using EdObj = EditorObjectEntry;

// GD's GameObjectCopy (create 0x409e20, resetObject 0x409f20): an object's transform for a Transform undo
struct EditorObjectCopy
{
	EdObj* obj = nullptr;                  // +0x38
	ax::Vec2 position;                     // +0x40 getPosition
	float rotationX = 0.f, rotationY = 0.f;   // +0x48 / +0x4c getRotationX / Y
	bool flipX = false, flipY = false;     // +0x50 / +0x51
	float scaleX = 1.f, scaleY = 1.f;      // +0x54 / +0x58 m_scaleX / m_scaleY (+0x488 / +0x48c)
	static EditorObjectCopy create(EdObj* obj);
};

// GD's UndoObject (0xa0 bytes): +0x38 GameObjectCopy, +0x40 command, +0x48 array, +0x50 chained, +0x51.. the
// GJTransformControl's state
struct EditorUndoObject
{
	EditorUndoCommand command = EditorUndoCommand::Delete;   // +0x40
	bool hasCopy = false;                  // +0x38 non-null
	EditorObjectCopy copy;
	bool hasArray = false;                 // +0x48 non-null
	std::vector<EditorObjectCopy> copies;  // (Transform)
	std::vector<EdObj*> objects;           // (Paste / DeleteMulti / Select)
	bool chained = false;                  // +0x50
	bool transformState = false;           // +0x51
	std::shared_ptr<void> transform;       // +0x54 (EditorUI::TransformUndo: the GJTransformControl's state)
};
using EditorUndoPtr = std::shared_ptr<EditorUndoObject>;

class LevelEditorLayer : public PlayLayer {
public:
	// GD's create(level) = create(level, 0)
	bool init(GJGameLevel* level);
	// LevelEditorLayer::init (2.2091 0x3ed8e0)
	bool init(GJGameLevel* level, bool noUI);

	static ax::Scene* scene(GJGameLevel* level);
	static LevelEditorLayer* create(GJGameLevel* level);
	// the playtest's layer (onPlaytest): the editor's level string played in an editor-flagged layer
	static LevelEditorLayer* createPlaytest(GJGameLevel* level, LevelEditorLayer* editor);

	void onKeyPressed(ax::EventKeyboard::KeyCode keyCode, ax::Event* event) override;
	void onKeyReleased(ax::EventKeyboard::KeyCode keyCode, ax::Event* event) override;

	void resetLevel() override;
	void updateCamera(float dt) override;
	void onEnter() override;
	void onExit() override;
	void updateGame(float delta) override;
	void destroyPlayer(PlayerObject* player, GameObject* object) override;
	void playerCrashed(PlayerObject* player, GameObject* object) override;
	void showCompleteText() override;
	bool debugDrawEnabled() override;                 // vtable +0x488: +0x3888 (gv 0045)
	bool hitboxTrailEnabled() override;               // 0x406b90: +0x388b (gv 0215)
	void recordClick() override;                      // +0x3b10: player 1's position
	std::vector<ax::Vec2> _clickPoints;               // +0x3b10
	void updateObjectLabel(EditorObjectEntry& e);     // 0x3f4650
	void placeObjectLabel(EditorObjectEntry& e);
	bool _labelsDone = false;
	void updateHiddenObjects();                       // LevelEditorLayer::updateVisibility's hide test (gv 0121, gv 0209)

	// objects (2.2091 RVAs). LevelEditorLayer::createObject (0x3f0820): new object at GD position `pos` (y includes the ground's 90), on the
	// current editor layer (+0x3a12 unless -1), filed in its section and m_objects; unless noUndo a New UndoObject
	EdObj* createObject(int id, ax::Vec2 pos, bool noUndo);
	// LevelEditorLayer::removeObject (0x3f21b0): unless noUndo a Delete UndoObject; deactivated, out of its section,
	// removeSpecial. (The object is kept: an undo re-adds it.)
	void removeObject(EdObj* obj, bool noUndo);
	// GameObject::deactivateObject(true) (vtable +0x488, 0x28dd80) as the editor uses it: the object is drawn no more
	void deactivateEditorObject(EdObj* obj);
	// the counterpart when an undo re-adds a removed object (GD's object is still there; OpenDash draws it again)
	void reactivateEditorObject(EdObj* obj);
	// addSpecial (0x3f4b80) / removeSpecial (0x3f5290): m_objects (+0xdd0), the object count (+0x3a50 - +0x3a54, the
	// two halves re-randomised each time: rand() / 32767 * 1000), the user-coin count (1329: +0x39dc - +0x39e0)
	void addSpecial(EdObj* obj);
	void removeSpecial(EdObj* obj);
	// addToSection (vtable +0x4a8) / removeObjectFromSection / updateObjectSection (0x3fe460): the 2D section grid
	// (+0x3698: x = (int)(m_positionX * 0.01), y = (int)(m_positionY * +0x37a4))
	void addToSection(EdObj* obj);
	void removeObjectFromSection(EdObj* obj);
	void updateObjectSection(EdObj* obj);
	// objectAtPosition (0x3f11f0) / objectsAtPosition (0x3f15a0) / objectsInRect (0x3f1db0): the sections x/y -1..+1 around
	// the point; objects on the current editor layer, not locked, whose getObjectRect (or OBB when turned) holds the point
	EdObj* objectAtPosition(ax::Vec2 pos);
	std::vector<EdObj*> objectsAtPosition(ax::Vec2 pos);
	std::vector<EdObj*> objectsInRect(ax::Rect rect, bool ignoreLayer);
	// LevelEditorLayer::getObjectRect (0x3f1960); sets _obbUsed (+0x3a35) and _objectOBB (+0x3a18) for a turned object
	ax::Rect getObjectRect(EdObj* obj);
	// 0x3f4350: the object on the current editor layer (and, with checkLocked, neither of its layers locked)
	bool isObjectOnLayer(EdObj* obj, bool checkLocked) const;
	// typeExistsAtPosition (0x3f0bf0): an object of `id` with this rotation and flips already at exactly `pos`
	bool typeExistsAtPosition(int id, ax::Vec2 pos, bool flipX, bool flipY, float rotation);
	// LevelEditorLayer::getLevelString (0x3f30a0): byte-exact GD (gdobj::levelString)
	std::string getLevelString();
	// the 2.2091 save (0x3ff1f0 + updateLevelInfo 0x3ff620): the level's string and info, then LocalLevelManager's save
	bool saveLevel();
	void updateLevelInfo();                           // 0x3ff620
	bool canAutoSave();                               // FUN_1404089f0
	std::string levelFileData(const std::string& str);// FUN_140408ee0
	void autoSaveLevel();                             // FUN_1404091d0
	void autoBackupLevel();                           // FUN_140409620
	void updateAutoSave(float dt);                    // FUN_140408b10
	float _autoSaveTimer = 0.f;                       // +0x3dc0
	std::string _autoSaveString;                      // +0x3dc8
	std::string _autoBackupString;                    // +0x3de8
	// GD's last object x (getLastObjectX 0x3fd290): the furthest object's x
	float getLastObjectX();
	float levelTime(int* lengthKey = nullptr);
	float timeAtX(float x);                           // timeForPos (the level speed and the speed portals before x)
	int songIDCount();
	std::string songIDString();                       // getSongIDs 0x3f3600
	std::string sfxIDString();                        // getSFXIDs 0x3f4040
	void updateLevelFont(int index);                  // 0x3fd9c0
	void levelSettingsUpdated();                      // 0x3ef860
	void setGroundArt(int id, int line);              // GJBaseGameLayer::createGroundLayer with the line
	void syncColorChannel(int channel);               // the live channel from the settings' ColorAction
	bool isPlatformerLevel() const;                   // kA22 (+0x155)
	float _timeSpeed = 1.f;                           // +0x3560 (the pause screen's Time slider)
	float _musicSpeed = 1.f;                          // +0x3564
	void updateOptions();                             // 0x3eef70
	void removeAllObjectsOfType(int id);              // 0x3f22f0
	void drawGridLines(LevelEditorLayer* ed, float x0, float y0, float x1, float y1, float top);   // DrawGridLayer::draw
	void loadTimeMarkers();                           // DrawGridLayer::loadTimeMarkers 0x40a3a0
	float xForTime(float time);
	void startEditorMusic(float time);
	void stopEditorMusic();                           // (EditorUI::onPlayback's stop: GJBaseGameLayer::pauseAudio + stopAllEffects)
	float editorMusicElapsed() const;                 // FMODAudioEngine::getMusicTimeMS from where it started
	void fileGridObject(EdObj* obj, bool add);
	void setEditorBackgroundVisible(bool visible);    // +0x10e0
	bool portalBandMode() const;                      // the player's ship / ball / bird / dart / robot-free tests of draw
	std::vector<EdObj*> _gridEffects, _gridGuides, _gridDurations, _gridAudioLines;
	std::vector<std::pair<float, float>> _timeMarkers;   // +0x238: x, type
	std::string _markersString;                       // +0x210
	bool _sortEffects = false;                        // +0x204
	bool _updateTimeMarkers = false;                  // +0x278
	float _playbackX = 0.f, _playbackY = 0.f;         // DrawGridLayer +0x1d8.. the music line
	float _startLineX = 0.f, _startLineY = 0.f;       // +0x3ba8 / +0x3bac
	void setEditorGroundVisible(bool visible);        // EditorUI 0x1f8440 tag 5 (+0x3598, +0x10f0)
	void addKeyframe(EdObj* obj);                     // 0x401340
	void updateKeyframeOrder(int group);              // GJBaseGameLayer::updateKeyframeOrder
	int _currentKeyframeGroup = 0;                    // +0x3cbc
	int _nextKeyframeGroup = 1;                       // +0x3638
	std::map<int, std::vector<EdObj*>> _stickyGroups; // +0x10a0
	int _stickyCounter = 0;                           // +0x10a8
	std::unordered_map<int, int> _stickyRemoved;      // +0x37b0 (uniqueID -> its group)
	void groupStickyObjects(const std::vector<EdObj*>& objs);     // 0x32d310
	void ungroupStickyObjects(const std::vector<EdObj*>& objs);   // 0x32d430
	EdObj* _traceIn = nullptr;                        // +0x3ca8
	EdObj* _traceOut = nullptr;                       // +0x3cb0
	ax::Vec2 _savedPositions[10];                     // +0x3b90
	void updateEditorDebugDraw();                     // updateDebugDraw 0x406bd0 (editor/EditorDebugDraw.cpp)
	void updateTraceDraw(const ax::Rect& view, float radius);   // its trace in / out part (FUN_140403620 + FUN_140406240)
	void updatePreviewParticle(EdObj* obj);           // 0x4011a0
	void updatePreviewParticles();                    // 0x401090
	void updatePreviewAnims();                        // 0x400e80
	void updateEditorMode();                          // 0x3fa010
	void updateDeathMarkers();                        // 0x3f5a70
	void setDeathMarkerLabels(bool visible);          // EditorUI 0x1f8440 tag 0x13
	std::unique_ptr<gdobj::GDObj> _copiedState;       // +0x39b8
	// the group parents (editor/EditorGroups.cpp)
	std::map<int, std::vector<EdObj*>> _groupParents; // +0xf80: group -> its parent objects, [0] = the main one
	std::map<int, std::vector<int>> _parentGroupsOf;  // +0xf88: uniqueID -> groups
	std::map<int, std::vector<int>> _savedParentGroups;   // +0xf90: a removed object's groups
	std::map<int, std::set<int>> _savedMainGroups;    // +0xfd8: its main ones
	std::set<int> _removedMainGroups;                 // +0x1018
	std::set<int> _pasteParents;                      // +0xf98
	void addGroupParent(EdObj* obj, int group);       // FUN_14032c3a0
	void setGroupParent(EdObj* obj, int group);       // 0x32c4d0
	void removeGroupParent(EdObj* obj, int group);    // 0x32c5a0
	void storeGroupParents(EdObj* obj);               // FUN_14032c6a0
	void restoreGroupParents(EdObj* obj);             // FUN_14032c9d0
	void loadGroupParents(EdObj* obj);                // FUN_14032ceb0
	void syncParentString(EdObj* obj);                // FUN_14032ccd0
	void beginPasteParents();
	void endPasteParents();
	void editorRemoveFromGroup(EdObj* obj, int group);   // 0x3fd4a0
	void resetToggledGroupsAndObjects();              // 0x3fcf50
	int nextFreeEditorLayer();                        // FUN_1403f8ac0
	int nextFreeOrderChannel();                       // FUN_1403f8850
	int getNextColorChannel();                        // 0x3f98e0
	void breakApartTextObject(EdObj* obj);            // 0x3fdf10
	bool tryUpdateSpeedObject(EdObj* obj, bool remove);   // 0x3f5820
	EdObj* _playbackObject = nullptr;                 // +0x3ca0 (Edit Group's Playback toggle)
	bool _sortTriggersDirty = false;                  // +0x39f8
	bool _speedObjectsDirty = false;                  // EditorUI / DrawGridLayer +0x395
	int _lockedLayerCount = 0;                        // +0x3b88
	bool _ldmDirty = false;                           // +0x3d32
	bool _ignoreDamage = false;                       // +0x8a2 (gv 0009)
	bool _showHitboxes = false;                       // +0x3888 (gv 0045)
	bool _previewMode = false;                        // +0x3a69 (gv 0036)
	bool _drawTriggerBoxes = false;                   // +0x3940 (gv 0044)
	bool _smoothFix = false;                          // +0x3951 (gv 0102, read once by init)
	bool _previewParticles = false;                   // +0x394c (gv 0117)
	bool _previewAnims = false;                       // +0x394d (gv 0118)
	bool _forceHideParticleIcons = false;             // +0x3950
	bool _hideParticleIcons = false;                  // +0x394f (+0x3950 or gv 0137)
	std::vector<EdObj*> _cameraGuides;                // +0x3990 (id 2016)
	std::vector<EdObj*> _particleObjects;             // +0x3998 (id 2065)
	std::vector<EdObj*> _keyframeObjects;             // +0x39a0 (id 3032)
	std::map<int, std::vector<EdObj*>> _keyframeGroups;   // +0x3630: keyframe group -> keys in order
	int sfxIDCount();

	EdObj* entryForNode(GameObject* node) const;      // the object a drawn node belongs to (null: not a level object)
	std::string objectSaveString(EdObj* obj);         // getSaveString (the object's copy string)
	// GameObject::setPosition (vtable +0xb8, 0x294d10) on the object: its node position (+0x4c), the drawn nodes moved
	void setObjectPosition(EdObj* obj, ax::Vec2 pos);
	// the object's data changed in a way only a rebuild shows (rotation, scale, flip, keys): its nodes are made again
	void refreshObjectNodes(EdObj* obj);
	// GameObject::updateObjectEditorColor (0x29e1f0) / selectObject(ccColor3B) (vtable +0x560, 0x29dda0): the drawn
	// colour back to the channels' / the select colour
	void updateObjectEditorColor(EdObj* obj);
	void selectObjectColor(EdObj* obj, ax::Color32 color);
	// an object from a save string (paste), filed like createObjectsFromString's: null if GD makes none
	EdObj* addObjectFromString(const std::string& str);
	const std::vector<EdObj*>& objects() const { return _objects; }   // +0xdd0 m_objects
	int objectCount() const { return _objectCountA - _objectCountB; }   // +0x3a50 - +0x3a54

	// undo (+0x3a40 m_undoObjects / +0x3a48 m_redoObjects), as every GD caller writes inline: redo list cleared, oldest undo dropped
	// at 200 (1000 with +0x3947), object appended
	void pushUndo(EditorUndoPtr undo);
	// UndoObject::create (0x1a8d40 init + command) / createWithObject / createWithArray
	static EditorUndoPtr makeUndo(EditorUndoCommand cmd);
	static EditorUndoPtr makeUndoWithObject(EdObj* obj, EditorUndoCommand cmd);   // +0x38 = GameObjectCopy(obj)
	static EditorUndoPtr makeUndoWithArray(const std::vector<EdObj*>& objs, EditorUndoCommand cmd);
	// undoLastAction (0x3f3020) / redoLastAction (0x3f2fa0) -> handleAction (0x3f2580)
	void undoLastAction();
	void redoLastAction();
	void handleAction(bool undo, std::vector<EditorUndoPtr>& list);
	std::vector<EditorUndoPtr> _undoObjects;
	std::vector<EditorUndoPtr> _redoObjects;
	bool _increaseMaxUndo = false;                    // +0x3947 (gv 0013 "Increase max undo": 1000, else 200)

	// --- the editor's camera: GD moves / scales its object layer (+0x10c8); OpenDash's layer is the camera ---------------
	ax::Vec2 gameLayerPosition() const;
	void setGameLayerPosition(ax::Vec2 p);
	float gameLayerScale() const;
	void setGameLayerScale(float z);
	ax::Vec2 toGameLayer(ax::Vec2 screen) const;      // convertToNodeSpace(game layer, screen point)
	ax::Vec2 fromGameLayer(ax::Vec2 world) const;     // convertToWorldSpace
	int sectionCount() const { return (int)_sectionObjects.size(); }

	EditorUI* _editorUI = nullptr;                    // +0x3a38 m_editorUI
	short _currentLayer = -1;                         // +0x3a12 m_currentLayer
	std::vector<bool> _lockedLayers = std::vector<bool>(10000, false);   // +0x3b68 (k91)
	std::string _savedLevelString;                    // +0x3a70: the string as loaded / last saved
	double _editorTime = 0.0;                         // +0x3c20 (k80 seconds, added on save)
	bool _updateTriggersFlag = true;                  // +0x39d9 (set by LevelEditorLayer::init and the popups' onClose)
	int _coinCountA = 0, _coinCountB = 0;             // +0x39dc / +0x39e0 (user coins 1329: A - B)
	int coinCount() const { return _coinCountA - _coinCountB; }
	int _objectCountA = 0, _objectCountB = 0;         // +0x3a50 / +0x3a54
	int _objectsCreated = 0;                          // +0x3c30 (createObject without noUndo)
	int _objectsDeleted = 0;                          // +0x3c38 (removeObject without noUndo, deletes)
	bool _hasHighDetail = false;                      // +0x3952 (k72)
	// the editor's object OBBs (+0x908 the probe point / rect, +0x3a18 the object's) and getObjectRect's flag (+0x3a35)
	OBB2D* _probeOBB = nullptr;
	OBB2D* _objectOBB = nullptr;
	bool _obbUsed = false;
	float _sectionFactorX = 0.01f;                    // +0x37a0
	float _sectionFactorY = 0.f;                      // +0x37a4 (0.01 for platformer kA22 or kA37, else 0)
	std::unique_ptr<gdobj::GDLevelSettings> _gdSettings;   // the level's LevelSettingsObject (the header)

	// --- playtest ------------------------------------------------------------------------------------------------------
	// LevelEditorLayer::onPlaytest (0x3fe7e0) / onStopPlaytest (0x3ffeb0)
	void onPlaytest();
	void onStopPlaytest();
	bool _inPlaybackMode = false;                     // (this is the playtest's game layer)
	LevelEditorLayer* _playtestEditor = nullptr;      // the playtest's editor (the layer under it)
	// LevelEditorLayer::postUpdate (0x4008c0): while the playtest runs, player 1's position joins the player path every
	// 1/30 s (+0x3898 m_trailTimer), player 2's (dual) its own run of segments (+0x3960 m_player2Points)
	void postUpdate(float dt) override;
	// the player path (unless gv 0152 "Hide Path"): green / cyan 0.5-wide segments that touch the view
	void updateVisibility(float dt) override;
	void visit(ax::Renderer* renderer, const ax::Mat4& parentTransform, uint32_t parentFlags) override;
	// 0x3ffb00 / 0x3ffcb0 (the playtest button of a running / paused playtest)
	void onPausePlaytest();
	void onResumePlaytest();
	int playbackMode() const { return _playbackMode; }   // +0x89c on the editor: 0, 1 running, 2 paused
	UILayer* playtestUILayer() const { return _playLayer ? _playLayer->m_pHudLayer : nullptr; }
	bool playtestHasStartPos() const { return _playLayer && _playLayer->_activeStartPos; }   // (+0x3270)
	bool pausedNoEdit() const { return _playbackMode == 2 && !_pausedEditing; }   // (the objects could not be paired: view only)
	bool _pausedEditing = false;
	void mapPlaytestObjects();
	void syncTwin(EdObj* obj);
	void makeTwin(EdObj* obj);
	void clearTwins();
	int _playbackMode = 0;
	LevelEditorLayer* _playLayer = nullptr;              // the running playtest's game (retained), on the editor
	bool _playtestPaused = false;                        // (on the game layer) +0x89c == 2
	ax::Vec2 _resumeCamPos{0.f, 0.f};                    // the game's camera while the paused view pans
	float _resumeZoom = 1.f;                             // +0x3a24
	float _resumeWarp = 1.f;                             // +0x3a20
	PlayerObject* _deadPlayer = nullptr;                 // playerTookDamage: postUpdate stops the playtest
	const LevelEditorLayer* viewLayer() const { return _playLayer ? _playLayer : this; }
	float _trailTimer = 0.f;
	std::vector<ax::Vec2> _playerPoints;                 // +0x3948 m_playerPoints
	std::vector<std::vector<ax::Vec2>> _player2Points;   // +0x3960 m_player2Points
	bool _player2NewRun = false;
	bool _pathWasDual = false;
	ax::DrawNode* _pathDraw = nullptr;
	ax::DrawNode* _gridDraw = nullptr;                   // DrawGridLayer (the grid + ground line), drawn per frame
	ax::Vec2 _deathPoint{0.f, 0.f};                      // where the playtest's player died (the death cross, +0x3a28)
	bool _hasDeathPoint = false;
	ax::Sprite* _deathCross = nullptr;

	~LevelEditorLayer() override;


private:
	std::map<int, std::unique_ptr<EditorObjectEntry>> _edObjects;   // every object ever made, by handle (owner)
	std::vector<EdObj*> _objects;                        // +0xdd0 m_objects: the live ones, in addSpecial order
	std::unordered_map<GameObject*, EdObj*> _nodeEntry;
	std::vector<std::vector<std::vector<EdObj*>>> _edSections;   // +0x3698 [x][y]
	int _nextHandle = 1;
	int _nextUID = 1;                                    // GD's global uniqueID counter (0x8fe470)
	ax::Vec2 _camWorld{0.f, 0.f};                        // the editor camera (m_obCamPos) while editing
	float _camZoom = 1.f;

	void buildObjectNodes(EditorObjectEntry& e);
	void dropObjectNodes(EditorObjectEntry& e);
	void finishEditorNode(GameObject* o);
	EdObj* addEntry(std::unique_ptr<gdobj::GDObj> gd);
	void drawGrid();
	// the section scan of objectAtPosition / objectsAtPosition / typeExistsAtPosition: x from (int)(x * f) - 1 to + 1
	// (clamped to the grid), y likewise; f(obj) per object, stop when it returns true
	template <class F> void scanSections(ax::Vec2 pos, F&& f);
	int rnd1000();                                       // (int)((float)rand() / 32767 * 1000)
};
