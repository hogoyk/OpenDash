// GD 2.2081's object setup, ported (GDObjectSetup.h): the GD fields of an object's GD class from its save keys.
#include "GDObjectSetup.h"
#include "GameObject.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace gdf {
    bool Keys::has(int key) const { return object->gdRawKey(key) != nullptr; }

    char* Keys::str(int key) const
    {
        const std::string* s = object->gdRawKey(key);
        return const_cast<char*>(s ? s->c_str() : "");
    }

    namespace {
        // GD's string split (0x495350 / 0x4950e0 / 0x63c80): every piece between delimiters, empty ones included
        std::vector<std::string> split(std::string_view s, char delim)
        {
            std::vector<std::string> out;
            size_t a = 0;
            for (;;)
            {
                const size_t b = s.find(delim, a);
                out.emplace_back(s.substr(a, b == std::string_view::npos ? std::string_view::npos : b - a));
                if (b == std::string_view::npos) break;
                a = b + 1;
            }
            return out;
        }
    }

    // Spawn (442) / Rand (152) / SequenceTriggerGameObject (435)::customObjectSetup: the key is split by '.', every pair (i, i + 1)
    // is emplaced as ChanceObject(a, b) = {a, a, b, 0} (CCString::intValue = atoi)
    void gdfParsePairs(std::vector<ChanceObject>& out, Keys const& keys, int key)
    {
        if (!keys.has(key)) return;
        const std::string_view s = keys.str(key);
        if (s.empty()) return;
        const auto parts = split(s, '.');
        for (size_t i = 0; i < parts.size(); i += 2)
        {
            const int a = std::atoi(parts[i].c_str());
            const int b = i + 1 < parts.size() ? std::atoi(parts[i + 1].c_str()) : 0;
            out.push_back(ChanceObject{a, a, b, 0});
        }
    }

    // EventLinkTrigger::customObjectSetup: key 430 split by '.', each piece's atoi inserted
    void gdfParseIntSet(std::set<int>& out, Keys const& keys, int key)
    {
        if (!keys.has(key)) return;
        const std::string_view s = keys.str(key);
        if (s.empty()) return;
        for (const auto& p : split(s, '.')) out.insert(std::atoi(p.c_str()));
    }

    // GameToolbox::hsvFromString (2.2081 0x65510): split by 'a'; fewer than 5 pieces -> (0, 1, 1, false, false);
    // else atof x3, atoi != 0 x2
    HSV gdfHsvFromString(char const* str)
    {
        HSV hsv{0.f, 1.f, 1.f, false, false};
        if (!str || !*str) return hsv;
        const auto parts = split(str, 'a');
        if (parts.size() < 5) return hsv;
        hsv.h = static_cast<float>(std::atof(parts[0].c_str()));
        hsv.s = static_cast<float>(std::atof(parts[1].c_str()));
        hsv.v = static_cast<float>(std::atof(parts[2].c_str()));
        hsv.absoluteSaturation = std::atoi(parts[3].c_str()) != 0;
        hsv.absoluteBrightness = std::atoi(parts[4].c_str()) != 0;
        return hsv;
    }

#ifndef _MSC_VER
    // (the decompile's inlined MSVC std::string frees check the heap block and call the MSVC CRT's abort: web / Android)
    [[noreturn]] inline void _invalid_parameter_noinfo_noreturn() { std::abort(); }
#endif

#define GDF_SETUP_BODIES
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4101 4102 4189 4244 4245 4305 4700 4701 4703 4800)   // the decompile's locals / labels
#endif
#include "GDObjectSetup.gen.inc"
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#undef GDF_SETUP_BODIES

    namespace {
        template <class T, void (*Setup)(T*, Keys const&)>
        std::unique_ptr<GameObject> make(::GameObject const* o)
        {
            auto f = std::make_unique<T>();
            // GameObject's state when GD's customObjectSetup runs: the id and type (createWithKey / the key loop), the
            // rotation / animation flags EnhancedGameObject::customSetup sets per id
            f->m_objectID = const_cast<::GameObject*>(o)->getID();
            f->m_objectType = static_cast<int>(const_cast<::GameObject*>(o)->getGameObjectType());
            if constexpr (std::is_base_of_v<EnhancedGameObject, T>)
            {
                f->m_hasCustomRotation = ::GameObject::gdHasCustomRotation(f->m_objectID);
                f->m_hasCustomAnimation = o->gdHasCustomAnimation();
            }
            Setup(f.get(), Keys{o});
            return f;
        }
    }

    std::unique_ptr<GameObject> setupFor(::GameObject const* object)
    {
        if (!object) return nullptr;
        // a class whose own setup is not ported (StartPosObject, ShaderGameObject, ...) gets its nearest ported base's
        for (int c = static_cast<int>(gdClassForId(const_cast<::GameObject*>(object)->getID())); c >= 0; c = kGDClassParent[c])
        switch (static_cast<GDClass>(c))
        {
#define GDF_CLASS(C) case GDClass::C: return make<C, setup_##C>(object);
            GDF_CLASS(EnhancedGameObject)
            GDF_CLASS(EffectGameObject)
            GDF_CLASS(RingObject)
            GDF_CLASS(DashRingObject)
            GDF_CLASS(TeleportPortalObject)
            GDF_CLASS(SpawnTriggerGameObject)
            GDF_CLASS(ChanceTriggerGameObject)
            GDF_CLASS(RandTriggerGameObject)
            GDF_CLASS(SequenceTriggerGameObject)
            GDF_CLASS(CountTriggerGameObject)
            GDF_CLASS(ItemTriggerGameObject)
            GDF_CLASS(CameraTriggerGameObject)
            GDF_CLASS(GameOptionsTrigger)
            GDF_CLASS(RotateGameplayGameObject)
            GDF_CLASS(ForceBlockGameObject)
            GDF_CLASS(EnterEffectObject)
            GDF_CLASS(KeyframeAnimTriggerObject)
            GDF_CLASS(KeyframeGameObject)
            GDF_CLASS(TransformTriggerGameObject)
            GDF_CLASS(EventLinkTrigger)
            GDF_CLASS(AdvancedFollowTriggerObject)
            GDF_CLASS(AdvancedFollowEditObject)
            GDF_CLASS(TimerTriggerGameObject)
            GDF_CLASS(EndTriggerGameObject)
#undef GDF_CLASS
        default:
            break;
        }
        return nullptr;
    }
}

void GdfDeleter::operator()(gdf::GameObject* f) const { delete f; }

const gdf::GameObject* GameObject::gdFields() const
{
	auto& c = const_cast<GameObject*>(this)->cold();
	if (!c._gdFieldsDone)
	{
		c._gdFieldsDone = true;
		c._gdFields.reset(gdf::setupFor(this).release());
	}
	return c._gdFields.get();
}
