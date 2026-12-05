// GD 2.2091's object editors: what EditorUI::editObject (0x1bb3e0) opens for the selection
#pragma once
#include <functional>
#include <vector>

class EditorUI;
struct EditorObjectEntry;

// obj = +0x620 (one object selected), objs = +0x3b0 (the selection otherwise); id = the common object id. False = no popup
// is ported for this id yet.
bool showObjectPopup(EditorUI* ui, EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id);
void showCustomizeObjectLayer(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs);   // CustomizeObjectLayer
void showCustomizeObjectSettingsPopup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, std::function<void()> changed);
void showEditTriggersPopup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs);      // EditTriggersPopup
void showEditGameObjectPopup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, bool noMultiActivate);   // 0x3a5100
void showPulsePopup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs);   // ColorSetupPopups.cpp
void showColorTriggerPopup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs);      // ColorSelectPopup with objects
// what editObjectSpecial opens
enum class SpecialPopup { SmartBlock, DashRing, Gradient, Checkpoint, Teleport, ItemID, Particle, Rotate, Interact, AnimSettings };
bool showSpecialPopup(SpecialPopup kind, EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id);
bool showSpecialPopup2(SpecialPopup kind, EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs);   // TriggerPopups11.cpp
bool showSpecialPopup3(SpecialPopup kind, EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs);   // TriggerPopups13.cpp (Gradient)
bool showCreateParticlePopup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs);   // CreateParticlePopup.cpp
bool showSmartBlockPopup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs);   // SmartBlockPopups.cpp (SetupSmartBlockLayer)
bool showTriggerPopup1(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id);   // TriggerPopups1.cpp
bool showTriggerPopup2(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id);   // TriggerPopups2.cpp
bool showTriggerPopup3(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id);   // TriggerPopups3.cpp
bool showTriggerPopup4(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id);   // TriggerPopups4.cpp
bool showTriggerPopup5(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id, bool platformer);   // TriggerPopups5.cpp
bool showTriggerPopup6(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id);   // TriggerPopups6.cpp
bool showTriggerPopup7(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id);   // TriggerPopups7.cpp
bool showTriggerPopup8(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id);   // TriggerPopups8.cpp
bool showTriggerPopup9(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id);   // TriggerPopups9.cpp
bool showTriggerPopup12(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id);   // TriggerPopups12.cpp
bool showTriggerPopup13(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id);   // TriggerPopups13.cpp
bool showTriggerPopup14(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id);   // TriggerPopups14.cpp
bool showShaderPopup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id);   // TriggerPopups10.cpp
bool showTeleportPopup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id, bool platformer);   // SetupTeleportPopup::create
bool showCheckpointPopup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs);
void showSetGroupIDLayer(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs);        // SetGroupIDLayer
void showObjectOptionsPopup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs);     // SetupObjectOptionsPopup
void showObjectOptions2Popup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs);    // SetupObjectOptions2Popup
