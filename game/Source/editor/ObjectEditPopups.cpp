// GD 2.2091's object editors, each from its Setup*::init in the exe
#include "ObjectEditPopups.h"

#include <string>

#include "EditorUI.h"
#include "GDObjectCode.h"
#include "LevelEditorLayer.h"
#include "SetupTriggerPopup.h"
#include "axmol/2d/Label.h"
#include "axmol/base/Director.h"
#include "ButtonSprite.h"
#include "GameToolbox/getTextureString.h"
#include "InfoAlertButton.h"
#include "MenuItemSpriteExtra.h"
#include "MenuItemToggler.h"

using namespace ax;

namespace
{
	Size winSize() { return Director::getInstance()->getVisibleSize(); }

	template <class T, class... A>
	bool open(A&&... args)
	{
		auto* p = new T();
		if (!p->init(std::forward<A>(args)...))
		{
			delete p;
			return false;
		}
		p->autorelease();
		p->show();
		return true;
	}

	// SetupObjectTogglePopup 0x5bf090
	class SetupObjectTogglePopup : public SetupTriggerPopup
	{
	public:
		bool init(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, bool noMultiActivate)
		{
			if (!initTrigger(obj, objs, 300.f, 240.f, 1, 0.f)) return false;
			_disableTextDelegate = true;
			determineStartValues();
			int id = -1;
			if (obj) id = obj->id();
			else
				for (EditorObjectEntry* o : objs)
				{
					if (id != -1 && o->id() != id)
					{
						id = 0;
						break;
					}
					id = o->id();
				}
			const bool orb = id == 0xe3b || id == 0x63a;
			if (id == 0x714)
			{
				addTitle("On Death Trigger");
				addHelpButton("Help", "Works like a <cg>Toggle</c> + <cl>Spawn</c> trigger that is activated upon <cy>player death</c>.\nDisable using a <cl>Stop</c> trigger.", 1.f);
			}
			else if (orb)
			{
				addTitle(id == 0xe3b ? "Toggle Block" : "Toggle Orb");
				addHelpButton("Help", "Disables <cg>Group ID</c> if the player clicks within the hitbox.\nUse <cy>Activate Group</c> to activate and spawn instead.\n<cl>Claim Touch</c> disables player jump, rings, and click buffering.\n<cp>Spawn Only</c> makes the group spawn and not toggle on or off.", 1.f);
			}
			else
			{
				addTitle("Toggle Group");
				addHelpButton("Help", "<cg>Toggles off</c> a group of objects.\nUse <cy>Activate Group</c> to toggle on instead.\nObjects that are toggled off are invisible and untouchable.\nTriggers that are toggled off do not activate.", 1.f);
			}
			addCloseButton("OK");
			const Size w = winSize();
			createIDNameInput(1, 0x33, "Group ID", Vec2(w.width * 0.5f, w.height * 0.5f + 30.f), 0.9f, 6);
			const Vec2 a((w.width * 0.5f - _width * 0.5f) + 20.f, (w.height * 0.5f - _height * 0.5f) + 60.f);
			if (orb)
			{
				if (!noMultiActivate) createToggleValueControl(99, "Multi\nActivate", a + Vec2(0.f, -35.f), false);
				else createToggleValueControl(0x1bc, "NO Multi\nActivate", a + Vec2(0.f, -35.f), false);
				createToggleValueControl(0x1bd, "Claim Touch", a, false);
				createToggleValueControl(0x1f8, "Spawn\nOnly", Vec2((_width * 0.5f + w.width * 0.5f) - 65.f, a.y - 35.f), false);
			}
			else createMultiTriggerItemsDefault();
			createToggleValueControl(0x38, "Activate Group", Vec2(w.width * 0.5f - 50.f, w.height * 0.5f - 20.f), false);
			updateDefaultTriggerValues();
			_disableTextDelegate = false;
			return true;
		}
	};
}

namespace
{
	// EditGameObjectPopup 0x3a5100
	class EditGameObjectPopup : public SetupTriggerPopup
	{
	public:
		bool init(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, bool noMultiActivate)
		{
			if (!initTrigger(obj, objs, 200.f, 140.f, 1, 0.f)) return false;
			_disableTextDelegate = true;
			determineStartValues();
			addTitle("Setup Object");
			addCloseButton("OK");
			const Size w = winSize();
			const Vec2 at(w.width * 0.5f - 50.f, w.height * 0.5f);
			if (!noMultiActivate) createToggleValueControl(99, "Multi\nActivate", at, false);
			else createToggleValueControl(0x1bc, "NO Multi\nActivate", at, false);
			updateDefaultTriggerValues();
			_disableTextDelegate = false;
			return true;
		}
	};

	// EditTriggersPopup 0x39a010
	class EditTriggersPopup : public SetupTriggerPopup
	{
	public:
		bool init(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs)
		{
			if (!initTrigger(obj, objs, 330.f, 120.f, 1, 0.f)) return false;
			determineStartValues();
			const Size w = winSize();
			auto* title = Label::createWithBMFont(GameToolbox::getTextureString("goldFont.fnt"), "Edit Triggers");
			addChild(title);
			title->setScale(0.7f);
			title->setPosition(Vec2(w.width * 0.5f, (_height * 0.5f + w.height * 0.5f) - 18.f));
			auto* sprite = ButtonSprite::create("OK", 40, 0, 0.8f, true, GameToolbox::getTextureString("goldFont.fnt"), GameToolbox::getTextureString("GJ_button_01.png"), 30.f);
			_buttonMenu->addChild(MenuItemSpriteExtra::create(sprite, [this](Node*) { onClose(); }));
			auto* help = InfoAlertButton::create("Help", "<cg>Edit attributes of the selected triggers.</c>\n<cy>Touch Triggers makes the object activate on player touch.</c>\n<cl>Spawn Triggered makes the triggers activate from a spawn trigger.</c>", 1.f);
			_buttonMenu->addChild(help);
			help->setPosition(_buttonMenu->convertToNodeSpace(Vec2((w.width * 0.5f - _width * 0.5f) + 18.f, (_height * 0.5f + w.height * 0.5f) - 18.f)));
			createMultiTriggerItemsDefault();
			return true;
		}
	};
}

void showEditGameObjectPopup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, bool noMultiActivate)
{
	open<EditGameObjectPopup>(obj, objs, noMultiActivate);
}
void showEditTriggersPopup(EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs) { open<EditTriggersPopup>(obj, objs); }
bool showSpecialPopup(SpecialPopup kind, EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id)
{
	switch (kind)
	{
	case SpecialPopup::Checkpoint: return showCheckpointPopup(obj, objs);
	case SpecialPopup::Teleport:
		if (auto* ed = dynamic_cast<LevelEditorLayer*>(PlayLayer::getInstance())) return showTeleportPopup(obj, objs, id, ed->_gdSettings->f<uint8_t>(0x155) != 0);
		return false;
	case SpecialPopup::Gradient: return showSpecialPopup3(kind, obj, objs);
	case SpecialPopup::Particle: return showCreateParticlePopup(obj, objs);   // CreateParticlePopup::create 0x5c11f0 with an empty string
	case SpecialPopup::SmartBlock: return showSmartBlockPopup(obj, objs);
	default: return showSpecialPopup2(kind, obj, objs);
	}
}

bool showObjectPopup(EditorUI* ui, EditorObjectEntry* obj, const std::vector<EditorObjectEntry*>& objs, int id)
{
	LevelEditorLayer* ed = ui->_editorLayer;
	switch (id)
	{
	case 0x419:
	case 0xe3b:
	case 0x714:
		return open<SetupObjectTogglePopup>(obj, objs, ed->_gdSettings->f<uint8_t>(0x155) != 0);
	case 899:
		showColorTriggerPopup(obj, objs);
		return true;
	case 0x3ee:
		showPulsePopup(obj, objs);
		return true;
	}
	return showTriggerPopup1(obj, objs, id) || showTriggerPopup2(obj, objs, id) || showTriggerPopup3(obj, objs, id) || showTriggerPopup4(obj, objs, id) || showTriggerPopup5(obj, objs, id, ed->_gdSettings->f<uint8_t>(0x155) != 0) || showTriggerPopup6(obj, objs, id) || showTriggerPopup7(obj, objs, id) || showTriggerPopup8(obj, objs, id) || showTriggerPopup9(obj, objs, id) || showShaderPopup(obj, objs, id) || showTriggerPopup12(obj, objs, id) || showTriggerPopup13(obj, objs, id) || showTriggerPopup14(obj, objs, id);
}
