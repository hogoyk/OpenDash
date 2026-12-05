#pragma once
#include "ODEnv.h"
#include "OdNotifyDefer.h"
#include "OdPool.h"
#include "OdSlot.h"
#include "ODPrefetch.h"
#include "OdOcclusion.h"
#include "OdSpriteMesh.h"
#include "OdPose.h"
#include "OdChunkVec.h"
#include <atomic>
#include <cstring>
#include <chrono>
#include <mutex>
// GD 2.2 ShaderLayer (shader triggers 2904-2924): GJShaderState + ShaderLayer from IDA (2.206 :656133-661600) with the PC 2.2081 differences.
// `uniforms` holds values with GL semantics: set only when GD sets them, kept otherwise (e.g. the shockline times after the effect ends).
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <typeinfo>
#include <string>
#include <unordered_map>
#include <vector>

#include "axmol/2d/RenderTexture.h"
#include "axmol/2d/Sprite.h"
#include "axmol/base/Director.h"
#include "axmol/base/Scheduler.h"
#include "axmol/math/Vec2.h"
#include "axmol/renderer/ProgramManager.h"
#include "axmol/renderer/Renderer.h"
#include "axmol/renderer/TrianglesCommand.h"
#include "axmol/renderer/CustomCommand.h"
#include "axmol/rhi/DriverContext.h"
#include "axmol/rhi/Buffer.h"
#include "axmol/rhi/RenderTarget.h"
#include <cstring>
#include "axmol/math/MathUtil.h"
#include "axmol/rhi/ProgramState.h"
#include "axmol/scene/Node.h"

// an allocator whose resize leaves new elements unconstructed (streams written in full right after growing)
template <class T>
struct OdNoInitAlloc : std::allocator<T>
{
	template <class U>
	struct rebind { using other = OdNoInitAlloc<U>; };
	OdNoInitAlloc() noexcept = default;
	template <class U>
	OdNoInitAlloc(const OdNoInitAlloc<U>&) noexcept {}
	template <class U>
	void construct(U*) noexcept {}
	template <class U, class... A>
	void construct(U* p, A&&... a) { ::new ((void*)p) U(std::forward<A>(a)...); }
};

// ccColor3B (axmol v3 has only Color32)
struct GDColor3
{
	uint8_t r = 0, g = 0, b = 0;
};

struct GDValueTween   // GJValueTween (bindings): GJValueTween::step (IDA :417562)
{
	float m_fromValue = 0.f, m_toValue = 0.f, m_duration = 0.f, m_deltaTime = 0.f, m_currentValue = 0.f;
	int m_easingType = 0;
	float m_easingRate = 0.f;
	bool m_finished = false, m_disabled = false;

	template <class Ease> void step(float dt, Ease ease)
	{
		if (m_finished || m_disabled) return;
		m_deltaTime += dt;
		float t = m_deltaTime >= m_duration ? 1.f : m_deltaTime / m_duration;
		if (m_easingType > 0) t = ease(t, m_easingType, m_easingRate);
		m_currentValue = m_fromValue + (m_toValue - m_fromValue) * t;
		m_finished = m_deltaTime >= m_duration;
	}
};

struct GDShaderLayer
{
	// ------------------------------------------------------------------ GJShaderState (ShaderLayer +320)
	std::map<int, GDValueTween> m_tweenActions;   // GD: unordered_map; each action owns its slot, order is moot
	std::map<int, double> m_tweenTimes;
	double m_time = 0.0, m_prevTime = -1.0, m_startTime = 0.0;
	float m_textureScaleX = 1.f, m_textureScaleY = 1.f;
	GDColor3 m_blurRefColor{0, 0, 0};
	float m_blurIntensity = 0.f;
	int m_blurRefChannel = 0;
	bool m_blurOnlyEmpty = false;
	float m_shockWaveStartTime = 0.f, m_shockWaveTime = 0.f, m_shockWaveTimeOffset = 0.f, m_shockWaveSpeed = 0.f,
		  m_shockWaveThickness = 0.f, m_shockWaveStrength = 0.f, m_shockWaveWidth = 0.f, m_shockWaveFadeIn = 0.f,
		  m_shockWaveFadeOut = 0.f;
	bool m_shockWaveInvert = false;
	float m_shockWaveInner = 0.f, m_shockWaveOuter = 0.f;
	int m_shockWaveTargetID = 0;
	bool m_shockWaveTarget = false, m_shockWaveCenterMoving = false, m_shockWaveRelative = false;
	float m_shockWaveMaxSize = 0.f;
	ax::Vec2 m_shockWaveScreenOffset{0.f, 0.f};
	bool m_shockWaveCenterDirty = false;
	ax::Vec2 m_shockWaveCenter{0.f, 0.f};
	double m_shockLineStartTime = 0.0;
	float m_shockLineTime = 0.f, m_shockLineTimeOffset = 0.f, m_shockLineSpeed = 0.f;
	bool m_shockLineAxis = false, m_shockLineDirection = false, m_shockLineDual = false, m_shockLineInvert = false;
	float m_shockLineScreenOffset = 0.f, m_shockLineStrength = 0.f, m_shockLineWidth = 0.f, m_shockLineFadeIn = 0.f,
		  m_shockLineFadeOut = 0.f, m_shockLineThickness = 0.f;
	int m_shockLineTargetID = 0;
	bool m_shockLineTarget = false, m_shockLineCenterMoving = false, m_shockLineRelative = false;
	float m_shockLineMaxSize = 0.f;
	ax::Vec2 m_shockLineScreenOffset2{0.f, 0.f};
	bool m_shockLineCenterDirty = false;
	ax::Vec2 m_shockLineCenter{0.f, 0.f};
	float m_glitchStrength = 0.f, m_glitchSpeed = 0.f, m_glitchSliceHeight = 0.f, m_glitchMaxSliceXOff = 0.f,
		  m_glitchMaxColXOff = 0.f, m_glitchMaxColYOff = 0.f;
	bool m_glitchRelative = false;
	float m_chromaticTargetX = 0.f, m_chromaticTargetY = 0.f;
	bool m_chromaticRelative = false;
	float m_cGStartTime = 0.f, m_cGTime = 0.f, m_cGSpeed = 0.f, m_cGRGBOffset = 0.f, m_cGStrength = 0.f,
		  m_cGSegmentHeight = 1.f, m_cGLineThickness = 0.f, m_cGLineStrength = 0.f;
	bool m_cGEnable = false, m_cGActive = false, m_cGRelative = false, m_cGRelativePos = false;
	float m_pixelateTargetX = 1.f, m_pixelateTargetY = 1.f;
	bool m_pixelateSnapGrid = false, m_pixelatePixelating = false, m_pixelateRelative = false, m_pixelateHardEdges = false;
	float m_lensCircleSize = 1.f, m_lensCircleFade = 0.f, m_lensCircleStrength = 0.f;
	int m_lensCircleTargetID = 0, m_lensCircleTintChannel = 0;
	bool m_lensCircleRelative = false, m_lensCircleAdditive = false;
	GDColor3 m_lensCircleTint{0, 0, 0};
	ax::Vec2 m_lensCircleCenter{0.f, 0.f}, m_lensCircleScreenOffset{0.f, 0.f};
	float m_radialBlurSize = 0.f, m_radialBlurFade = 0.f;
	bool m_radialBlurTarget = false;
	int m_radialBlurTargetID = 0;
	ax::Vec2 m_radialBlurCenter{0.f, 0.f}, m_radialBlurScreenOffset{0.f, 0.f};
	float m_motionBlurTargetX = 0.f, m_motionBlurTargetY = 0.f, m_motionBlurSpeedX = 0.f, m_motionBlurSpeedY = 0.f,
		  m_motionBlurFollowEaseX = 1.f, m_motionBlurFollowEaseY = 1.f;
	int m_motionBlurTargetIDX = 0, m_motionBlurTargetIDY = 0;
	bool m_motionBlurDual = false, m_motionBlurRelative = false;
	float m_bulgeValue = 0.f;
	bool m_bulgeRelative = false;
	int m_bulgeTargetID = 0;
	float m_bulgeRadius = 0.f;
	ax::Vec2 m_bulgeCenter{0.f, 0.f}, m_bulgeScreenOffset{0.f, 0.f};
	float m_pinchTargetX = 0.f, m_pinchTargetY = 0.f;
	bool m_pinchTargetEnabledX = false, m_pinchTargetEnabledY = false;
	int m_pinchTargetIDX = 0, m_pinchTargetIDY = 0;
	ax::Vec2 m_pinchCenter{0.f, 0.f}, m_pinchScreenOffset{0.f, 0.f};
	bool m_pinchRelative = false;
	float m_pinchRadius = 0.f;
	ax::Vec2 m_pinchModifier{0.f, 0.f};
	float m_grayscaleValue = 0.f;
	bool m_grayscaleUseLum = false;
	int m_grayscaleTintChannel = 0;
	GDColor3 m_grayscaleTint{0, 0, 0};
	float m_sepiaValue = 0.f;
	float m_invertColorEditRGB = 0.f, m_invertColorR = 1.f, m_invertColorG = 1.f, m_invertColorB = 1.f;
	bool m_invertColorClampRGB = false;
	float m_hueShiftDegrees = 0.f;
	float m_colorChangeCR = 1.f, m_colorChangeCG = 1.f, m_colorChangeCB = 1.f, m_colorChangeBR = 0.f, m_colorChangeBG = 0.f,
		  m_colorChangeBB = 0.f;
	float m_splitTargetRows = 0.f, m_splitTargetCols = 0.f;
	bool m_splitActive = false;
	int m_minBlendingLayer = 0, m_maxBlendingLayer = 0;
	bool m_zLayerDirty = false, m_noPlayerParticles = false, m_usesShaders = false;

	// ------------------------------------------------------------------ ShaderLayer
	bool m_timesyncShaderActions = false;
	bool m_antiAlias = false, m_configuredAntiAlias = false;
	ax::Vec2 m_savedCameraPosition{0.f, 0.f};
	float m_savedCameraRotation = 0.f;
	float m_shockWaveTimeMult = 1.f;
	float m_scaleFactor = 1.f, m_aspectRatio = 1.f;   // PC only
	ax::Size m_screenSize, m_textureContentSize, m_targetTextureSize, m_targetTextureSizeExtra;
	float m_shockWaveTime1 = 0.f, m_shockWaveTime2 = 0.f, m_shockWaveTime3 = 0.f, m_shockWaveTime4 = 0.f,
		  m_shockWaveMaxDistVal = 0.f, m_shockWaveMinSizeL = 0.f, m_shockWaveMaxSizeL = 0.f;   // (bindings: m_shockWaveMin/MaxSize, clashing with the state's)
	float m_shockLineTime1 = 0.f, m_shockLineTime2 = 0.f, m_shockLineTime3 = 0.f, m_shockLineTime4 = 0.f,
		  m_shockLineMaxDistVal = 0.f;
	bool m_visible = false;   // in the scene graph (GD adds/removes the ShaderLayer in updateShaderLayer)
	float m_rotation = 0.f;   // ShaderLayer::setRotation (prepareTargetContainer)

	// the program's uniform state (GL semantics: persistent until set again)
	std::unordered_map<std::string, std::vector<float>> uniforms;
	// (keyed by the literal's pointer: no std::string per uniform per frame; a copied layer starts with an empty cache)
	struct UniformCache
	{
		std::unordered_map<const char*, std::vector<float>*> m;
		UniformCache() = default;
		UniformCache(const UniformCache&) {}
		UniformCache& operator=(const UniformCache&) { m.clear(); return *this; }
	} uniformCache;
	std::vector<float>& uref(const char* n)
	{
		auto it = uniformCache.m.find(n);
		if (it != uniformCache.m.end()) return *it->second;
		std::vector<float>& v = uniforms[n];
		uniformCache.m.emplace(n, &v);
		return v;
	}
	void setU(const char* n, float a) { auto& v = uref(n); v.resize(1); v[0] = a; }
	void setU(const char* n, float a, float b) { auto& v = uref(n); v.resize(2); v[0] = a; v[1] = b; }
	void setU(const char* n, float a, float b, float c) { auto& v = uref(n); v.resize(3); v[0] = a; v[1] = b; v[2] = c; }
	void setU(const char* n, float a, float b, float c, float d) { auto& v = uref(n); v.resize(4); v[0] = a; v[1] = b; v[2] = c; v[3] = d; }

	// ------------------------------------------------------------------ tweens
	// action id -> state slot (GJShaderState::updateTweenAction :656133 / ShaderLayer::tweenValueAuto :660404)
	float* tweenSlot(int a)
	{
		switch (a)
		{
		case 1: return &m_chromaticTargetX;
		case 2: return &m_chromaticTargetY;
		case 3: return &m_cGRGBOffset;
		case 4: return &m_cGStrength;
		case 5: return &m_cGLineThickness;
		case 6: return &m_cGLineStrength;
		case 7: return &m_cGSegmentHeight;
		case 8: return &m_cGSpeed;
		case 9: return &m_pixelateTargetX;
		case 10: return &m_pixelateTargetY;
		case 11: return &m_lensCircleSize;
		case 12: return &m_lensCircleFade;
		case 13: return &m_lensCircleStrength;
		case 14: return &m_lensCircleScreenOffset.x;
		case 15: return &m_lensCircleScreenOffset.y;
		case 16: return &m_radialBlurSize;
		case 17: return &m_radialBlurScreenOffset.x;
		case 18: return &m_radialBlurScreenOffset.y;
		case 19: return &m_motionBlurTargetX;
		case 20: return &m_motionBlurTargetY;
		case 21: return &m_bulgeValue;
		case 22: return &m_bulgeScreenOffset.x;
		case 23: return &m_bulgeScreenOffset.y;
		case 24: return &m_bulgeRadius;
		case 25: return &m_pinchTargetX;
		case 26: return &m_pinchTargetY;
		case 27: return &m_pinchScreenOffset.x;
		case 28: return &m_pinchScreenOffset.y;
		case 29: return &m_pinchRadius;
		case 30: return &m_pinchModifier.x;
		case 31: return &m_pinchModifier.y;
		case 32: return &m_grayscaleValue;
		case 33: return &m_sepiaValue;
		case 34: return &m_invertColorEditRGB;
		case 35: return &m_invertColorR;
		case 36: return &m_invertColorG;
		case 37: return &m_invertColorB;
		case 38: return &m_hueShiftDegrees;
		case 39: return &m_colorChangeCR;
		case 40: return &m_colorChangeCG;
		case 41: return &m_colorChangeCB;
		case 42: return &m_colorChangeBR;
		case 43: return &m_colorChangeBG;
		case 44: return &m_colorChangeBB;
		case 45: return &m_splitTargetRows;
		case 46: return &m_splitTargetCols;
		case 47: return &m_blurIntensity;
		case 48: return &m_radialBlurFade;
		case 49: return &m_glitchStrength;
		case 50: return &m_shockWaveSpeed;
		case 51: return &m_shockWaveThickness;
		case 52: return &m_shockWaveStrength;
		case 53: return &m_shockWaveWidth;
		case 54: return &m_shockWaveFadeIn;
		case 55: return &m_shockWaveFadeOut;
		case 56: return &m_shockWaveInner;
		case 57: return &m_shockWaveScreenOffset.x;
		case 58: return &m_shockWaveScreenOffset.y;
		case 59: return &m_shockWaveOuter;
		case 60: return &m_shockWaveMaxSize;
		case 61: return &m_shockWaveTimeOffset;
		case 62: return &m_shockLineSpeed;
		case 63: return &m_shockLineThickness;
		case 64: return &m_shockLineStrength;
		case 65: return &m_shockLineWidth;
		case 66: return &m_shockLineFadeIn;
		case 67: return &m_shockLineFadeOut;
		case 68: return &m_shockLineScreenOffset;
		case 69: return &m_shockLineMaxSize;
		case 70: return &m_shockLineTimeOffset;
		default: return nullptr;
		}
	}
	void updateTweenAction(float v, int a)
	{
		if (float* s = tweenSlot(a)) *s = v;
	}
	static float easeFn(float t, int ease, float rate);   // = PlayLayer::gdEasedValue (defined in PlayLayer.cpp)
	// GJShaderState::stopTweenAction (:660278) / tweenValue (:660310)
	void stopTweenAction(int a) { m_tweenActions.erase(a); }
	void tweenValue(float from, float to, int a, float dur, int ease, float rate)
	{
		stopTweenAction(a);
		if (dur <= 0.f)
		{
			updateTweenAction(to, a);
			return;
		}
		GDValueTween t;
		t.m_fromValue = from;
		t.m_toValue = to;
		t.m_duration = dur;
		t.m_easingType = ease;
		t.m_easingRate = rate;
		m_tweenActions.emplace(a, t);   // (_M_insert_unique_node: an existing key keeps its node - erased above)
		m_tweenTimes[a] = m_time;
	}
	// GJShaderState::timesyncShaderAction (:660214)
	void timesyncShaderAction(int a)
	{
		auto it = m_tweenActions.find(a);
		if (it == m_tweenActions.end()) return;
		it->second.step((float)(m_time - m_tweenTimes[a]), easeFn);
		updateTweenAction(it->second.m_currentValue, a);
	}
	void timesyncShaderActions()
	{
		for (auto& [a, t] : m_tweenTimes) timesyncShaderAction(a);
	}
	// ShaderLayer::tweenValueAuto (:660404): -909190 = "leave as is"; a timed tween starts from the slot's value
	void tweenValueAuto(float value, int a, float dur, int ease, float rate)
	{
		if (value == -909190.f) return;
		if (dur <= 0.f)
		{
			tweenValue(0.f, value, a, dur, ease, rate);
			return;
		}
		if (m_timesyncShaderActions) timesyncShaderAction(a);
		float* s = tweenSlot(a);
		tweenValue(s ? *s : 0.f, value, a, dur, ease, rate);
	}
	// GJShaderState::updateTweenActions (:661499) / ShaderLayer::update (:661546)
	void updateTweenActions(float dt)
	{
		for (auto it = m_tweenActions.begin(); it != m_tweenActions.end();)
		{
			it->second.step(dt, easeFn);
			updateTweenAction(it->second.m_currentValue, it->first);
			if (it->second.m_finished) it = m_tweenActions.erase(it);
			else ++it;
		}
	}
	void update(float dt)
	{
		m_time += dt;
		updateTweenActions(dt);
	}

	// ------------------------------------------------------------------ reset / z layer
	// GJShaderState::reset (:659662)
	void resetState()
	{
		m_tweenActions.clear();
		m_tweenTimes.clear();
		m_shockLineStartTime = 0.0;
		m_shockWaveStartTime = 0.f;
		m_glitchStrength = 0.f;
		m_chromaticTargetX = m_chromaticTargetY = 0.f;
		m_blurIntensity = 0.f;
		m_cGEnable = false;
		m_cGSpeed = 0.f;
		m_cGSegmentHeight = 1.f;
		m_cGStrength = m_cGLineThickness = m_cGLineStrength = m_cGRGBOffset = 0.f;
		m_pixelateTargetX = m_pixelateTargetY = 0.f;
		m_pixelateSnapGrid = false;
		m_textureScaleX = m_textureScaleY = 1.f;
		m_lensCircleSize = 1.f;
		m_lensCircleFade = m_lensCircleStrength = 0.f;
		m_lensCircleTargetID = m_lensCircleTintChannel = 0;
		m_radialBlurSize = 0.f;
		m_motionBlurTargetX = m_motionBlurTargetY = 0.f;
		m_motionBlurTargetIDX = m_motionBlurTargetIDY = 0;
		m_motionBlurSpeedX = m_motionBlurSpeedY = 0.f;
		m_radialBlurCenter = ax::Vec2(0.f, 0.f);
		m_bulgeValue = 0.f;
		m_pinchTargetX = m_pinchTargetY = 0.f;
		m_pinchTargetIDX = m_pinchTargetIDY = 0;
		m_pinchTargetEnabledX = m_pinchTargetEnabledY = false;
		m_pinchScreenOffset = ax::Vec2(0.f, 0.f);
		m_grayscaleValue = m_sepiaValue = m_invertColorEditRGB = m_hueShiftDegrees = 0.f;
		m_invertColorR = m_invertColorG = m_invertColorB = 1.f;
		m_colorChangeCR = m_colorChangeCG = m_colorChangeCB = 1.f;
		m_colorChangeBR = m_colorChangeBG = m_colorChangeBB = 0.f;
		m_invertColorClampRGB = false;
		m_splitTargetRows = m_splitTargetCols = 0.f;
		m_noPlayerParticles = false;
		m_prevTime = -1.0;
		m_minBlendingLayer = m_maxBlendingLayer = 0;
		m_zLayerDirty = false;
	}
	// ShaderLayer::updateZLayer (:659623)
	void updateZLayer(int minL, int maxL, bool noPlayerParticles)
	{
		if (minL < 1) minL = 1;
		if (maxL <= 0) maxL = 15;
		if (m_minBlendingLayer != minL) { m_minBlendingLayer = minL; m_zLayerDirty = true; }
		if (m_maxBlendingLayer != maxL) { m_maxBlendingLayer = maxL; m_zLayerDirty = true; }
		if (m_noPlayerParticles != noPlayerParticles)
		{
			m_noPlayerParticles = noPlayerParticles;
			if (m_minBlendingLayer == 8 || m_maxBlendingLayer == 8) m_zLayerDirty = true;
		}
	}
	// ShaderLayer::resetAllShaders (:659745)
	void resetAllShaders()
	{
		resetState();
		m_time = m_startTime;
		updateZLayer(0, 0, false);
	}
	// ShaderLayer::init (:661569): the clock starts at a random 10000-10100 s
	void init(double randomStart)
	{
		m_startTime = m_time = randomStart;
		updateZLayer(0, 0, false);
		m_zLayerDirty = true;
	}

	// ------------------------------------------------------------------ triggers (:660656-661480)
	void triggerShockWave(float speed, float thickness, float strength, float waveWidth, float fadeIn, float fadeOut,
						  float timeOffset, bool invert, float inner, float screenOffsetX, float screenOffsetY, int targetID,
						  bool target, bool follow, bool relative, float outer, float maxSize, bool animate, float fadeTime,
						  int easingType, float easingRate)
	{
		const double now = m_time;
		float t;
		if (animate)
			t = m_shockWaveTime + (float)(now - m_shockWaveStartTime) * m_shockWaveSpeed;
		else
		{
			m_shockWaveCenterMoving = follow;
			t = 0.f;
			m_shockWaveTargetID = targetID;
			m_shockWaveInvert = invert;
			m_shockWaveTarget = target;
			m_shockWaveCenterDirty = true;
			m_shockWaveRelative = relative;
			fadeTime = 0.f;
		}
		m_shockWaveTime = t;
		m_shockWaveStartTime = (float)now;
		tweenValueAuto(speed, 50, fadeTime, easingType, easingRate);
		tweenValueAuto(thickness, 51, fadeTime, easingType, easingRate);
		tweenValueAuto(strength, 52, fadeTime, easingType, easingRate);
		tweenValueAuto(waveWidth, 53, fadeTime, easingType, easingRate);
		tweenValueAuto(fadeIn, 54, fadeTime, easingType, easingRate);
		tweenValueAuto(fadeOut, 55, fadeTime, easingType, easingRate);
		tweenValueAuto(inner, 56, fadeTime, easingType, easingRate);
		tweenValueAuto(screenOffsetX, 57, fadeTime, easingType, easingRate);
		tweenValueAuto(screenOffsetY, 58, fadeTime, easingType, easingRate);
		tweenValueAuto(outer, 59, fadeTime, easingType, easingRate);
		tweenValueAuto(maxSize, 60, fadeTime, easingType, easingRate);
		tweenValueAuto(timeOffset, 61, fadeTime, easingType, easingRate);
	}
	void triggerShockLine(float speed, float thickness, bool rotate, bool flip, bool dual, bool invert, float strength,
						  float waveWidth, float fadeIn, float fadeOut, float timeOffset, float screenOffset, int targetID,
						  bool target, bool follow, bool relative, float maxSize, bool animate, float fadeTime, int easingType,
						  float easingRate)
	{
		const double now = m_time;
		float t;
		if (animate)
			t = m_shockLineTime + (float)(now - m_shockLineStartTime) * m_shockLineSpeed;
		else
		{
			m_shockLineCenterMoving = follow;
			t = 0.f;
			m_shockLineTargetID = targetID;
			m_shockLineInvert = invert;
			m_shockLineTarget = target;
			m_shockLineAxis = rotate;
			m_shockLineCenterDirty = true;
			m_shockLineRelative = relative;
			m_shockLineDirection = flip;
			m_shockLineDual = dual;
			fadeTime = 0.f;
		}
		m_shockLineTime = t;
		m_shockLineStartTime = now;
		tweenValueAuto(speed, 62, fadeTime, easingType, easingRate);
		tweenValueAuto(thickness, 63, fadeTime, easingType, easingRate);
		tweenValueAuto(strength, 64, fadeTime, easingType, easingRate);
		tweenValueAuto(waveWidth, 65, fadeTime, easingType, easingRate);
		tweenValueAuto(fadeIn, 66, fadeTime, easingType, easingRate);
		tweenValueAuto(fadeOut, 67, fadeTime, easingType, easingRate);
		tweenValueAuto(screenOffset, 68, fadeTime, easingType, easingRate);
		tweenValueAuto(maxSize, 69, fadeTime, easingType, easingRate);
		tweenValueAuto(timeOffset, 70, fadeTime, easingType, easingRate);
	}
	void triggerGlitch(float fadeTime, float strength, float speed, float sliceHeight, float maxSliceXOff, float maxColXOff,
					   float maxColYOff, bool relative)
	{
		tweenValueAuto(strength, 49, fadeTime, 0, 0.f);
		m_glitchSliceHeight = sliceHeight;
		m_glitchMaxSliceXOff = maxSliceXOff;
		if (speed <= 0.001f) speed = 0.001f;
		m_glitchMaxColXOff = maxColXOff;
		m_glitchSpeed = speed;
		m_glitchMaxColYOff = maxColYOff;
		m_glitchRelative = relative;
	}
	void triggerChromaticX(float fadeTime, float targetX, int easingType, float easingRate, bool relative)
	{
		tweenValueAuto(targetX, 1, fadeTime, easingType, easingRate);
		m_chromaticRelative = relative;
	}
	void triggerChromaticY(float fadeTime, float targetY, int easingType, float easingRate, bool relative)
	{
		tweenValueAuto(targetY, 2, fadeTime, easingType, easingRate);
		m_chromaticRelative = relative;
	}
	void triggerChromaticGlitch(bool enable, float duration, float speed, float strength, float rgbOffset, float lineThickness,
								float lineStrength, float segmentHeight, int easingType, float easingRate, bool relative,
								bool relativePos)
	{
		const double now = m_time;
		if (!m_cGEnable)
		{
			m_cGStartTime = (float)now;
			m_cGTime = (float)now;
		}
		m_cGEnable = enable;
		const float el = (float)(now - m_cGStartTime);
		m_cGTime = m_cGTime + el * m_cGSpeed;
		m_cGStartTime = (float)now;
		tweenValueAuto(speed, 8, duration, easingType, easingRate);
		tweenValueAuto(segmentHeight < 0.1f ? 10.f : 1.f / segmentHeight, 7, duration, easingType, easingRate);
		tweenValueAuto(strength, 4, duration, easingType, easingRate);
		tweenValueAuto(lineThickness, 5, duration, easingType, easingRate);
		tweenValueAuto(lineStrength, 6, duration, easingType, easingRate);
		tweenValueAuto(rgbOffset, 3, duration, easingType, easingRate);
		m_cGRelative = relative;
		m_cGRelativePos = relativePos;
	}
	void triggerPixelateX(float fadeTime, float targetX, bool snapGrid, bool hardEdges, int easingType, float easingRate, bool relative)
	{
		m_pixelateSnapGrid = snapGrid;
		if (m_pixelateTargetX < 1.f) m_pixelateTargetX = 1.f;
		tweenValueAuto(targetX, 9, fadeTime, easingType, easingRate);
		m_pixelateRelative = relative;
		m_pixelateHardEdges = hardEdges;
	}
	void triggerPixelateY(float fadeTime, float targetY, bool snapGrid, bool hardEdges, int easingType, float easingRate, bool relative)
	{
		m_pixelateSnapGrid = snapGrid;
		if (m_pixelateTargetY < 1.f) m_pixelateTargetY = 1.f;
		tweenValueAuto(targetY, 10, fadeTime, easingType, easingRate);
		m_pixelateRelative = relative;
		m_pixelateHardEdges = hardEdges;
	}
	void triggerLensCircle(float fadeTime, float size, float fade, float strength, int targetID, int tintChannel,
						   float screenOffsetX, float screenOffsetY, int easingType, float easingRate, bool relative)
	{
		tweenValueAuto(std::clamp(strength, 0.f, 1.f), 13, fadeTime, easingType, easingRate);
		tweenValueAuto(fade, 12, fadeTime, easingType, easingRate);
		tweenValueAuto(size, 11, fadeTime, easingType, easingRate);
		tweenValueAuto(screenOffsetX, 14, fadeTime, easingType, easingRate);
		tweenValueAuto(screenOffsetY, 15, fadeTime, easingType, easingRate);
		m_lensCircleTargetID = targetID;
		m_lensCircleTintChannel = tintChannel;
		m_lensCircleRelative = relative;
	}
	void triggerRadialBlur(float fadeTime, float size, float intensity, float fade, int refChannel, float screenOffsetX,
						   float screenOffsetY, bool target, int targetID, int easingType, float easingRate, bool emptyOnly)
	{
		m_blurRefChannel = refChannel;
		tweenValueAuto(fade, 48, fadeTime, easingType, easingRate);
		tweenValueAuto(intensity, 47, fadeTime, easingType, easingRate);
		tweenValueAuto(size, 16, fadeTime, easingType, easingRate);
		tweenValueAuto(screenOffsetX, 17, fadeTime, easingType, easingRate);
		tweenValueAuto(screenOffsetY, 18, fadeTime, easingType, easingRate);
		m_radialBlurTarget = target;
		m_radialBlurTargetID = targetID;
		m_blurOnlyEmpty = emptyOnly;
	}
	void triggerMotionBlurX(float fadeTime, float targetX, float intensity, float fade, int targetID, float followEase,
							bool dualDir, int refChannel, int easingType, float easingRate, bool relative, bool emptyOnly)
	{
		m_blurRefChannel = refChannel;
		tweenValueAuto(fade, 48, fadeTime, 0, 0.f);
		tweenValueAuto(intensity, 47, fadeTime, 0, 0.f);
		tweenValueAuto(targetX, 19, fadeTime, easingType, easingRate);
		m_motionBlurTargetIDX = targetID;
		m_motionBlurDual = dualDir;
		m_motionBlurFollowEaseX = followEase;
		m_motionBlurRelative = relative;
		m_blurOnlyEmpty = emptyOnly;
	}
	void triggerMotionBlurY(float fadeTime, float targetY, float intensity, float fade, int targetID, float followEase,
							bool dualDir, int refChannel, int easingType, float easingRate, bool relative, bool emptyOnly)
	{
		m_blurRefChannel = refChannel;
		tweenValueAuto(fade, 48, fadeTime, 0, 0.f);
		tweenValueAuto(intensity, 47, fadeTime, 0, 0.f);
		tweenValueAuto(targetY, 20, fadeTime, easingType, easingRate);
		m_motionBlurTargetIDY = targetID;
		m_motionBlurDual = dualDir;
		m_motionBlurFollowEaseY = followEase;
		m_motionBlurRelative = relative;
		m_blurOnlyEmpty = emptyOnly;
	}
	void triggerBulge(float fadeTime, float bulge, float screenOffsetX, float screenOffsetY, float radius, int targetID,
					  int easingType, float easingRate, bool relative)
	{
		tweenValueAuto(bulge, 21, fadeTime, easingType, easingRate);
		tweenValueAuto(screenOffsetX, 22, fadeTime, easingType, easingRate);
		tweenValueAuto(screenOffsetY, 23, fadeTime, easingType, easingRate);
		tweenValueAuto(radius, 24, fadeTime, easingType, easingRate);
		m_bulgeRelative = relative;
		m_bulgeTargetID = targetID;
	}
	void triggerPinchX(float fadeTime, float targetX, float screenOffsetX, float radius, float modifier, bool target, int targetID,
					   int easingType, float easingRate, bool relative)
	{
		tweenValueAuto(targetX, 25, fadeTime, easingType, easingRate);
		tweenValueAuto(screenOffsetX, 27, fadeTime, easingType, easingRate);
		tweenValueAuto(radius, 29, fadeTime, easingType, easingRate);
		tweenValueAuto(modifier, 30, fadeTime, easingType, easingRate);
		m_pinchTargetIDX = targetID;
		m_pinchTargetEnabledX = target;
		m_pinchRelative = relative;
	}
	void triggerPinchY(float fadeTime, float targetY, float screenOffsetY, float radius, float modifier, bool target, int targetID,
					   int easingType, float easingRate, bool relative)
	{
		tweenValueAuto(targetY, 26, fadeTime, easingType, easingRate);
		tweenValueAuto(screenOffsetY, 28, fadeTime, easingType, easingRate);
		tweenValueAuto(radius, 29, fadeTime, easingType, easingRate);
		tweenValueAuto(modifier, 31, fadeTime, easingType, easingRate);
		m_pinchTargetIDY = targetID;
		m_pinchTargetEnabledY = target;
		m_pinchRelative = relative;
	}
	void triggerGrayscale(float fadeTime, float target, bool useLuminance, int tintChannel, int easingType, float easingRate)
	{
		m_grayscaleUseLum = useLuminance;
		if (tintChannel >= 0) m_grayscaleTintChannel = tintChannel;
		tweenValueAuto(target, 32, fadeTime, easingType, easingRate);
	}
	void triggerSepia(float fadeTime, float target, int easingType, float easingRate)
	{
		tweenValueAuto(target, 33, fadeTime, easingType, easingRate);
	}
	void triggerInvertColor(float fadeTime, float target, float r, float g, float b, bool editRGB, bool tweenRGB, bool clampRGB,
							int easingType, float easingRate)
	{
		if (editRGB)
		{
			m_invertColorClampRGB = clampRGB;
			if (tweenRGB)
			{
				tweenValueAuto(r, 35, fadeTime, easingType, easingRate);
				tweenValueAuto(g, 36, fadeTime, easingType, easingRate);
				tweenValueAuto(b, 37, fadeTime, easingType, easingRate);
			}
			else
			{
				m_invertColorR = r;
				m_invertColorG = g;
				m_invertColorB = b;
			}
		}
		tweenValueAuto(target, 34, fadeTime, easingType, easingRate);
	}
	void triggerHueShift(float fadeTime, float degrees, int easingType, float easingRate)
	{
		tweenValueAuto(degrees, 38, fadeTime, easingType, easingRate);
	}
	void triggerColorChange(float fadeTime, float cr, float cg, float cb, float br, float bg, float bb, int easingType, float easingRate)
	{
		tweenValueAuto(br, 42, fadeTime, easingType, easingRate);
		tweenValueAuto(bg, 43, fadeTime, easingType, easingRate);
		tweenValueAuto(bb, 44, fadeTime, easingType, easingRate);
		tweenValueAuto(cr, 39, fadeTime, easingType, easingRate);
		tweenValueAuto(cg, 40, fadeTime, easingType, easingRate);
		tweenValueAuto(cb, 41, fadeTime, easingType, easingRate);
	}
	void triggerSplitScreenRows(float fadeTime, float targetY, int easingType, float easingRate)
	{
		tweenValueAuto(targetY, 45, fadeTime, easingType, easingRate);
	}
	void triggerSplitScreenCols(float fadeTime, float targetX, int easingType, float easingRate)
	{
		tweenValueAuto(targetX, 46, fadeTime, easingType, easingRate);
	}

	// ShaderLayer::updateShockWaveCenter (:657208) / updateShockLineCenter (:657440)
	void updateShockWaveCenter(ax::Vec2 c)
	{
		if (!m_shockWaveCenterDirty) return;
		if (!m_shockWaveCenterMoving) m_shockWaveCenterDirty = false;
		m_shockWaveCenter = c;
	}
	void updateShockLineCenter(ax::Vec2 c)
	{
		if (!m_shockLineCenterDirty) return;
		if (!m_shockLineCenterMoving) m_shockLineCenterDirty = false;
		m_shockLineCenter = c;
	}
	// ShaderLayer::updateMotionBlurSpeedX/Y (:658670 / :658701)
	void updateMotionBlurSpeedX(float x, float dt)
	{
		float e = m_motionBlurFollowEaseX, v = x;
		if (e > 1.f)
		{
			if (dt > 0.f) e = e / dt;
			v = m_motionBlurSpeedX + (x - m_motionBlurSpeedX) / e;
		}
		m_motionBlurSpeedX = v;
	}
	void updateMotionBlurSpeedY(float y, float dt)
	{
		float e = m_motionBlurFollowEaseY, v = y;
		if (e > 1.f)
		{
			if (dt > 0.f) e = e / dt;
			v = m_motionBlurSpeedY + (y - m_motionBlurSpeedY) / e;
		}
		m_motionBlurSpeedY = v;
	}

	// ------------------------------------------------------------------ per-frame math (performCalculations etc.)
	// What the ShaderLayer reads from its game layer each frame.
	float m_objectLayerScale = 1.f;               // fabsf(m_gameLayer->m_objectLayer->getScale()) - the camera zoom
	std::function<ax::Vec2(ax::Vec2)> m_toNode;   // object-layer point -> ShaderLayer node space (screen points)
	ax::Vec2 m_pixelOffset{0.f, 0.f};             // the global `pixelOffset` (prepareTargetContainer)
	float rel(bool relative) const { return relative ? std::fabs(m_objectLayerScale) : 1.f; }

	// ShaderLayer::setupShader, PC 2.2081 (0x481da0): an RT of the GL frame (pixels); frame/winSize scale; frame aspect
	void setupShader(ax::Size frame, ax::Size winSize)
	{
		m_screenSize = frame;
		m_scaleFactor = frame.height / winSize.height;
		m_aspectRatio = 1.f / (frame.height / frame.width);
		// m_shockWaveTimeMult = (1 / getScreenScaleFactorW) * G, G = global 0x6c2c70 (static init 0x72a0)
		const float kG = 1.f / (960.f / std::sqrt(1331200.f));
		m_shockWaveTimeMult = (1.f / (winSize.width / 480.f)) * kG;   // getScreenScaleFactorW = winSize.w / 480
		m_targetTextureSizeExtra = ax::Size(0.f, 0.f);
		m_textureContentSize = frame;   // (the RT sprite's texture size; only preSplitScreen reads it)
		m_targetTextureSize = frame;
	}
	static float kG() { return 1.f / (960.f / std::sqrt(1331200.f)); }

	// random2d / randomRange (:656409 / :656433)
	static float random2d(ax::Vec2 p)
	{
		const float v = std::sin(p.y * 4.1414f + p.x * 12.99f) * 43758.5453f;
		return v - std::floor(v);
	}
	static float randomRange(ax::Vec2 p, float a, float b) { return a + random2d(p) * (b - a); }

	// prePixelateShader, PC (0x4860a0): only the texture-scale state is ported, not the RT internal-scale half (2912)
	void prePixelateShader()
	{
		const bool pixelating = m_pixelateTargetX > 1.f || m_pixelateTargetY > 1.f;   // (+ action tags 9/10: GD never runs those)
		if (pixelating) m_usesShaders = true;
		m_pixelatePixelating = pixelating;
		if (m_pixelateTargetX < 1.f) m_pixelateTargetX = 1.f;
		if (m_pixelateTargetY < 1.f) m_pixelateTargetY = 1.f;
		const float s = pixelating ? rel(m_pixelateRelative) * m_scaleFactor : 1.f;
		const float x = s * m_pixelateTargetX, y = s * m_pixelateTargetY;
		m_textureScaleX = 1.f / x;
		m_textureScaleY = 1.f / y;
	}
	// preCommonShader, PC (inlined in performCalculations 0x4880fb..)
	void preCommonShader()
	{
		setU("_blurRefColor", m_blurRefColor.r / 255.f, m_blurRefColor.g / 255.f, m_blurRefColor.b / 255.f);
		setU("_blurUseRef", m_minBlendingLayer > 1 ? 1.f : 0.f);
		setU("_blurIntensity", m_blurIntensity + 1.f);
		setU("_textureScale", m_textureScaleX, m_textureScaleY);
		setU("_textureScaleInv", 1.f / m_textureScaleX, 1.f / m_textureScaleY);
		setU("_blurOnlyEmpty", m_minBlendingLayer > 1 ? (float)m_blurOnlyEmpty : 0.f);
		const float aspect = m_screenSize.height / m_screenSize.width;
		setU("_screenAspect", aspect);
		setU("_screenAspectInv", 1.f / aspect);
	}
	// preShockWaveShader (:657279; PC 0x484550 identical up to double precision, which this follows)
	void preShockWaveShader()
	{
		const float v2 = m_shockWaveStartTime;
		if (!(v2 > 0.f))
		{
			setU("_shockWaveTime", 0.f);
			return;
		}
		const double now = m_time;
		const float v6 = (float)((double)m_shockWaveTime + (now - (double)v2) * (double)m_shockWaveSpeed);
		m_shockWaveTime = v6;
		m_shockWaveStartTime = (float)now;
		if (!(m_shockWaveStrength > 0.f))
		{
			setU("_shockWaveTime", 0.f);
			return;
		}
		m_usesShaders = true;
		const float v11 = std::fmax(0.001f, m_shockWaveThickness) * 0.2f;
		const float v12 = v6 + m_shockWaveTimeOffset * 0.1f;
		const float v13 = m_shockWaveInvert ? 1.f : v12;
		const float v14 = v12 * v13 - v11 * m_shockWaveFadeIn;
		float v15 = v14 - v11;
		if (v14 <= v15) v15 = v14;
		float v16 = v15 - v11 * m_shockWaveFadeOut;
		if (v15 <= v16) v16 = v15;
		const float v20 = 22.f / std::fmax(0.001f, m_shockWaveWidth);
		const float v21 = (v14 + v11 * m_shockWaveFadeIn) + 0.001f;
		const float v24 = rel(m_shockWaveRelative) * m_shockWaveTimeMult;
		m_shockWaveTime1 = v21 * v24;
		m_shockWaveTime2 = v14 * v24;
		m_shockWaveTime3 = (float)(((double)v15 + 0.001) * (double)v24);
		m_shockWaveTime4 = v16 * v24;
		m_shockWaveMaxDistVal = m_shockWaveMaxSize == 0.f ? 0.f : (float)(1.0 / ((double)m_shockWaveMaxSize * 0.5 * (double)v24));
		m_shockWaveMinSizeL = (v24 * m_shockWaveInner) * 0.5f;
		m_shockWaveMaxSizeL = v24 * m_shockWaveOuter;
		setU("_shockWaveTime", v12 * v20);
		setU("_shockWaveTime1", m_shockWaveTime1);
		setU("_shockWaveTime2", m_shockWaveTime2);
		setU("_shockWaveTime3", m_shockWaveTime3);
		setU("_shockWaveTime4", m_shockWaveTime4);
		setU("_shockWaveStrength", ((m_shockWaveStrength * 0.1f) * std::fmin(m_textureScaleX, m_textureScaleY)) * v24);
		setU("_shockWaveWaves", v20 / v24);
		setU("_shockWaveInvert", (float)m_shockWaveInvert);
		setU("_shockWaveMinSize", m_shockWaveMinSizeL);
		setU("_shockWaveMaxSize", m_shockWaveMaxSizeL);
		setU("_shockWaveMaxDistVal", m_shockWaveMaxDistVal);
	}
	// preShockLineShader (:657511; PC 0x4850a0 identical up to double precision)
	void preShockLineShader()
	{
		const double v1 = m_shockLineStartTime;
		if (v1 == 0.0)
		{
			setU("_shockLineTime", 0.f);
			return;
		}
		const double now = m_time;
		m_shockLineStartTime = now;
		const float v8 = (float)((double)m_shockLineTime + (now - v1) * (double)m_shockLineSpeed);
		m_shockLineTime = v8;
		if (!(m_shockLineStrength > 0.f))
		{
			setU("_shockLineTime", 0.f);
			return;
		}
		m_usesShaders = true;
		const float v13 = std::fmax(0.001f, m_shockLineThickness) * 0.2f;
		const float v14 = v13 * m_shockLineFadeIn, v15 = v13 * m_shockLineFadeOut;
		float v16 = v8 + m_shockLineTimeOffset * 0.1f;
		if (m_shockLineInvert) v16 = (m_shockLineDual ? 0.5f : 1.f) * ((v13 + v14) + v15) - v16;
		const float v19 = v16 - v14;
		float v20 = v19 - v13;
		if (v19 <= v20) v20 = v19;
		float v21 = v20 - v15;
		if (v20 <= v21) v21 = v20;
		const float v22 = 22.f / std::fmax(0.001f, m_shockLineWidth);
		const float v25 = rel(m_shockLineRelative) * m_shockWaveTimeMult;
		m_shockLineTime1 = ((v19 + v14) + 0.001f) * v25;
		m_shockLineTime2 = v19 * v25;
		m_shockLineTime3 = (float)(((double)v20 + 0.001) * (double)v25);
		m_shockLineTime4 = v21 * v25;
		m_shockLineMaxDistVal = m_shockLineMaxSize == 0.f ? 0.f : (float)(1.0 / ((double)m_shockLineMaxSize * 0.5 * (double)v25));
		setU("_shockLineTime", v16 * v22);
		setU("_shockLineTime1", m_shockLineTime1);
		setU("_shockLineTime2", m_shockLineTime2);
		setU("_shockLineTime3", m_shockLineTime3);
		setU("_shockLineTime4", m_shockLineTime4);
		setU("_shockLineStrength", ((m_shockLineStrength * 0.01f) * m_textureScaleX) * v25, ((m_shockLineStrength * 0.01f) * m_textureScaleY) * v25);
		setU("_shockLineWaves", v22 / v25);
		setU("_shockLineAxis", (float)m_shockLineAxis);
		setU("_shockLineDirection", (float)m_shockLineDirection);
		setU("_shockLineDual", (float)m_shockLineDual);
		setU("_shockLineMaxDistVal", m_shockLineMaxDistVal);
	}
	// preGlitchShader, PC (0x4855b0): bot/top and the colour offset's y in units of the frame aspect
	void preGlitchShader()
	{
		if (!(m_glitchStrength > 0.f))
		{
			setU("_glitchTop", 0.f);
			return;
		}
		m_usesShaders = true;
		const float v7 = rel(m_glitchRelative) * m_shockWaveTimeMult;
		const float v8 = (float)std::floor((double)m_glitchSpeed * m_time * 20.0);
		const float v13 = random2d({v8, 2345.f}) * m_textureScaleY * v7;
		const float v14 = v13 + random2d({v8, 9035.f}) * m_glitchSliceHeight * m_glitchStrength * m_textureScaleY * v7;
		const float v16 = m_glitchStrength * m_glitchMaxSliceXOff * 0.02f * m_textureScaleY * v7;
		const float xoff = randomRange({v8, 9625.f}, -v16, v16);
		const float cx = m_glitchStrength * m_glitchMaxColXOff * 0.02f * m_textureScaleX * v7;
		const float cy = m_glitchStrength * m_glitchMaxColYOff * 0.02f * m_textureScaleY * v7;
		const ax::Vec2 col(randomRange({v8, 9545.f}, -cx, cx), randomRange({v8, 7205.f}, -cy, cy));
		const float rnd = random2d({v8, 9545.f});
		setU("_glitchBot", m_aspectRatio * v13);
		setU("_glitchTop", (std::floor(v14) + v14) * m_aspectRatio);
		setU("_glitchXOffset", xoff);
		setU("_glitchColOffset", col.x, col.y * m_aspectRatio);
		setU("_glitchRnd", rnd);
	}
	// preChromaticShader, PC (inlined): offsets in frame-normalised units, (scaleFactor / G) per point
	void preChromaticShader()
	{
		if (m_chromaticTargetX != 0.f || m_chromaticTargetY != 0.f) m_usesShaders = true;
		const float r = rel(m_chromaticRelative);
		const float base = m_scaleFactor / kG();
		setU("_chromaticXOff", (((base / m_targetTextureSize.width) * m_chromaticTargetX) * m_textureScaleX) * r);
		setU("_chromaticYOff", (((base / m_targetTextureSize.height) * m_chromaticTargetY) * m_textureScaleY) * r);
	}
	// preChromaticGlitchShader (:657917; PC 0x485d20: _cGHeight also / aspect)
	void preChromaticGlitchShader()
	{
		if (!m_cGEnable || (m_cGRGBOffset == 0.f && m_cGStrength == 0.f && m_cGLineStrength == 0.f))
		{
			setU("_cGRGBOffset", 0.f);
			m_cGActive = false;
			return;
		}
		m_usesShaders = true;
		m_cGActive = true;
		const float v7 = rel(m_cGRelative) * m_shockWaveTimeMult;
		const double now = m_time;
		const float v9 = (float)((double)m_cGTime + (now - (double)m_cGStartTime) * (double)m_cGSpeed);
		const int v10 = (int)v9 % 1000;
		const float v11 = v9 - (float)(int)v9;
		m_cGStartTime = (float)now;
		float v14 = m_cGRGBOffset * 0.1f;
		const float v15 = (float)((double)v10 + v11);
		float v16 = 1.f - (v7 * m_cGLineThickness) * 0.2f;
		m_cGTime = v15;
		if (v14 == 0.f) v14 = 0.001f;
		if (v16 <= 0.001f) v16 = 0.001f;
		if (m_cGLineStrength == 0.f) v16 = 0.f;
		setU("_cGRGBOffset", ((v14 * 0.1f) * m_textureScaleX) * v7);
		setU("_cGTime", v15);
		setU("_cGStrength", ((m_cGStrength * 0.02f) * m_textureScaleX) * v7);
		setU("_cGHeight", m_cGSegmentHeight / ((v7 * m_textureScaleY) * m_aspectRatio));
		setU("_cGLineThick", v16);
		setU("_cGLineStrength", m_cGLineStrength * 0.05f);
	}
	// preLensCircleShader (:658364; PC identical)
	void preLensCircleShader()
	{
		if (m_lensCircleStrength > 0.f) m_usesShaders = true;
		if (!(m_lensCircleStrength > 0.f))
		{
			setU("_lensCircleStrength", 0.f);
			return;
		}
		float fade = m_lensCircleFade;
		float v8 = (rel(m_lensCircleRelative) * m_lensCircleSize) * m_shockWaveTimeMult;
		if (fade < 0.f) fade = 0.f;
		float v9 = v8 - fade;
		if (v9 < 0.f) v9 = 0.f;
		if (v8 < 0.f) v8 = 0.f;
		setU("_lensCircleStart", v9);
		setU("_lensCircleEnd", v8);
		setU("_lensCircleStrength", m_lensCircleStrength);
		setU("_lensCircleTint", m_lensCircleTint.r / 255.f, m_lensCircleTint.g / 255.f, m_lensCircleTint.b / 255.f);
		setU("_lensCircleAdditive", (float)m_lensCircleAdditive);
	}
	// preRadialBlurShader (:658462)
	void preRadialBlurShader()
	{
		if (m_radialBlurSize != 0.f) m_usesShaders = true;
		if (m_radialBlurSize == 0.f)
		{
			setU("_radialBlurValue", 0.f);
			return;
		}
		setU("_radialBlurValue", (float)((double)m_radialBlurSize * 0.111111111 * 0.200000003));
		float f = m_radialBlurFade * 0.2f;
		if (f > 0.2f) f = 0.2f;
		else if (f <= 0.f) f = 0.f;
		setU("_blurFade", f);
	}
	// preBulgeShader (:658762) - the rest is in updateEffectOffsets
	void preBulgeShader()
	{
		if (m_bulgeValue > 0.f) m_usesShaders = true;
		if (m_bulgeValue <= 0.f) setU("_bulgeValue", 0.f);
	}
	// prePinchShader (:658822)
	void prePinchShader()
	{
		if (m_pinchTargetX != 0.f || m_pinchTargetY != 0.f) m_usesShaders = true;
	}
	// preMotionBlurShader (:658550; PC 0x486d30: the y value also x aspect)
	void preMotionBlurShader()
	{
		if (m_motionBlurTargetX != 0.f || m_motionBlurTargetY != 0.f) m_usesShaders = true;
		if (m_motionBlurTargetX == 0.f && m_motionBlurTargetY == 0.f)
		{
			setU("_motionBlurValue", 0.f, 0.f);
			return;
		}
		float v4 = m_motionBlurTargetIDX ? m_motionBlurSpeedX : 1.f, v5;
		if (m_motionBlurTargetIDY)
		{
			v5 = m_motionBlurSpeedY;
			if (v4 == 0.f) v4 = 0.001f;
			if (v5 == 0.f) v5 = 0.001f;
		}
		else
		{
			if (v4 == 0.f) v4 = 0.001f;
			v5 = 1.f;
		}
		const float v7 = rel(m_motionBlurRelative), v8 = m_shockWaveTimeMult;
		setU("_motionBlurValue", ((((v4 * m_motionBlurTargetX) * 0.1f) * m_textureScaleX) * v7) * v8,
			 ((((v5 * m_motionBlurTargetY) * 0.1f) * m_textureScaleY) * v7) * v8 * m_aspectRatio);
		if (m_radialBlurSize == 0.f)
		{
			float v13 = m_motionBlurDual ? 0.2f : 0.1f;
			const float v14 = v13 * m_radialBlurFade;
			const float v15 = v14 > v13 ? v13 : v14;
			if (-v13 >= v15) v13 = -v13;
			else if (v14 <= v13) v13 = v14;
			setU("_blurFade", v13);
			setU("_motionBlurMult", 1.f / (9.f - (m_motionBlurDual ? 20.f : 36.f) * v13));
			setU("_motionBlurDual", (float)m_motionBlurDual);
		}
		else
			setU("_motionBlurMult", 1.f);
	}
	// preGrayscaleShader / preSepiaShader / preInvertColorShader / preHueShiftShader / preColorChangeShader (:658879-659117)
	void preGrayscaleShader()
	{
		if (m_grayscaleValue > 0.f) m_usesShaders = true;
		setU("_grayscaleValue", m_grayscaleValue);
		if (m_grayscaleValue > 0.f)
		{
			setU("_grayscaleUseLum", (float)m_grayscaleUseLum);
			setU("_grayscaleTint", m_grayscaleTint.r / 255.f, m_grayscaleTint.g / 255.f, m_grayscaleTint.b / 255.f);
		}
	}
	void preSepiaShader()
	{
		if (m_sepiaValue > 0.f) m_usesShaders = true;
		setU("_sepiaValue", m_sepiaValue);
	}
	void preInvertColorShader()
	{
		if (m_invertColorEditRGB > 0.f) m_usesShaders = true;
		const float v2 = m_invertColorEditRGB;
		float r = v2 * m_invertColorR, g = v2 * m_invertColorG, b = v2 * m_invertColorB;
		if (m_invertColorClampRGB)
		{
			if (r >= 1.f) r = 1.f;
			if (g >= 1.f) g = 1.f;
			if (b >= 1.f) b = 1.f;
		}
		setU("_invertColorValue", r, g, b, m_invertColorEditRGB);
	}
	void preHueShiftShader()
	{
		if (m_hueShiftDegrees != 0.f) m_usesShaders = true;
		setU("_hueShiftCosA", std::cos(m_hueShiftDegrees * 0.01745329238f));
		setU("_hueShiftSinA", std::sin(m_hueShiftDegrees * 0.01745329238f));
	}
	void preColorChangeShader()
	{
		if (m_colorChangeCR == 1.f && m_colorChangeCG == 1.f && m_colorChangeCB == 1.f && m_colorChangeBR == 0.f &&
			m_colorChangeBG == 0.f && m_colorChangeBB == 0.f)
		{
			setU("_colorChangeC", 0.f, 0.f, 0.f);
			return;
		}
		m_usesShaders = true;
		setU("_colorChangeC", m_colorChangeCR > 0.001f ? m_colorChangeCR : 0.001f, m_colorChangeCG, m_colorChangeCB);
		setU("_colorChangeB", m_colorChangeBR, m_colorChangeBG, m_colorChangeBB);
	}
	// preSplitScreenShader, PC (0x487d90)
	void preSplitScreenShader()
	{
		const bool active = m_splitTargetRows != 0.f || m_splitTargetCols != 0.f;
		if (active) m_usesShaders = true;
		m_splitActive = active;
		const float rowmod = m_splitTargetRows + 1.f, colmod = m_splitTargetCols + 1.f;
		setU("_rowmod", rowmod);
		setU("_colmod", colmod);
		setU("_rowmodCalc", (float)((1.0 - (double)rowmod) * (double)m_textureScaleY));
		setU("_colmodCalc", (float)((1.0 - (double)colmod) * (double)m_textureScaleX));
		if (!m_splitActive) return;
		const float xs = -((m_pixelOffset.x / m_textureContentSize.width) * m_textureScaleX);
		const float ys = -((m_pixelOffset.y / m_textureContentSize.height) * m_textureScaleY);
		const float xr = (xs + 1.f) - xs, yr = (ys + 1.f) - ys;
		setU("_splitXStart", xs);
		setU("_splitXRange", xr);
		setU("_splitXRangeMult", (float)(1.0 / (double)xr));
		setU("_splitYStart", ys);
		setU("_splitYRange", yr);
		setU("_splitYRangeMult", (float)(1.0 / (double)yr));
	}
	// ShaderLayer::performCalculations (:659573 / PC 0x4880b0): only when the clock moved
	void performCalculations()
	{
		if (m_prevTime == m_time) return;
		m_prevTime = m_time;
		m_usesShaders = false;
		prePixelateShader();
		preCommonShader();
		preShockWaveShader();
		preShockLineShader();
		preGlitchShader();
		preChromaticShader();
		preChromaticGlitchShader();
		preLensCircleShader();
		preRadialBlurShader();
		preBulgeShader();
		prePinchShader();
		preMotionBlurShader();
		preGrayscaleShader();
		preSepiaShader();
		preInvertColorShader();
		preHueShiftShader();
		preColorChangeShader();
		preSplitScreenShader();
	}

	// ShaderLayer::objectPosToShaderPos, PC (0x482d70): object-layer point -> node / targetTextureSize * scaleFactor
	ax::Vec2 objectPosToShaderPos(ax::Vec2 pos) const
	{
		const ax::Vec2 node = m_toNode ? m_toNode(pos) : pos;
		ax::Vec2 out(node.x / m_targetTextureSize.width, node.y / m_targetTextureSize.height);
		out = out * m_scaleFactor;
		// GD divides by textureScale, but its target container is scaled by it too; OpenDash's m_toNode sees the unscaled layer.
		return out;
	}
	// rotatePoint (PC 0x482e40)
	static void rotatePoint(ax::Vec2& p, float deg, ax::Vec2 pivot)
	{
		if (deg == 0.f) return;
		const float a = deg * 0.0174532925f;
		const float dx = p.x - pivot.x, dy = p.y - pivot.y;
		p.x = std::cos(a) * dx - std::sin(a) * dy + pivot.x;
		p.y = std::cos(a) * dy + std::sin(a) * dx + pivot.y;
	}
	// ShaderLayer::updateEffectOffsets, PC (0x482f30) - per visit; pos = pixelOffset + extra / 2
	void updateEffectOffsets(ax::Vec2 pos)
	{
		const ax::Vec2 half(0.5f, 0.5f);
		const ax::Vec2 camPos = ax::Vec2(pos.x / m_screenSize.width, pos.y / m_screenSize.height) * m_scaleFactor;
		auto screenCentre = [&](float offX, float offY) {
			ax::Vec2 c((float)((double)offX * 0.5 + (double)half.x), (float)((double)offY * 0.5 + (double)half.y));
			rotatePoint(c, m_savedCameraRotation, half);
			return c - camPos;
		};
		const float diag = std::sqrt(2.f);
		if (m_shockWaveStartTime > 0.f)
		{
			const ax::Vec2 c = (m_shockWaveTarget && m_toNode) ? objectPosToShaderPos(m_shockWaveCenter)
															   : screenCentre(m_shockWaveScreenOffset.x, m_shockWaveScreenOffset.y);
			setU("_shockWaveCenter", c.x, c.y);
			const ax::Vec2 d = half - c;
			float dist = std::sqrt(d.x * d.x + d.y * d.y);
			if (m_shockWaveUnk46c) dist = m_shockWaveMaxSizeL - std::fmax(dist, m_shockWaveMinSizeL);
			const float mn = std::fmin(std::fmin(m_shockWaveTime1, m_shockWaveTime2), std::fmin(m_shockWaveTime3, m_shockWaveTime4));
			const float mx = std::fmax(std::fmax(m_shockWaveTime1, m_shockWaveTime2), std::fmax(m_shockWaveTime3, m_shockWaveTime4));
			if (((dist - diag) > mx) != ((dist + diag) > mn)) setU("_shockWaveCenter", c.x, c.y);
			else setU("_shockWaveTime", 0.f);
		}
		if (m_shockLineStartTime > 0.0)
		{
			const ax::Vec2 c = (m_shockLineTarget && m_toNode) ? objectPosToShaderPos(m_shockLineCenter)
															   : screenCentre(m_shockLineScreenOffset, m_shockLineScreenOffset);
			const ax::Vec2 d = half - c;
			float v = m_shockLineAxis ? d.y : d.x;
			if (m_shockLineDual) v = std::fabs(v);
			if (m_shockLineDirection) v = 1.f - v;
			const float mn = std::fmin(std::fmin(m_shockLineTime1, m_shockLineTime2), std::fmin(m_shockLineTime3, m_shockLineTime4));
			const float mx = std::fmax(std::fmax(m_shockLineTime1, m_shockLineTime2), std::fmax(m_shockLineTime3, m_shockLineTime4));
			if (((v - 1.f) > mx) != ((v + 1.f) > mn)) setU("_shockLineCenter", m_shockLineAxis ? c.y : c.x);
			else setU("_shockLineTime", 0.f);
		}
		if (m_lensCircleStrength > 0.f)
		{
			const ax::Vec2 c = (m_lensCircleTargetID && m_toNode) ? objectPosToShaderPos(m_lensCircleCenter)
																   : screenCentre(m_lensCircleScreenOffset.x, m_lensCircleScreenOffset.y);
			setU("_lensCircleOrigin", c.x, c.y / m_aspectRatio);
		}
		if (m_radialBlurSize != 0.f)
		{
			const ax::Vec2 c = (m_radialBlurTarget && m_toNode) ? objectPosToShaderPos(m_radialBlurCenter)
																: screenCentre(m_radialBlurScreenOffset.x, m_radialBlurScreenOffset.y);
			setU("_radialBlurCenter", c.x * m_textureScaleX, c.y * m_textureScaleY);
		}
		{
			float pY = m_pinchTargetY, pX = m_pinchTargetX;
			if (pY == 0.f) { if (pX != 0.f) pY = 0.001f; }
			else if (pX == 0.f) pX = 0.001f;
			const float r = rel(m_pinchRelative) * m_shockWaveTimeMult;
			const ax::Vec2 pinchVal(-(pX * 0.1f), -(pY * 0.1f));
			setU("_pinchValue", pinchVal.x, pinchVal.y);
			if (m_pinchTargetX != 0.f || m_pinchTargetY != 0.f)
			{
				const ax::Vec2 c = ((m_pinchTargetEnabledX || m_pinchTargetEnabledY) && m_toNode)
									   ? objectPosToShaderPos(m_pinchCenter)
									   : screenCentre(m_pinchScreenOffset.x, m_pinchScreenOffset.y);
				setU("_pinchCenterPos", c.x, c.y);
				setU("_pinchRadius", r * m_pinchRadius);
				const float modY = std::fmax(0.001f, m_pinchModifier.y), modX = std::fmax(0.001f, m_pinchModifier.x);
				setU("_pinchCalc1", modX / std::atan(-(pinchVal.x * 20.f) * modX), modY / std::atan(-(pinchVal.y * 20.f) * modY));
			}
		}
		if (m_cGActive)
		{
			ax::Vec2 c;
			if (m_cGRelativePos && m_toNode)
				c = -objectPosToShaderPos(ax::Vec2(0.f, 0.f));
			else
			{
				ax::Vec2 z(0.f, 0.f);
				rotatePoint(z, m_savedCameraRotation, half);
				c = z - camPos;
			}
			setU("_cGYOffset", c.y * m_textureScaleY);
		}
		if (m_bulgeValue > 0.f)
		{
			const ax::Vec2 c = (m_bulgeTargetID && m_toNode) ? objectPosToShaderPos(m_bulgeCenter)
															 : screenCentre(m_bulgeScreenOffset.x, m_bulgeScreenOffset.y);
			setU("_bulgeOrigin", c.x, c.y);
			const float v84 = rel(m_bulgeRelative) * m_shockWaveTimeMult;
			const float h = v84 * 0.5f * (kG() * kG());
			const float len = std::sqrt(h * h + h * h);
			float val = (float)(6.28318531 / ((double)len + (double)len) * 0.449999988 * (double)m_bulgeValue);
			val = std::fmax(0.001f, val);
			setU("_bulgeValue", val);
			setU("_bulgeValue2", len / std::tan(len * val));
			setU("_bulgeRadius", v84 * m_bulgeRadius);
		}
	}
	bool m_shockWaveUnk46c = false;   // never written by GD (read by updateEffectOffsets)
};

// The object layer: a Node whose visit can draw only the children a filter accepts (the ShaderLayer's z-range split, three filtered passes).
// Plain sprites draw like GD's CCSpriteBatchNodes (one draw per run sharing texture / blend / program); a recorded pass is replayed, patching changed quads.
class GDRangeNode : public ax::Node
{
public:
	static GDRangeNode* create()
	{
		auto* n = new GDRangeNode();
		n->init();
		n->autorelease();
		return n;
	}
	std::function<bool(ax::Node*)> filter;
	// (or, cheaper: bands[i] is child i's pass, computed once a frame for all three passes; only children of pass `band`)
	const std::vector<uint8_t>* bands = nullptr;
	uint8_t band = 0;

	// GPU translation (gd_offset_vs): a positionTextureColor run draws with the offset vertex shader
	static ax::rhi::Program* gpuProgram()
	{
		static ax::rhi::Program* p = axpm->loadProgram("custom/gd_offset_vs", "positionTextureColor_fs", ax::rhi::VertexLayoutKind::Sprite);
		return p;
	}
	// the GPU-pose program for blend bf: the discarding fragment shader where a (0,0,0,0) fragment keeps the destination
	static ax::rhi::Program* gpuProgramFor(const ax::BlendFunc& bf)
	{
		static ax::rhi::Program* d = axpm->loadProgram("custom/gd_offset_vs", "custom/gd_discard_fs", ax::rhi::VertexLayoutKind::Sprite);
		if (d && (bf.dst == ax::rhi::BlendFactor::ONE || bf.dst == ax::rhi::BlendFactor::ONE_MINUS_SRC_ALPHA)) return d;
		return gpuProgram();
	}
	static bool gpuMoveOn()
	{
		static const bool on = gpuProgram() != nullptr;
		return on;
	}
	// Occlusion pre-pass (OdOcclusion.h): every GPU run draws its quads' opaque parts depth-only first, so earlier quads under
	// them are early-depth rejected.
	static ax::rhi::Program* occProgram()
	{
		static ax::rhi::Program* p = axpm->loadProgram("custom/gd_offset_vs", "positionColor_fs", ax::rhi::VertexLayoutKind::Sprite);
		return p;
	}
	static bool occOn()
	{
		static const bool on = gpuMoveOn() && occProgram() != nullptr;
		return on;
	}
	// One blend for a GPU run's normal and additive sprites: under {ONE, ONE_MINUS_SRC_ALPHA} an additive fragment c drawn as
	// (c.rgb * c.a, 0) gives the additive result. Marked by a negative a_position.z (setOwnerZ).
	static bool unifyOn()
	{
		static const bool on = gpuMoveOn();
		return on;
	}
	static bool additiveBlend(const ax::BlendFunc& bf)
	{
		return bf.src == ax::rhi::BlendFactor::SRC_ALPHA && bf.dst == ax::rhi::BlendFactor::ONE;
	}
	static bool premulBlend(const ax::BlendFunc& bf)
	{
		return bf.src == ax::rhi::BlendFactor::ONE && bf.dst == ax::rhi::BlendFactor::ONE_MINUS_SRC_ALPHA;
	}
	// (the blend a run holding this quad draws with - its run key)
	static ax::BlendFunc runBlend(const ax::BlendFunc& bf, bool gpu)
	{
		if (gpu && unifyOn() && additiveBlend(bf)) return ax::BlendFunc::ALPHA_PREMULTIPLIED;
		return bf;
	}
	// (its stream quads carry the additive mark)
	static bool zAdditive(const ax::BlendFunc& bf) { return unifyOn() && additiveBlend(bf); }
	static bool normalBlend(const ax::BlendFunc& bf)
	{
		return bf.dst == ax::rhi::BlendFactor::ONE_MINUS_SRC_ALPHA && (bf.src == ax::rhi::BlendFactor::ONE || bf.src == ax::rhi::BlendFactor::SRC_ALPHA);
	}
	static inline uint32_t s_runTag = 0;
	// (509: the table plus MVP and u_depth fill a 16 KB uniform block, and an owner index stays below the 512 of the z encoding)
	static constexpr size_t kMaxOwners = 509;
	// the node classes drawn by Sprite::draw alone (no visit / draw override) - registered by the game layer
	static std::vector<const std::type_info*>& batchTypes()
	{
		static std::vector<const std::type_info*> v;
		return v;
	}
	// (the same test for any node, any thread: each vtable pointer classified once per thread - a type_info compare of two
	// different classes is a string compare in libstdc++)
	static bool isBatchClass(const ax::Node* c)
	{
		auto slow = [c] {
			const std::type_info& t = typeid(*c);
			for (const std::type_info* b : batchTypes())
				if (*b == t) return true;
			return false;
		};
		thread_local std::vector<std::pair<const void*, bool>> cache;
		const void* vt = *reinterpret_cast<void* const*>(c);
		for (const auto& [v, yes] : cache)
			if (v == vt) return yes;
		const bool yes = slow();
		cache.emplace_back(vt, yes);
		return yes;
	}
	// perf log counters: passes rebuilt / replayed, and why a rebuild happened
	static inline std::atomic<uint64_t> s_nullQuadsA{0};
	static inline uint64_t s_segBuilds = 0;
	static inline uint64_t s_brkWhy[8] = {};   // (perf log) run breaks at build: texture, blend, batch id, z, gpu flag, owners, -, normal visits
	static inline uint64_t s_fullWhy[6] = {};   // (perf log) whole-pass rebuilds: filter pass, re-split, no layout, new, whole-layer event, layout
	static inline uint64_t s_builds = 0, s_replays = 0, s_notices1 = 0, s_childOps = 0, s_bandChanges = 0, s_dirtyQuads = 0, s_nullQuads = 0, s_fastChildren = 0;

	GDRangeNode()
	{
		liveNodes().push_back(this);
		ax::Sprite::s_odSlotRelease = [](ax::Sprite* s) {
			if (GDRangeNode* o = findLive(s->_odSlotOwner)) o->freeSlot(s->_odSlot);
			s->_odSlot = -1;
			s->_odSlotOwner = nullptr;
		};
		ax::Node::s_odChanged = &GDRangeNode::onChanged;
		OdNotifyDefer::replay = &GDRangeNode::replayDeferred;
	}
	~GDRangeNode() override
	{
		auto& l = liveNodes();
		l.erase(std::remove(l.begin(), l.end(), this), l.end());
		_slots.forEach([this](Slot& s) {
			if (s.owner)
			{
				s.owner->_odSlot = -1;
				s.owner->_odSlotOwner = nullptr;
				if (s.owner->_odWatch == this) s.owner->_odWatch = nullptr;
			}
		});
		for (Pass& p : _passes)
		{
			for (auto& r : p.runs)
				odReleaseRun(*r);
			AX_SAFE_RELEASE(p.vb);
		}
		for (PassSet& S : _sets)
			for (auto& sp : S.segs)
			{
				for (auto& r : sp->runs)
					odReleaseRun(*r);
				for (auto& e : sp->vbs)
				{
					AX_SAFE_RELEASE(e.b);
					AX_SAFE_RELEASE(e.ob);
				}
				sp->vbs.clear();
				sp->vb = nullptr;
			}
		AX_SAFE_RELEASE(_ib);
		for (auto& [b, f] : _retired) b->release();
	}

	// structure changes rebuild the recorded segments holding them; an add is marked by its key at the next visit.
	// A z below 2^19 is GD's own z order (e.g. addChild(node, 10000) on m_objectLayer), placed above the batches.
	static int gdLayerZ(int z) { return z < (1 << 19) ? gdPackKey(z, 0, 0) : z; }
	void addChild(ax::Node* c) override { if (c->_odBulkGone) flushBulk(); s_childOps++; Node::addChild(c, gdLayerZ(c->getLocalZOrder())); added(c); _sortTail.add(c); }
	void addChild(ax::Node* c, int z) override { if (c->_odBulkGone) flushBulk(); s_childOps++; Node::addChild(c, gdLayerZ(z)); added(c); _sortTail.add(c); }
	void addChild(ax::Node* c, int z, int tag) override { if (c->_odBulkGone) flushBulk(); s_childOps++; Node::addChild(c, gdLayerZ(z), tag); added(c); _sortTail.add(c); }
	void addChild(ax::Node* c, int z, std::string_view name) override { if (c->_odBulkGone) flushBulk(); s_childOps++; Node::addChild(c, gdLayerZ(z), name); added(c); _sortTail.add(c); }
	void removeChild(ax::Node* c, bool cleanup = true) override
	{
		s_childOps++;
		_structVer++;
		if (c && c->getParent() == this)
		{
			if (fastFlipOn())   // (fast flips: a pinned sprite leaves from its home place)
				if (Slot* ps = pinnedSlot(c)) ffUnpinOnRemove(*ps, static_cast<ax::Sprite*>(c)->_odSlot);
			if (!_addedSinceVisit.erase(c) && !tryGhost(c)) markKey(c->odSortKey(), 0);
		}
		if (c && c->_odRekeyMoved) dropRekeyMoved(c);
		if (_children.empty() || !c) return;
		// (a many-object detach: done now but for the place in _children, which flushBulk takes out of all of them at once)
		if (s_bulkDepth > 0 && !_childrenIndexer && c->getParent() == this)
		{
			_sortTail.erase(c);
			resetChild(c, cleanup);
			c->_odBulkGone = true;
			_bulkGone.push_back(c);
			return;
		}
		// (a binary search by the unique sort key in the sorted prefix instead of Node::removeChild's linear getIndex)
		ssize_t idx = -1;
		const bool inTail = _sortTail.has(c);
		if (!inTail && !_sortFull)
		{
			const size_t n = _children.size(), k = n - std::min(n, _sortTail.size());
			ax::Node** a = _children.data();
			const std::int64_t key = c->odSortKey();
			ax::Node** it = std::lower_bound(a, a + k, key, [](ax::Node* x, std::int64_t v) { return x->odSortKey() < v; });
			if (it != a + k && *it == c) idx = (ssize_t)(it - a);
		}
		if (idx < 0) idx = _children.getIndex(c);
		if (inTail) _sortTail.erase(c);
		if (idx >= 0) detachChild(c, idx, cleanup);
	}
	// Detaches inside this scope leave _children at its end, in one pass (one by one is quadratic for huge layers). Nothing
	// may read the layers' children inside the scope; re-adding a child still waiting to leave flushes first.
	struct BulkRemove
	{
		BulkRemove() { s_bulkDepth++; }
		~BulkRemove()
		{
			if (--s_bulkDepth == 0)
				for (GDRangeNode* n : liveNodes()) n->flushBulk();
		}
	};
	static inline int s_bulkDepth = 0;
	// (a level of millions of objects: meshes would cost gigabytes of streams)
	static inline bool s_noMesh = false;
	void flushBulk()
	{
		if (_bulkGone.empty()) return;
		if (_bulkGone.size() < 8)
		{
			// (a few: each found and taken out, the prefix is sorted by the key a detached child still carries)
			for (ax::Node* c : _bulkGone)
			{
				const size_t n = _children.size(), k = n - std::min(n, _sortTail.size());
				ssize_t idx = -1;
				if (!_sortFull)
				{
					ax::Node** a = _children.data();
					const std::int64_t key = c->odSortKey();
					ax::Node** it = std::lower_bound(a, a + k, key, [](ax::Node* x, std::int64_t v) { return x->odSortKey() < v; });
					if (it != a + k && *it == c) idx = (ssize_t)(it - a);
				}
				if (idx < 0) idx = _children.getIndex(c);
				c->_odBulkGone = false;
				if (idx >= 0) _children.erase(idx);
			}
		}
		// (many of them - here a toggled group of thousands among ~35,000 children: one pass over the child pointers beats a
		// binary search per leaver, which reads ~15 children's keys each; by index below 1/32)
		else
		{
			if (_bulkGone.size() * 32 > _children.size() || !bulkByIndex()) bulkCompactByFlag();
		}
		_bulkGone.clear();
	}
	// (order kept: the sorted prefix stays sorted, the unsorted tail last; the detached ones are moved behind them and erased)
	void bulkCompactByFlag()
	{
		ax::Node** a = _children.data();
		const size_t n = _children.size();
		size_t w = 0;
		// (the detached ones as an open-addressing pointer set, so the pass doesn't read every child)
		{
			static thread_local std::vector<ax::Node*> set;
			size_t cap = 64;
			while (cap < _bulkGone.size() * 4) cap <<= 1;
			set.assign(cap, nullptr);
			const size_t mask = cap - 1;
			auto slot = [mask](ax::Node* p) { return (size_t)(((uintptr_t)p >> 4) * 0x9E3779B97F4A7C15ull >> 20) & mask; };
			for (ax::Node* c : _bulkGone)
			{
				size_t h = slot(c);
				while (set[h] && set[h] != c) h = (h + 1) & mask;
				set[h] = c;
			}
			for (size_t i = 0; i < n; i++)
			{
				ax::Node* c = a[i];
				size_t h = slot(c);
				bool gone = false;
				while (ax::Node* s = set[h])
				{
					if (s == c) { gone = true; break; }
					h = (h + 1) & mask;
				}
				if (!gone) a[w++] = c;
			}
		}
		std::memcpy(a + w, _bulkGone.data(), _bulkGone.size() * sizeof(ax::Node*));
		for (ax::Node* c : _bulkGone) c->_odBulkGone = false;
		_children.erase(_children.begin() + (ssize_t)w, _children.end());
	}
	// The same without reading every child: a detached child is found by its unique key in the sorted prefix, the rest by
	// pointer behind it. False (nothing changed) when not every one is found that way.
	bool bulkByIndex()
	{
		if (_sortFull) return false;
		ax::Node** a = _children.data();
		const size_t n = _children.size(), m = _bulkGone.size(), T = std::min(n, _sortTail.size());
		const size_t lim = n > T + m ? n - T - m : 0;
		static thread_local std::vector<size_t> idx;
		static thread_local std::vector<ax::Node*> rest;
		idx.clear();
		rest.clear();
		for (ax::Node* c : _bulkGone)
		{
			const std::int64_t key = c->odSortKey();
			ax::Node** it = std::lower_bound(a, a + lim, key, [](ax::Node* x, std::int64_t v) { return x->odSortKey() < v; });
			if (it != a + lim && *it == c) idx.push_back((size_t)(it - a));
			else rest.push_back(c);
		}
		if (!rest.empty())
		{
			std::sort(rest.begin(), rest.end());
			for (size_t i = lim; i < n; i++)
				if (std::binary_search(rest.begin(), rest.end(), a[i])) idx.push_back(i);
		}
		if (idx.size() != m) return false;
		std::sort(idx.begin(), idx.end());
		for (size_t j = 1; j < m; j++)
			if (idx[j] == idx[j - 1]) return false;
		size_t w = idx[0], j = 0;
		for (size_t i = idx[0]; i < n; i++)
		{
			if (j < m && i == idx[j]) { j++; continue; }
			a[w++] = a[i];
		}
		std::memcpy(a + w, _bulkGone.data(), m * sizeof(ax::Node*));
		for (ax::Node* c : _bulkGone) c->_odBulkGone = false;
		_children.erase(_children.begin() + (ssize_t)w, _children.end());
		return true;
	}
	void dropRekeyMoved(ax::Node* c)
	{
		c->_odRekeyMoved = false;
		for (size_t i = 0; i < _rekeyMoved.size(); i++)
			if (_rekeyMoved[i] == c) { _rekeyMoved[i] = _rekeyMoved.back(); _rekeyMoved.pop_back(); break; }
	}
	void clearRekeyMoved()
	{
		for (ax::Node* n : _rekeyMoved) n->_odRekeyMoved = false;
		_rekeyMoved.clear();
	}
	void removeAllChildrenWithCleanup(bool cleanup) override { if (fastFlipOn()) ffClearAll(); clearRekeyMoved(); flushBulk(); _epoch++; _structVer++; _addedSinceVisit.clear(); _sortTail.clear(); _sortFull = true; Node::removeAllChildrenWithCleanup(cleanup); }
	void reorderChild(ax::Node* c, int z) override { s_childOps++; Node::reorderChild(c, z); }   // (Node::reorderChild reports the re-key)
	void odChildRekeyed(ax::Node* c, std::int64_t oldKey) override
	{
		if (fastFlipOn()) ffRekeyed(c);   // (fast flips: a pinned sprite's key set from outside - one place again)
		_structVer++;
		// (a prefix child whose key changed: taken out of the prefix and merged in with the tail at the next sort - the keys are
		// unique, so the order is the full sort's)
		if (!_sortTail.has(c) && !_sortFull)
		{
			if (_childrenIndexer) _sortFull = true;
			else if (!c->_odRekeyMoved)
			{
				c->_odRekeyMoved = true;
				_rekeyMoved.push_back(c);
			}
		}
		if (_addedSinceVisit.has(c)) return;   // (marked at the visit)
		markKey(oldKey, 1);
		markKey(c->odSortKey(), 1);
	}
	uint32_t structureEpoch() const { return _structVer; }   // (bumped by every child / z / visibility / blend change)

	// Many children re-keyed at once (a blend flip's batch): per-child part on the pool (rekeyPar, each child once), shared state after
	// (rekeyFinish, main thread); rekeyPar true = the child joins the moved list, appended by the caller (rekeyMoved) in serial order.
	struct RekeyCtx { std::vector<uint32_t> segs; uint32_t marks = 0, count = 0; };
	bool rekeyBulkOK() const
	{
		return !_childrenIndexer;
	}
	bool rekeyPar(ax::Node* c, int z, uint32_t arrival, RekeyCtx& x) const
	{
		const std::int64_t oldKey = c->odSortKey();
		c->odSetKeyQuiet(z, arrival);
		if (c->odSortKey() == oldKey) return false;   // (setLocalZOrderAndArrival: no change, nothing reported)
		x.count++;
		bool moved = false;
		if (!_sortTail.has(c) && !_sortFull && !c->_odRekeyMoved)
		{
			c->_odRekeyMoved = true;
			moved = true;
		}
		if (_addedSinceVisit.has(c)) return moved;
		x.marks += 2;
		if (_segStart.empty()) return moved;
		for (const std::int64_t key : {oldKey, c->odSortKey()})
		{
			size_t k = (size_t)(std::upper_bound(_segStart.begin(), _segStart.end(), key) - _segStart.begin());
			x.segs.push_back((uint32_t)(k ? k - 1 : 0));
		}
		return moved;
	}
	void rekeyMoved(ax::Node* c) { _rekeyMoved.push_back(c); }
	void rekeyFinish(RekeyCtx& x)
	{
		if (!x.count) return;
		_reorderChildDirty = true;
		_structVer += x.count;
		s_mkWhy[1] += x.marks;
		if (ax::g_axOdSlotOn) ax::g_axOdSlot[17] += (float)x.marks;
		_structVer += x.marks;
		for (uint32_t k : x.segs) _segVer[k]++;
		x.segs.clear();
		x.marks = x.count = 0;
	}

	// Node::sortAllChildren's result (the key is unique) without a full sort: the sorted prefix stays, the rest is merged in
	void sortAllChildren() override
	{
		flushBulk();
		// (re-keyed children moved behind the tail: merged with it below without joining the _sortTail set - the merge only needs
		// them among the last children)
		size_t extraTail = 0;
		if (!_rekeyMoved.empty())
		{
			if (_sortFull || _childrenIndexer) clearRekeyMoved();
			else
			{
				// [sorted prefix minus the moved][tail][moved]: the moved join the tail (no reference changes, only places)
				ax::Node** a = _children.data();
				const size_t n = _children.size(), t = std::min(n, _sortTail.size()), k = n - t;
				size_t w = 0;
				// (each child's flag read on the pool into a byte per child - a pointer chase per child serially was most of a blend
				// flip's sort - then compacted from the bytes)
				if (k >= 8192 && OdPool::get().threads() > 1)
				{
					static std::vector<uint8_t> mv;
					mv.resize(k);
					OdPool::get().run(k, 2048, [&](size_t b0, size_t e0) {
						for (size_t i = b0; i < e0; i++)
						{
							if (i + 16 < e0) OD_PREFETCH(a[i + 16]);
							mv[i] = a[i]->_odRekeyMoved ? 1 : 0;
						}
					});
					for (size_t i = 0; i < k; i++)
						if (!mv[i]) a[w++] = a[i];
				}
				else
					for (size_t i = 0; i < k; i++)
						if (!a[i]->_odRekeyMoved) a[w++] = a[i];
				const size_t m = k - w;
				if (m != _rekeyMoved.size()) { clearRekeyMoved(); _sortFull = true; }   // (defensive: not all in the prefix)
				else
				{
					std::memmove(a + w, a + k, t * sizeof(ax::Node*));
					for (size_t j = 0; j < m; j++)
					{
						a[w + t + j] = _rekeyMoved[j];
						_rekeyMoved[j]->_odRekeyMoved = false;
					}
					extraTail = m;
					_rekeyMoved.clear();
				}
			}
		}
		if (!_reorderChildDirty && !extraTail) return;
		static const bool full = odGetenv("OPENDASH_FULLSORT") != nullptr;
		auto b = _children.begin(), e = _children.end();
		const auto less = [](ax::Node* x, ax::Node* y) { return x->odSortKey() < y->odSortKey(); };
		if (full) std::sort(b, e, less);
		else if (!_sortFull && _sortTail.size() + extraTail <= _children.size())
		{
			// only children appended since the last sort can be out of place: sort the tail (stable) and merge it in by binary
			// search, moving the prefix in blocks. Same order as stable_sort + inplace_merge.
			ax::Node** a = _children.data();
			const size_t n = _children.size(), t = _sortTail.size() + extraTail, k = n - t;
			static std::vector<std::pair<std::int64_t, ax::Node*>> tail;
			tail.resize(t);
			if (t >= 4096 && OdPool::get().threads() > 1)
				OdPool::get().run(t, 1024, [&](size_t b0, size_t e0) {
					for (size_t i = b0; i < e0; i++)
					{
						if (i + 16 < e0) OD_PREFETCH(a[k + i + 16]);
						tail[i] = {a[k + i]->odSortKey(), a[k + i]};
					}
				});
			else
				for (size_t i = 0; i < t; i++) tail[i] = {a[k + i]->odSortKey(), a[k + i]};
			// (stable order = key, then place in the tail. Already sorted - a re-keyed block arrives in key order - costs one
			// pass; otherwise an index-tied std::sort in a kept buffer: std::stable_sort took a fresh temporary buffer each call)
			if (!std::is_sorted(tail.begin(), tail.end(), [](const auto& x, const auto& y) { return x.first < y.first; }))
			{
				struct TK { std::int64_t key; uint32_t pos; ax::Node* n; };
				static std::vector<TK> tk;
				tk.resize(t);
				const auto byKeyPos = [](const TK& x, const TK& y) { return x.key != y.key ? x.key < y.key : x.pos < y.pos; };
				// (a blend flip's moved block comes in object order: each z order (key high word) already in key order, interleaved. A stable bucket
				// pass by z order, each bucket sorted only if needed, equals the full sort in linear time. Over 64 z orders: the full sort)
				static std::vector<int32_t> zs;
				zs.clear();
				bool bucket = true;
				{
					int32_t lastZ = 0;
					bool have = false;
					for (size_t i = 0; i < t && bucket; i++)
					{
						const int32_t z = (int32_t)(tail[i].first >> 32);
						if (have && z == lastZ) continue;
						have = true;
						lastZ = z;
						if (std::find(zs.begin(), zs.end(), z) == zs.end())
						{
							zs.push_back(z);
							if (zs.size() > 64) bucket = false;
						}
					}
				}
				if (bucket)
				{
					std::sort(zs.begin(), zs.end());
					static std::vector<uint32_t> at;
					at.assign(zs.size() + 1, 0);
					auto bi = [&](int32_t z) { return (size_t)(std::lower_bound(zs.begin(), zs.end(), z) - zs.begin()); };
					for (size_t i = 0; i < t; i++) at[bi((int32_t)(tail[i].first >> 32)) + 1]++;
					for (size_t b = 0; b < zs.size(); b++) at[b + 1] += at[b];
					static std::vector<uint32_t> w;
					w.assign(at.begin(), at.end() - 1);
					for (size_t i = 0; i < t; i++) tk[w[bi((int32_t)(tail[i].first >> 32))]++] = {tail[i].first, (uint32_t)i, tail[i].second};
					for (size_t b = 0; b < zs.size(); b++)
						if (!std::is_sorted(tk.begin() + at[b], tk.begin() + at[b + 1], byKeyPos)) std::sort(tk.begin() + at[b], tk.begin() + at[b + 1], byKeyPos);
				}
				else
				{
					for (size_t i = 0; i < t; i++) tk[i] = {tail[i].first, (uint32_t)i, tail[i].second};
					std::sort(tk.begin(), tk.end(), byKeyPos);
				}
				for (size_t i = 0; i < t; i++) tail[i] = {tk[i].key, tk[i].n};
			}
			size_t hiP = k;   // prefix [0, hiP) not yet moved
			size_t w = n;     // write cursor (exclusive)
			// (the tail keys come largest first and hiP only shrinks: each search gallops down from hiP - O(log gap) instead of
			// O(log n) child reads; same position as upper_bound over [0, hiP))
			for (size_t j = t; j-- > 0;)
			{
				const std::int64_t key = tail[j].first;
				size_t lo = 0, hi = hiP;   // (the answer is in [lo, hi])
				{
					size_t step = 1;
					while (step <= hiP && a[hiP - step]->odSortKey() > key)
					{
						hi = hiP - step;
						step <<= 1;
					}
					lo = step <= hiP ? hiP - step : 0;
				}
				ax::Node** pos = std::upper_bound(a + lo, a + hi, key, [](std::int64_t v, ax::Node* x) { return v < x->odSortKey(); });
				const size_t p = (size_t)(pos - a);
				const size_t blk = hiP - p;
				if (blk) std::memmove(a + w - blk, a + p, blk * sizeof(ax::Node*));
				w -= blk;
				a[--w] = tail[j].second;
				hiP = p;
			}
		}
		else
		{
			auto k = b;
			if (k != e)
				for (++k; k != e && !less(*k, *(k - 1)); ++k)
					if (k + 8 < e) OD_PREFETCH(*(k + 8));
			if (k != e)
			{
				// (stable: one object's parts at the same z keep their insertion order, as GD draws them)
				std::stable_sort(k, e, less);
				std::inplace_merge(b, k, e, less);
			}
		}
		_sortTail.clear();
		_sortFull = false;
		odSortDone();
	}

	void visit(ax::Renderer* renderer, const ax::Mat4& parentTransform, uint32_t parentFlags) override
	{
		if (!_visible) return;
		const bool filtered = filter || bands;
		// every filtered pass recomputes the children's transforms (a later pass would otherwise miss this frame's move)
		const uint32_t flags = filtered ? processParentFlags(parentTransform, parentFlags | FLAGS_TRANSFORM_DIRTY) | FLAGS_TRANSFORM_DIRTY
										: processParentFlags(parentTransform, parentFlags);
		_director->pushMatrix(ax::MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW);
		_director->loadMatrix(ax::MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW, _modelViewTransform);
		if (fastFlipOn()) ffPreSort(filtered);   // (pins dissolved before the sort)
		{ ODSLOT(13); sortAllChildren(); }
		if (_runFrame != _director->getTotalFrames())
		{
			_runFrame = _director->getTotalFrames();
			if (static unsigned poseFrame = ~0u; poseFrame != _runFrame)
			{
				poseFrame = _runFrame;
				if (odpose::g_changed.exchange(false, std::memory_order_relaxed)) s_poseEpoch++;
			}
			for (size_t i = 0; i < _retired.size();)
				if (_runFrame - _retired[i].second > 8) { _retired[i].first->release(); _retired.erase(_retired.begin() + i); }
				else i++;
			if (_runFrame - _lastRingTrim >= kRingIdle) trimRings();
			{
				OdMs t(s_phaseMs[0]);
				ODSLOT(12);
				reviveGhosts();
				if (fastFlipOn()) ffCollapse();   // (the flip's dead places)
				processDirty();
			}
		}
		// (pins dissolved this frame - the bands were computed before the sort moved them: the filter instead)
		const bool useBands = bands && bands->size() == _children.size() && !(fastFlipOn() && _bandsBadFrame == _director->getTotalFrames());
		{
			_mvp = _director->getMatrix(ax::MATRIX_STACK_TYPE::MATRIX_STACK_PROJECTION) * _modelViewTransform;
			// pass slot: 3 unfiltered, 0..2 a band pass, 4 a std::function filter (never replayed)
			const int pi = !filtered ? 3 : useBands ? (band & 3) : 4;
			ODSLOT(14);
			visitSegmented(pi, renderer, flags, filtered, useBands);
		}
		_director->popMatrix(ax::MATRIX_STACK_TYPE::MATRIX_STACK_MODELVIEW);
	}

private:
	// ---------------------------------------------------------------- shared
	bool isBatchType(ax::Node* c)
	{
		// (typeid per child per frame is costly: each vtable pointer is classified once)
		const void* vt = *reinterpret_cast<void* const*>(c);
		for (const auto& [v, yes] : _vtClass)
			if (v == vt) return yes;
		const std::type_info& t = typeid(*c);
		bool yes = false;
		for (const std::type_info* b : batchTypes())
			if (*b == t) { yes = true; break; }
		_vtClass.emplace_back(vt, yes);
		return yes;
	}
	std::vector<std::pair<const void*, bool>> _vtClass;
	bool _runOpen = false;
	unsigned int _runFrame = ~0u;

	// ---------------------------------------------------------------- retained path
	// (fast flips: where a slot's quads sit - a Slot's own pass / gen / off / nqs / gpu / lz / occIdx / occCnt)
	struct Place
	{
		int pass = -1;
		uint32_t gen = 0, off = 0;
		uint8_t nqs = 1;
		bool gpu = false;
		uint16_t lz = 0;
		uint8_t occCnt = 0;
		int32_t occIdx = -1;
	};
	// (the fields every build / patch reads first, in the first two cache lines; the quad next; occlusion and mesh lookups after)
	struct alignas(64) Slot
	{
		bool keyed = false;   // the run key and draw checks the last full retainChild found, trusted while no kind-1 notice reached the sprite
		bool valid = false;
		bool queued = false;   // in _dirtySlots
		bool gpu = false;     // (in a GPU-translation run: its stream quad's z is lz, the owner's index in the run)
		bool ghost = false;   // (see ghostKey)
		uint8_t nqs = 1;      // (its quads in the stream)
		uint16_t lz = 0;
		uint32_t ver = 0;
		int pass = -1;         // the pass segment whose stream holds it ((pass << 16) | segment; generation `gen`, quad `off`)
		uint32_t gen = 0;
		uint32_t off = 0;
		ax::Sprite* owner = nullptr;
		ax::rhi::Texture* rt = nullptr;
		ax::rhi::ProgramState* ps = nullptr;
		ax::rhi::Program* program = nullptr;
		ax::rhi::VertexLayout* vl = nullptr;
		ax::BlendFunc bf{};
		uint64_t batchId = 0;
		float gz = 0.f;
		// (fast flips: a pinned slot - see PinData - and whether its live place is the away one)
		bool pinned = false;
		bool pinAway = false;
		// tight mesh (OdSpriteMesh.h) of its current quad or none, for meshTex / meshUv; nqs = its quads in the stream
		const odmesh::Mesh* mesh = nullptr;
		ax::V3F_T2F_C4B v[4];
		// occlusion pre-pass: the quad's fully opaque parts (occN rects) as fractions of its bl->br / bl->tl edges, for occTc / occTex
		uint8_t occN = 0;
		uint8_t occCnt = 0;    // (its occluder quads in its stream's compact occluder list, from occIdx)
		int32_t occIdx = -1;   // (the first of them, -1 none - valid with off)
		bool occAnim = false;  // (its texture frame changed in a patch: it occludes nothing from then on - patchSlot)
		const void* occTex = nullptr;
		float occTc[8] = {};
		float occF[odocc::kMaxRects][4] = {};
		const odmesh::Mesh* meshFound = nullptr;   // (the lookup for meshTex / meshUv, applied or not)
		const void* meshTex = nullptr;
		uint32_t meshEpoch = 0;
		float meshUv[8] = {};
		// (ghost: the sprite left the layer but its quads stay in its unfiltered segment, collapsed to a point - no fragments;
		// re-added with the same key, they are patched back instead of rebuilding the segment. ghostKey = its key then)
		std::int64_t ghostKey = 0;
	};
	// (fast flips, by slot index - _pinData) a pinned sprite has two places, one per blend state: a child at home and an away entry (_away) emitted
	// by its key's segment build; place fields are live / dead (dead quads collapsed), a flip swaps them. orphan: a place left in a stream by a pinned sprite that left.
	struct PinData
	{
		Place dead;
		std::int64_t home = 0, away = 0;
		uint32_t serial = 0;
		Place orphan;
		std::int64_t orphanKey = 0;
	};
	std::vector<PinData> _pinData;
	static Place placeOf(const Slot& sl)
	{
		Place p;
		p.pass = sl.pass;
		p.gen = sl.gen;
		p.off = sl.off;
		p.nqs = sl.nqs;
		p.gpu = sl.gpu;
		p.lz = sl.lz;
		p.occCnt = sl.occCnt;
		p.occIdx = sl.occIdx;
		return p;
	}
	static void setPlace(Slot& sl, const Place& p)
	{
		sl.pass = p.pass;
		sl.gen = p.gen;
		sl.off = p.off;
		sl.nqs = p.nqs;
		sl.gpu = p.gpu;
		sl.lz = p.lz;
		sl.occCnt = p.occCnt;
		sl.occIdx = p.occIdx;
	}
	OdChunkVec<Slot> _slots;   // (chunked: growing never copies the slots)
	static int quadsOf(const Slot& sl) { return sl.mesh ? sl.mesh->nq : 1; }
	// the slot's mesh, only where it draws the same pixels: plain textured program, a blend keeping the destination under a
	// zero source, one colour on all four corners, a parallelogram
	static void slotMesh(Slot& sl, const ax::Sprite* s, const ax::BlendFunc& bf, const ax::rhi::Program* prog)
	{
		const ax::V3F_T2F_C4B* v = sl.v;
		if (s_noMesh || !prog || prog->getProgramType() != ax::rhi::ProgramType::POSITION_TEXTURE_COLOR ||
			(bf.dst != ax::rhi::BlendFactor::ONE && bf.dst != ax::rhi::BlendFactor::ONE_MINUS_SRC_ALPHA) ||
			std::memcmp(&v[0].color, &v[1].color, sizeof(v[0].color)) != 0 || std::memcmp(&v[0].color, &v[2].color, sizeof(v[0].color)) != 0 ||
			std::memcmp(&v[0].color, &v[3].color, sizeof(v[0].color)) != 0 || !parallelogram(sl))
		{
			sl.mesh = nullptr;
			return;
		}
		const ax::Texture2D* tex = s->getTexture();
		// (nearest sampling - the pixel-art sheet: a texture coordinate a hair off at a texel boundary is another texel)
		if (!tex || !tex->odLinearSampled())
		{
			sl.mesh = nullptr;
			return;
		}
		const float uv[8] = {v[0].texCoord.u, v[0].texCoord.v, v[1].texCoord.u, v[1].texCoord.v,
							 v[2].texCoord.u, v[2].texCoord.v, v[3].texCoord.u, v[3].texCoord.v};
		const uint32_t ep = odmesh::epoch();
		if (tex != sl.meshTex || ep != sl.meshEpoch || std::memcmp(uv, sl.meshUv, sizeof(uv)) != 0)
		{
			sl.meshTex = tex;
			sl.meshEpoch = ep;
			std::memcpy(sl.meshUv, uv, sizeof(uv));
			sl.meshFound = odmesh::get(tex, uv);
		}
		sl.mesh = sl.meshFound;
	}
	// the slot's quads into the stream at dst: its mesh's or the quad itself, with the null-quad rule (emitQuad)
	static void emitSlot(ax::V3F_T2F_C4B* dst, const Slot& sl, const ax::BlendFunc& bf)
	{
		const odmesh::Mesh* m = sl.mesh;
		if (!m)
		{
			emitQuad(dst, sl.v, bf);
			return;
		}
		if (m->empty)
		{
			std::memcpy(dst, sl.v, sizeof(ax::V3F_T2F_C4B) * 4);
			dst[1].position = dst[2].position = dst[3].position = dst[0].position;   // (nothing in it can change a pixel)
			return;
		}
		for (int k = 0; k < m->nq; k++)
			for (int j = 0; j < 4; j++) odmesh::vertexAt(dst[k * 4 + j], sl.v, m->st[k][j][0], m->st[k][j][1]);
		const ax::Color32& c = sl.v[0].color;
		if (!(c.r | c.g | c.b | c.a))   // (one colour on the whole mesh: the null-quad test once)
		{
			for (int k = 0; k < m->nq * 4; k++) dst[k].position = dst[0].position;
			s_nullQuadsA.fetch_add(1, std::memory_order_relaxed);
		}
	}
	// the slot's opaque fractions for its current quad (texture coordinates in sl.v) - looked up only when they changed
	static void slotOcc(Slot& sl, const ax::Sprite* s)
	{
		if (!occOn()) return;
		const ax::Texture2D* tex = s->getTexture();
		const ax::Tex2F& tl = sl.v[0].texCoord;
		const ax::Tex2F& bl = sl.v[1].texCoord;
		const ax::Tex2F& br = sl.v[3].texCoord;
		const ax::Tex2F& tr = sl.v[2].texCoord;
		const float tc[8] = {tl.u, tl.v, bl.u, bl.v, br.u, br.v, tr.u, tr.v};
		if (tex == sl.occTex && std::memcmp(tc, sl.occTc, sizeof(tc)) == 0) return;
		// (an animated sprite - another texture frame than its first - occludes nothing from then on: animated occluders (lava /
		// water tiles) hid pixels they must not, cause unknown.)
		if (sl.occTex) sl.occAnim = true;
		sl.occTex = tex;
		std::memcpy(sl.occTc, tc, sizeof(tc));
		sl.occN = 0;
		if (!tex) return;
		const float e1u = br.u - bl.u, e1v = br.v - bl.v, e2u = tl.u - bl.u, e2v = tl.v - bl.v;
		// (the occluder is a parallelogram on bl / tl / br: a quad whose 4th corner is elsewhere would occlude what it doesn't draw)
		if (std::fabs(tl.u + e1u - tr.u) > 1e-6f || std::fabs(tl.v + e1v - tr.v) > 1e-6f) return;
		// (a sprite quad's texture rectangle is axis-aligned, rotated in the sheet or not)
		if (!((e1v == 0.f && e2u == 0.f) || (e1u == 0.f && e2v == 0.f))) return;
		const float det = e1u * e2v - e2u * e1v;
		if (det == 0.f) return;
		const float u0 = std::min({tl.u, bl.u, br.u}), u1 = std::max({tl.u, bl.u, br.u});
		const float v0 = std::min({tl.v, bl.v, br.v}), v1 = std::max({tl.v, bl.v, br.v});
		const odocc::Rects rs = odocc::lookup(tex, u0, v0, u1, v1);
		for (int k = 0; k < rs.n; k++)
		{
			const odocc::Rect& r = rs.r[k];
			float sMin = 1e30f, sMax = -1e30f, tMin = 1e30f, tMax = -1e30f;
			for (const float qu : {r.u0, r.u1})
				for (const float qv : {r.v0, r.v1})
				{
					const float du = qu - bl.u, dv = qv - bl.v;
					const float sp = (du * e2v - dv * e2u) / det, tp = (e1u * dv - e1v * du) / det;
					sMin = std::min(sMin, sp); sMax = std::max(sMax, sp);
					tMin = std::min(tMin, tp); tMax = std::max(tMax, tp);
				}
			sMin = std::max(sMin, 0.f); tMin = std::max(tMin, 0.f);
			sMax = std::min(sMax, 1.f); tMax = std::min(tMax, 1.f);
			if (!(sMax > sMin && tMax > tMin)) continue;
			float* f = sl.occF[sl.occN++];
			f[0] = sMin; f[1] = tMin; f[2] = sMax; f[3] = tMax;
		}
	}
	// the quad is a parallelogram on screen (screen side of slotOcc's corner test: tr == tl + br - bl, to a hair of its size)
	static bool parallelogram(const Slot& sl)
	{
		const ax::Vec3 &tl = sl.v[0].position, &bl = sl.v[1].position, &tr = sl.v[2].position, &br = sl.v[3].position;
		const float ex = tl.x + br.x - bl.x - tr.x, ey = tl.y + br.y - bl.y - tr.y;
		const float sz = std::fabs(br.x - bl.x) + std::fabs(br.y - bl.y) + std::fabs(tl.x - bl.x) + std::fabs(tl.y - bl.y);
		return ex * ex + ey * ey <= 1e-6f * (sz * sz + 1.f);
	}
	// quad q's occluders into dst (cap quads): its opaque rectangles, 0.05 units in from every side, the rest collapsed to
	// points. Returns the occluders written.
	static int emitOcc(ax::V3F_T2F_C4B* dst, const Slot& sl, const ax::BlendFunc& bf, uint32_t q, int cap)
	{
		const float z = (float)sl.lz + (q < 32768 ? 512.f * (float)q : 0.f);
		bool ok = sl.occN && !sl.occAnim && sl.gpu && normalBlend(bf) &&
				  (sl.v[0].color.a == 255 && sl.v[1].color.a == 255 && sl.v[2].color.a == 255 && sl.v[3].color.a == 255) && parallelogram(sl);
		int n = 0;
		const ax::Vec3& pbl = sl.v[1].position;
		const float esx = sl.v[3].position.x - pbl.x, esy = sl.v[3].position.y - pbl.y;
		const float etx = sl.v[0].position.x - pbl.x, ety = sl.v[0].position.y - pbl.y;
		if (ok)
		{
			const float ls = std::sqrt(esx * esx + esy * esy), lt = std::sqrt(etx * etx + ety * ety);
			if (ls > 0.2f && lt > 0.2f)
				for (int j = 0; j < sl.occN && n < cap; j++)
				{
					const float* f = sl.occF[j];
					const float s0 = f[0] + 0.05f / ls, s1 = f[2] - 0.05f / ls;
					const float t0 = f[1] + 0.05f / lt, t1 = f[3] - 0.05f / lt;
					if (!(s1 > s0 && t1 > t0)) continue;
					auto at = [&](float s, float t) { return ax::Vec3(pbl.x + s * esx + t * etx, pbl.y + s * esy + t * ety, z); };
					ax::V3F_T2F_C4B* o = dst + n * 4;
					o[0].position = at(s0, t1);
					o[1].position = at(s0, t0);
					o[2].position = at(s1, t1);
					o[3].position = at(s1, t0);
					for (int k = 0; k < 4; k++)
					{
						o[k].texCoord = sl.v[k].texCoord;
						o[k].color = sl.v[k].color;
					}
					n++;
				}
		}
		for (int k = n * 4; k < cap * 4; k++) dst[k].position = ax::Vec3(0.f, 0.f, z);
		return n;
	}
	std::vector<int> _freeSlots;
	std::vector<int> _dirtySlots;
	uint32_t _epoch = 1;
	struct RRun
	{
		ax::CustomCommand cmd;
		ax::rhi::ProgramState* ps = nullptr;
		ax::rhi::Program* program = nullptr;
		ax::rhi::Texture* rhiTexture = nullptr;
		ax::rhi::VertexLayout* vl = nullptr;
		ax::BlendFunc blend{};
		uint64_t batchId = 0;
		float globalZ = 0.f;
		size_t firstQuad = 0, quads = 0;   // (stream quads: a meshed sprite takes several)
		size_t firstB = 0, nB = 0;         // (buildParallel: its sprites in _bquads)
		// GPU translation: drawn with gd_offset_vs; owners[i] = the object whose displacement vertices with z == i take (0 = none)
		bool gpu = false;
		uint32_t tag = 0;
		std::vector<ax::Sprite*> owners;
		// occlusion pre-pass: its depth-only draw and occluders; the owner table is shared by both draws
		ax::CustomCommand ocmd;
		ax::rhi::ProgramState* ops = nullptr;
		uint32_t occ = 0;          // (its occluders: P.occ quads [occFirst, occFirst + occ))
		size_t occFirst = 0;
		std::vector<float> tab;
		unsigned tabFrame = ~0u;
		uint64_t tabEpoch = ~0ull;   // (the pose epoch and run tag it was built at, and its stamp; the stamp each program state holds)
		uint32_t tabTag = 0, tabStamp = 0, psStamp = 0, opsStamp = 0;
		// (render thread, deep mode: the program states the in-flight job does not use, so this visit's uniforms go to them)
		ax::rhi::ProgramState* ps2 = nullptr;
		ax::rhi::ProgramState* ops2 = nullptr;
		uint32_t psStamp2 = 0, opsStamp2 = 0;
		unsigned flipFrame = ~0u;
	};
	void odFlipRun(RRun& r)
	{
		if (r.flipFrame == _runFrame || !r.ps) return;
		r.flipFrame = _runFrame;
		if (!r.ps2) { r.ps2 = r.ps->clone(); r.psStamp2 = r.psStamp; }
		std::swap(r.ps, r.ps2);
		std::swap(r.psStamp, r.psStamp2);
		if (r.ops)
		{
			if (!r.ops2) { r.ops2 = r.ops->clone(); r.opsStamp2 = r.opsStamp; }
			std::swap(r.ops, r.ops2);
			std::swap(r.opsStamp, r.opsStamp2);
		}
	}
	static void odReleaseRun(RRun& r)
	{
		if (r.ps) r.ps->release();
		if (r.ops) r.ops->release();
		if (r.ps2) r.ps2->release();
		if (r.ops2) r.ops2->release();
		r.ps = r.ops = r.ps2 = r.ops2 = nullptr;
	}
	struct Op
	{
		int run;          // >= 0: runs[run]; else visit `node`
		ax::Node* node;
	};
	struct Pass
	{
		bool valid = false;
		uint32_t epoch = 0, gen = 0;
		uint16_t uid = 0;   // (its id in its PassSet: a slot's pass is (set << 16) | uid, so segments can be split / dropped in place)
		size_t childCount = 0;
		uint32_t builtVer = 0;               // (a segment) the layout segment's version it was built at
		std::vector<uint8_t> bandsCopy;
		std::vector<ax::V3F_T2F_C4B, OdNoInitAlloc<ax::V3F_T2F_C4B>> verts;   // (every resize is followed by emitSlot over it)
		std::vector<ax::V3F_T2F_C4B> occ;   // (occlusion) the occluders, in quad order (each run's contiguous)
		bool occOn = false;
		std::vector<uint8_t> occFlag;       // (build scratch: quad i has an occluder in occTmp)
		std::vector<ax::V3F_T2F_C4B, OdNoInitAlloc<ax::V3F_T2F_C4B>> occTmp;   // (only each quad's first 4 * occFlag entries are read)
		ax::rhi::Buffer* ovb = nullptr;     // (its ring entry's occluder buffer)
		int64_t depthBase = -1;             // (this frame's draw order of its first quad; -1 = no occlusion)
		std::vector<Op> ops;
		std::vector<std::unique_ptr<RRun>> runs;
		size_t runUsed = 0;
		ax::rhi::Buffer* vb = nullptr;   // (the ring entry drawn from now)
		size_t capQuads = 0;
		bool needUpload = false;
		// (the occluder stream's version: a ring entry already holding it skips the occluder upload)
		uint32_t occVer = 0;
		bool occTouched = false;
		// Vertex buffer ring: axmol's DYNAMIC buffer switches copies only when written, so a later write could hit a copy the
		// GPU still reads. A write goes into a ring entry no frame has drawn from for kVbSafe frames.
		struct VbEnt { ax::rhi::Buffer* b = nullptr; ax::rhi::Buffer* ob = nullptr; size_t cap = 0; unsigned lastRead = 0; bool read = false; uint32_t obGen = 0, obVer = 0; };
		std::vector<VbEnt> vbs;
		int vbCur = -1;
	};
	static constexpr unsigned kVbSafe = 7;
	// (every kRingIdle frames, a segment's ring entries idle that long are released; the one it draws from stays)
	static constexpr unsigned kRingIdle = 60;
	unsigned _lastRingTrim = 0;
	void trimRings()
	{
		_lastRingTrim = _runFrame;
		for (auto& S : _sets)
			for (auto& sp : S.segs)
			{
				Pass& P = *sp;
				for (int i = 0; i < (int)P.vbs.size();)
				{
					const Pass::VbEnt& e = P.vbs[i];
					if (i == P.vbCur || (e.read && _runFrame - e.lastRead < kRingIdle)) { i++; continue; }
					_retired.emplace_back(e.b, _runFrame);
					if (e.ob) _retired.emplace_back(e.ob, _runFrame);
					P.vbs.erase(P.vbs.begin() + i);
					if (P.vbCur > i) P.vbCur--;
				}
			}
	}
	Pass _passes[5];   // (unused: the passes are _sets' segments)
	// Segmented passes: the sorted children are split at layout keys into segments of ~kSeg, one recorded Pass per segment
	// per pass; a change marks only its segment (_segVer), so the rest replay. Whole relayout on _epoch or a segment far past kSeg.
	struct PassSet
	{
		std::vector<std::unique_ptr<Pass>> segs;
		bool valid = false;
		uint32_t epoch = 0, layoutVer = 0;
		std::vector<Pass*> byUid;        // (uid -> the segment; nullptr = dropped)
		std::vector<uint16_t> freeUids;
		std::unique_ptr<Pass> make()
		{
			auto p = std::make_unique<Pass>();
			if (!freeUids.empty()) { p->uid = freeUids.back(); freeUids.pop_back(); }
			else { p->uid = (uint16_t)byUid.size(); byUid.push_back(nullptr); }
			byUid[p->uid] = p.get();
			return p;
		}
		void drop(Pass& d) { byUid[d.uid] = nullptr; freeUids.push_back(d.uid); }
	};
	PassSet _sets[5];
	std::vector<std::int64_t> _segStart;   // segment k = the children with key in [_segStart[k], _segStart[k + 1])
	std::vector<uint32_t> _segVer;
	uint32_t _layoutVer = 1;
	uint32_t _structVer = 1;
	// (visitSegmented's oversized-segment check: the largest segment it measured, at which structure / layout version)
	size_t _earlyMax = 0;
	uint32_t _earlyStructVer = 0, _earlyLayoutVer = 0xFFFFFFFFu;
	bool _relayout = true;
	// (an intrusive O(1) set: the node holds its set and index (Node::_odSetOwner / _odSetIdx[S]); a node is in at most one
	// set per slot, adding it to another takes it out of the first)
	template <int S>
	struct NodeSet
	{
		std::vector<ax::Node*> v;
		NodeSet() = default;
		NodeSet(const NodeSet&) = delete;
		NodeSet& operator=(const NodeSet&) = delete;
		~NodeSet() { clear(); }
		void add(ax::Node* n)
		{
			if (n->_odSetOwner[S] == this) return;
			if (n->_odSetOwner[S]) static_cast<NodeSet*>(n->_odSetOwner[S])->erase(n);
			n->_odSetOwner[S] = this;
			n->_odSetIdx[S] = (uint32_t)v.size();
			v.push_back(n);
		}
		bool has(ax::Node* n) const { return n->_odSetOwner[S] == this; }
		bool erase(ax::Node* n)
		{
			if (n->_odSetOwner[S] != this) return false;
			const uint32_t i = n->_odSetIdx[S];
			n->_odSetOwner[S] = nullptr;
			if (i + 1 != v.size())
			{
				v[i] = v.back();
				v[i]->_odSetIdx[S] = i;
			}
			v.pop_back();
			return true;
		}
		void clear()
		{
			for (ax::Node* n : v)
				if (n->_odSetOwner[S] == this) n->_odSetOwner[S] = nullptr;
			v.clear();
		}
		size_t size() const { return v.size(); }
	};
	std::vector<ax::Node*> _bulkGone;   // (detached in a BulkRemove scope, still in _children)
	NodeSet<0> _addedSinceVisit;
	std::vector<ax::Node*> _rekeyMoved;   // (children re-keyed in the sorted prefix since the last sort: _odRekeyMoved)
	NodeSet<1> _sortTail;   // (children appended since the last sortAllChildren - the last size() children while it is valid)
	bool _sortFull = true;              // (a prefix child was re-keyed: the next sort checks every child)
	static size_t segSize()
	{
		// (web: 192 - every patched segment is re-sent whole; native: 128 ~ 256)
#ifdef __EMSCRIPTEN__
		constexpr int kSeg = 192;
#else
		constexpr int kSeg = 256;
#endif
		return kSeg;
	}
	static size_t parBuildMin()
	{
		return 256;
	}
	void added(ax::Node* c)
	{
		_structVer++;
		_addedSinceVisit.add(c);
	}
	// ---- ghosts (see Slot::ghost)
	bool _otherSetsStale = false;
	unsigned _otherSetUse = 0;
	std::vector<int> _ghostQ;
	// the slot of c and its unfiltered segment pass, if c's quads are where its segment was built with them
	Slot* ghostSlot(ax::Node* c, Pass*& P, size_t& k)
	{
		s_ghostSlotWhy = 0;
		if (!isBatchClass(c)) return nullptr;
		auto* sp = static_cast<ax::Sprite*>(c);
		s_ghostSlotWhy = 1;
		if (sp->_odSlotOwner != this || sp->_odSlot < 0 || sp->_odSlot >= (int)_slots.size()) return nullptr;
		Slot& sl = _slots[sp->_odSlot];
		s_ghostSlotWhy = 2;
		if (sl.owner != sp || sl.pass < 0 || _segStart.empty()) return nullptr;
		s_ghostSlotWhy = 3;
		if (((sl.pass >> 16) & 7) != 3) return nullptr;
		s_ghostSlotWhy = 4;
		P = segPass(sl.pass);
		if (!P || !P->valid || P->gen != sl.gen || _sets[3].epoch != _epoch || (size_t)(sl.off + sl.nqs) * 4 > P->verts.size()) return nullptr;
		s_ghostSlotWhy = 5;
		return &sl;
	}
	size_t segOfKey(std::int64_t key) const
	{
		size_t k = (size_t)(std::upper_bound(_segStart.begin(), _segStart.end(), key) - _segStart.begin());
		return k ? k - 1 : 0;
	}
	bool tryGhost(ax::Node* c)
	{
		if (_relayout || _children.size() <= 1) { s_ghostWhy[0]++; return false; }
		if (_runFrame - _otherSetUse < 240u) { s_ghostWhy[1]++; return false; }
		Pass* P = nullptr;
		size_t k = 0;
		Slot* sl = ghostSlot(c, P, k);
		if (!sl || sl->ghost) { s_ghostWhy[2 + s_ghostSlotWhy]++; return false; }
		const std::int64_t key = c->odSortKey();
		k = segOfKey(key);
		PassSet& S = _sets[3];
		// (its segment as built, current: the key range still holds it, built at this version with this many children)
		if (k >= S.segs.size() || S.segs[k].get() != P) { s_ghostWhy[8]++; return false; }
		if (P->builtVer != _segVer[k] || P->childCount == 0) { s_ghostWhy[9]++; return false; }
		sl->ghost = true;
		sl->ghostKey = key;
		P->childCount--;
		_ghostQ.push_back(static_cast<ax::Sprite*>(c)->_odSlot);
		_otherSetsStale = true;
		_structVer++;
		s_ghostMade++;
		return true;
	}
	// re-added children whose ghost is still in place with the same key: patched back (processDirty), no rebuild
	void reviveGhosts()
	{
		static std::vector<ax::Node*> back;
		back.clear();
		if (!_relayout)
			for (ax::Node* c : _addedSinceVisit.v)
			{
				Pass* P = nullptr;
				size_t k = 0;
				Slot* sl = ghostSlot(c, P, k);
				if (!sl) { s_reviveWhy[s_ghostSlotWhy]++; continue; }
				if (!sl->ghost) { s_reviveWhy[6]++; continue; }
				const std::int64_t key = c->odSortKey();
				if (key != sl->ghostKey) { s_reviveWhy[7]++; continue; }
				k = segOfKey(key);
				if (k >= _sets[3].segs.size() || _sets[3].segs[k].get() != P) { s_reviveWhy[8]++; continue; }
				if (P->builtVer != _segVer[k]) { s_reviveWhy[9]++; continue; }
				sl->ghost = false;
				P->childCount++;
				if (!sl->queued)
				{
					sl->queued = true;
					_dirtySlots.push_back(static_cast<ax::Sprite*>(c)->_odSlot);
				}
				_otherSetsStale = true;
				back.push_back(c);
				s_ghostRevived++;
			}
		for (ax::Node* c : back) _addedSinceVisit.erase(c);
		// (a revived owner's pose may have changed while it was out: its runs' owner tables are read again this frame)
		if (!back.empty()) s_poseEpoch++;
		// the new ghosts' quads collapsed (still ghosts: not revived, not rebuilt, not freed)
		for (int i : _ghostQ)
		{
			if (i < 0 || i >= (int)_slots.size()) continue;
			Slot& sl = _slots[i];
			if (!sl.ghost || !sl.owner) continue;
			Pass* P = segPass(sl.pass);
			if (!P || !P->valid || P->gen != sl.gen || (size_t)(sl.off + sl.nqs) * 4 > P->verts.size()) continue;
			ax::V3F_T2F_C4B* v = P->verts.data() + (size_t)sl.off * 4;
			for (uint32_t q = 0; q < sl.nqs; q++)
				for (int j = 0; j < 4; j++)
				{
					v[q * 4 + j].position = v[0].position;
					v[q * 4 + j].color = ax::Color32(0, 0, 0, 0);
				}
			if (!P->needUpload) odAtomicStore(P->needUpload, true);
			if (P->occOn && sl.occIdx >= 0 && (size_t)(sl.occIdx + sl.occCnt) * 4 <= P->occ.size())
			{
				ax::V3F_T2F_C4B* o = P->occ.data() + (size_t)sl.occIdx * 4;
				for (uint32_t q = 0; q < sl.occCnt; q++)
					for (int j = 0; j < 4; j++) o[q * 4 + j].position = o[0].position;
				if (!P->occTouched) odAtomicStore(P->occTouched, true);
			}
		}
		_ghostQ.clear();
	}
	// ---- fast blend flips (see PinData; with no unified blend nothing below runs). The draw order is fixed (arrival = unique id, forced by PlayLayer),
	// so a flipping sprite has one key per blend state, known in advance: both places stay built and a flip swaps them.
public:
	static bool fastFlipOn()
	{
		static const bool on = unifyOn();
		return on;
	}
	// (counters s_ffWhy: [0] toggled, [1] pinned, [2] already at key; re-keyed: [3] no pins, [4] no slot, [5] no GPU place in set 3, [6] added /
	// unsorted / moved, [7] blend outside the pair, [8] ghost; [9] third key; [10..12] dissolves / left pinned / re-keyed outside; [13..15] away entries)
	static inline uint64_t s_ffWhy[16] = {};
	// a pool thread's share of a flip: places to collapse, slots to patch, new away entries
	struct FlipCtx
	{
		struct NewAway { std::int64_t key; uint64_t ord; int slot; uint32_t serial; };
		std::vector<std::pair<Place, int>> collapse;
		std::vector<int> dirty;
		std::vector<NewAway> add;
		uint32_t pins = 0;
		uint64_t why[16] = {};
	};
	enum { FF_DONE = 0, FF_REKEY = 1, FF_DISSOLVE = 2 };
	// GameObject's blend planning (GameObject::s_logicalZ): a pinned sprite's z is its live key's, not its node's
	static int logicalZ(const ax::Sprite* s)
	{
		if (const GDRangeNode* o = s->_odWatch ? findLive(s->_odWatch) : nullptr)
			if (s->_odSlotOwner == o && s->_odSlot >= 0 && s->_odSlot < (int)o->_slots.size())
				if (const Slot& sl = o->_slots[s->_odSlot]; sl.pinned && sl.owner == s)
				{
					const PinData& d = o->_pinData[s->_odSlot];
					return (int)((sl.pinAway ? d.away : d.home) >> 32);
				}
		return s->getLocalZOrder();
	}
	// (serial, before the pool part) the pin table sized for every slot; true: pins may be made this frame - only set 3 in use
	// for a while (as ghosts) and current
	bool ffPinOK()
	{
		if (_pinData.size() < _slots.size()) _pinData.resize(_slots.size());
		return fastFlipOn() && _runFrame - _otherSetUse >= 240u && _sets[3].valid && _sets[3].epoch == _epoch && !_segStart.empty() &&
			   _sets[3].segs.size() == _segStart.size();
	}
	// (any thread, each sprite once) sprite s goes to key (z, arrival): FF_DONE = done here (places swapped, new pin, or already there),
	// FF_REKEY = re-key it (rekeyPar), FF_DISSOLVE = a pinned sprite for a third key (ffDissolveSprite, then re-key, serially). Writes only s's slot and x.
	int ffNode(ax::Sprite* s, int z, uint32_t arrival, uint64_t ord, bool pinOK, FlipCtx& x)
	{
		ax::Node* const c = s;
		const std::int64_t target = (std::int64_t)(((uint64_t)(uint32_t)z << 32) | arrival);
		Slot* slp = nullptr;
		if (s->_odSlotOwner == this && s->_odSlot >= 0 && s->_odSlot < (int)_slots.size() && _slots[s->_odSlot].owner == s) slp = &_slots[s->_odSlot];
		if (slp && slp->pinned)
		{
			Slot& sl = *slp;
			PinData& d = _pinData[s->_odSlot];
			const std::int64_t live = sl.pinAway ? d.away : d.home, other = sl.pinAway ? d.home : d.away;
			if (target == live) { x.why[2]++; return FF_DONE; }
			if (target != other) { x.why[9]++; return FF_DISSOLVE; }
			// (the other place becomes the live one - patched with the sprite's quads at the visit -, this one collapsed)
			const Place was = placeOf(sl);
			setPlace(sl, d.dead);
			d.dead = was;
			sl.pinAway = !sl.pinAway;
			x.collapse.push_back({was, s->_odSlot});
			if (!sl.queued)
			{
				sl.queued = true;
				x.dirty.push_back(s->_odSlot);
			}
			x.why[0]++;
			return FF_DONE;
		}
		if (target == c->odSortKey()) { x.why[2]++; return FF_DONE; }
		// (its first flip here: pinned when its quads sit current in a built segment of set 3)
		if (!pinOK) { x.why[3]++; return FF_REKEY; }
		if (!slp || c->_odWatch != this) { x.why[4]++; return FF_REKEY; }
		Slot& sl = *slp;
		if (_addedSinceVisit.has(c) || _sortTail.has(c) || c->_odRekeyMoved || c->_odBulkGone) { x.why[6]++; return FF_REKEY; }
		if (sl.ghost) { x.why[8]++; return FF_REKEY; }
		const Pass* P = segPass(sl.pass);
		if (!sl.gpu || !sl.valid || ((sl.pass >> 16) & 7) != 3 || !P || !P->valid || P->gen != sl.gen || (size_t)(sl.off + sl.nqs) * 4 > P->verts.size())
		{
			x.why[5]++;
			return FF_REKEY;
		}
		// (the run its away place lands in is formed with the blend it has now: both must draw in one unified run)
		if (runBlend(s->getBlendFunc(), true) != runBlend(sl.bf, true)) { x.why[7]++; return FF_REKEY; }
		if (s->_odSlot >= (int)_pinData.size()) { x.why[4]++; return FF_REKEY; }   // (a slot made after ffPinOK sized the table)
		PinData& d = _pinData[s->_odSlot];
		d.dead = placeOf(sl);
		d.home = c->odSortKey();
		d.away = target;
		d.serial = s_pinSerial.fetch_add(1, std::memory_order_relaxed) + 1;
		sl.pinned = true;
		sl.pinAway = true;
		setPlace(sl, Place{});   // (live at the away key: placed by the build of its segment, marked in ffApply)
		x.collapse.push_back({d.dead, s->_odSlot});
		x.add.push_back({target, ord, s->_odSlot, d.serial});
		x.pins++;
		x.why[1]++;
		return FF_DONE;
	}
	// (serial, after the pool part) the flip's collapses and patches queued for the visit, new away entries merged in (their
	// segments marked: built once with them)
	void ffApply(const std::vector<FlipCtx*>& ctxs)
	{
		static std::vector<FlipCtx::NewAway> nw;
		nw.clear();
		bool any = false;
		for (FlipCtx* x : ctxs)
		{
			any |= !x->collapse.empty() || !x->add.empty();
			_dirtySlots.insert(_dirtySlots.end(), x->dirty.begin(), x->dirty.end());
			_ffCollapse.insert(_ffCollapse.end(), x->collapse.begin(), x->collapse.end());
			nw.insert(nw.end(), x->add.begin(), x->add.end());
			_pinCount += x->pins;
			for (int k = 0; k < 16; k++) s_ffWhy[k] += x->why[k];
			x->dirty.clear();
			x->collapse.clear();
			x->add.clear();
			x->pins = 0;
			std::fill(std::begin(x->why), std::end(x->why), 0);
		}
		if (any) _otherSetsStale = true;   // (the other pass sets' segments know nothing of pins: rebuilt when next used)
		if (nw.empty()) return;
		std::sort(nw.begin(), nw.end(), [](const FlipCtx::NewAway& a, const FlipCtx::NewAway& b) { return a.key != b.key ? a.key < b.key : a.ord < b.ord; });
		// (dropped pins' entries left out when they are many; equal keys: the older entry first)
		const bool compact = _awayDead > 256 && _awayDead * 2 > _away.size();
		static std::vector<uint8_t> keep;
		if (compact)
		{
			keep.resize(_away.size());
			OdPool::get().run(_away.size(), 1024, [&](size_t b, size_t e) {
				for (size_t j = b; j < e; j++) keep[j] = awayValid(_away[j]) ? 1 : 0;
			});
		}
		static std::vector<AwayEnt> out;
		out.clear();
		out.reserve(_away.size() + nw.size());
		size_t i = 0;
		for (const FlipCtx::NewAway& a : nw)
		{
			for (; i < _away.size() && _away[i].key <= a.key; i++)
				if (!compact || keep[i]) out.push_back(_away[i]);
			out.push_back({a.key, a.slot, a.serial});
			markKey(a.key, 1);
		}
		for (; i < _away.size(); i++)
			if (!compact || keep[i]) out.push_back(_away[i]);
		_away.swap(out);
		if (compact) _awayDead = 0;
		_structVer += (uint32_t)nw.size();   // (visitSegmented's oversized-segment check counts away entries too)
	}
	// (serial) a sprite of this layer back to one place - before anything else re-keys it
	void ffDissolveSprite(ax::Sprite* s)
	{
		if (pinnedSlot(s)) dissolve(s->_odSlot);
	}
	static inline std::atomic<uint32_t> s_pinSerial{0};
private:
	struct BRec;   // (below, with the builds)
	struct AwayEnt { std::int64_t key; int slot; uint32_t serial; };
	std::vector<AwayEnt> _away;   // (sorted by key: the pinned slots' away entries; a dropped pin's entry stays until compacted)
	size_t _awayDead = 0, _pinCount = 0;
	std::vector<std::pair<Place, int>> _ffCollapse;   // (places to collapse at the visit, unless their slot lives there again)
	std::vector<int> _ffDissolve;   // (slots a build could not batch: dissolved at the next visit)
	size_t _bA0 = 0, _bA1 = 0;   // (buildSeg -> build: the segment's away entries)
	unsigned _bandsBadFrame = ~0u;   // (pins dissolved for a filtered pass this frame: PlayLayer's bands predate the sort)
	bool awayValid(const AwayEnt& e) const
	{
		return e.slot >= 0 && e.slot < (int)_slots.size() && _slots[e.slot].pinned && _pinData[e.slot].serial == e.serial;
	}
	Slot* pinnedSlot(ax::Node* c)
	{
		if (c->_odWatch != this) return nullptr;
		auto* s = static_cast<ax::Sprite*>(c);
		if (s->_odSlotOwner != this || s->_odSlot < 0 || s->_odSlot >= (int)_slots.size()) return nullptr;
		Slot& sl = _slots[s->_odSlot];
		return sl.pinned && sl.owner == s ? &sl : nullptr;
	}
	bool placeCurrent(const Place& p)
	{
		const Pass* P = segPass(p.pass);
		return P && P->valid && P->gen == p.gen;
	}
	void unpin(Slot& sl)
	{
		sl.pinned = false;
		_awayDead++;
		if (_pinCount) _pinCount--;
		_otherSetsStale = true;
	}
	// a pinned slot to one place: its node keyed at its live key (through Node: the layer re-keys it as any other, both
	// segments rebuilt) or, living at home, its away place's segment rebuilt without it
	void dissolve(int si)
	{
		Slot& sl = _slots[si];
		if (!sl.pinned) return;
		ax::Sprite* s = sl.owner;
		const bool away = sl.pinAway;
		const std::int64_t home = _pinData[si].home, aw = _pinData[si].away;
		unpin(sl);
		s_ffWhy[10]++;
		if (!s || s->getParent() != this)
		{
			markKey(home, 1);
			markKey(aw, 1);
			return;
		}
		if (away) s->setLocalZOrderAndArrival((int)(aw >> 32), (uint32_t)aw);   // (odChildRekeyed: home and aw marked, the node moved at the sort)
		else markKey(aw, 1);
	}
	// (a removal) a pinned sprite leaves with its home place as its slot's - the ghost logic then sees a removal at pinHome -,
	// its away place collapsed in its stream and kept as the slot's orphan
	void ffUnpinOnRemove(Slot& sl, int si)
	{
		PinData& d = _pinData[si];
		const Place awayPl = sl.pinAway ? placeOf(sl) : d.dead;
		if (sl.pinAway) setPlace(sl, d.dead);
		ffOrphan(d, awayPl, d.away);
		_ffCollapse.push_back({awayPl, si});
		unpin(sl);
		s_ffWhy[11]++;
	}
	void ffOrphan(PinData& d, const Place& p, std::int64_t key)
	{
		if (d.orphan.pass >= 0 && placeCurrent(d.orphan)) markKey(d.orphanKey, 0);   // (an older one still in a stream: rebuilt)
		d.orphan = p;
		d.orphanKey = key;
	}
	// (Node re-keyed a pinned sprite: its node key is the truth again, both places' segments rebuilt)
	void ffRekeyed(ax::Node* c)
	{
		Slot* sl = pinnedSlot(c);
		if (!sl) return;
		const PinData& d = _pinData[static_cast<ax::Sprite*>(c)->_odSlot];
		markKey(d.home, 1);
		markKey(d.away, 1);
		unpin(*sl);
		s_ffWhy[12]++;
	}
	// (the visit, before the sort) the slots a build could not batch dissolved; every pin dissolved before a filtered pass (its
	// bands are by the children's keys)
	void ffPreSort(bool filtered)
	{
		// (many dropped pins' entries and no flip merging them out: compacted here)
		if (_awayDead > 4096 && _awayDead * 2 > _away.size())
		{
			static std::vector<uint8_t> keep;
			keep.resize(_away.size());
			OdPool::get().run(_away.size(), 1024, [&](size_t b, size_t e) {
				for (size_t j = b; j < e; j++) keep[j] = awayValid(_away[j]) ? 1 : 0;
			});
			size_t w = 0;
			for (size_t j = 0; j < _away.size(); j++)
				if (keep[j]) _away[w++] = _away[j];
			_away.resize(w);
			_awayDead = 0;
		}
		if (!_ffDissolve.empty())
		{
			for (int si : _ffDissolve)
				if (si >= 0 && si < (int)_slots.size() && _slots[si].pinned) dissolve(si);
			_ffDissolve.clear();
		}
		if (filtered && _pinCount)
		{
			for (const AwayEnt& e : _away)
				if (awayValid(e)) dissolve(e.slot);
			_bandsBadFrame = _director->getTotalFrames();
		}
	}
	// (the visit, before processDirty) the flip's dead places collapsed to a point, on the pool - a place that is its slot's live
	// one again (flipped twice, revived) is left alone
	void ffCollapse()
	{
		if (_ffCollapse.empty()) return;
		auto one = [this](const Place& p, int si) {
			if (si >= 0 && si < (int)_slots.size())
				if (const Slot& sl = _slots[si]; sl.owner && sl.pass == p.pass && sl.gen == p.gen && sl.off == p.off) return;
			Pass* P = segPass(p.pass);
			if (!P || !P->valid || P->gen != p.gen || (size_t)(p.off + p.nqs) * 4 > P->verts.size()) return;
			ax::V3F_T2F_C4B* v = P->verts.data() + (size_t)p.off * 4;
			for (uint32_t q = 0; q < p.nqs; q++)
				for (int j = 0; j < 4; j++)
				{
					v[q * 4 + j].position = v[0].position;
					v[q * 4 + j].color = ax::Color32(0, 0, 0, 0);
				}
			if (!P->needUpload) odAtomicStore(P->needUpload, true);
			if (P->occOn && p.occIdx >= 0 && (size_t)(p.occIdx + p.occCnt) * 4 <= P->occ.size())
			{
				ax::V3F_T2F_C4B* o = P->occ.data() + (size_t)p.occIdx * 4;
				for (uint32_t q = 0; q < p.occCnt; q++)
					for (int j = 0; j < 4; j++) o[q * 4 + j].position = o[0].position;
				if (!P->occTouched) odAtomicStore(P->occTouched, true);
			}
		};
		if (_ffCollapse.size() >= 1024 && OdPool::get().threads() > 1)
			OdPool::get().run(_ffCollapse.size(), 256, [&](size_t b, size_t e) {
				for (size_t k = b; k < e; k++) one(_ffCollapse[k].first, _ffCollapse[k].second);
			});
		else
			for (const auto& [p, si] : _ffCollapse) one(p, si);
		_ffCollapse.clear();
	}
	void ffClearAll()
	{
		for (const AwayEnt& e : _away)
			if (awayValid(e)) _slots[e.slot].pinned = false;
		_away.clear();
		_awayDead = _pinCount = 0;
		_ffCollapse.clear();
		_ffDissolve.clear();
	}
	// the away entries of layout segment k (of nseg): [a0, a1)
	void awayRange(size_t k, size_t nseg, size_t& a0, size_t& a1) const
	{
		a0 = a1 = 0;
		if (_away.empty() || k >= _segStart.size()) return;
		auto lb = [this](std::int64_t key) {
			return (size_t)(std::lower_bound(_away.begin(), _away.end(), key, [](const AwayEnt& e, std::int64_t v) { return e.key < v; }) - _away.begin());
		};
		a0 = k == 0 ? 0 : lb(_segStart[k]);
		a1 = k + 1 < nseg && k + 1 < _segStart.size() ? lb(_segStart[k + 1]) : _away.size();
	}
	size_t awayCount(size_t k) const
	{
		if (_away.empty()) return 0;
		size_t a0, a1;
		awayRange(k, _segStart.size(), a0, a1);
		return a1 - a0;
	}
	// (a build of children [lo, hi) with away entries [j0, j1)) each entry's record (-2 nothing, -1 resolved serially by awayResolve, else its
	// slot's when current) and the child it goes before (after equal keys). Any thread for disjoint ranges; deferAll: all left to awayResolve.
	void awayPrep(size_t j0, size_t j1, size_t lo, size_t hi, bool deferAll)
	{
		for (size_t j = j0; j < j1; j++)
		{
			const AwayEnt& e = _away[j];
			BRec& r = _arec[j];
			r.code = -2;
			_awIns[j] = (uint32_t)hi;
			if (!awayValid(e)) continue;
			ax::Node** a = _children.data();
			_awIns[j] = (uint32_t)(std::upper_bound(a + lo, a + hi, e.key, [](std::int64_t v, ax::Node* x) { return v < x->odSortKey(); }) - a);
			r.code = -1;
			if (deferAll) continue;
			const Slot& sl = _slots[e.slot];
			ax::Sprite* s = sl.owner;
			if (s && s->_odWatch == this && sl.keyed && sl.valid && sl.ver == s->odQuadVersion() && !s->odTransformUpdated()) fillRec(r, e.slot);
		}
	}
	void awaySize()
	{
		if (_arec.size() < _away.size()) _arec.resize(_away.size());
		if (_awIns.size() < _away.size()) _awIns.resize(_away.size());
	}
	// (serial) an away record left for later: the sprite prepared as a child would be (its slot's fast path when current)
	void awayResolve(BRec& r, const AwayEnt& e)
	{
		if (r.code != -1) return;
		r.code = -2;
		if (!awayValid(e)) return;
		ax::Sprite* s = _slots[e.slot].owner;
		if (!s || s->getParent() != this) return;
		const int v = prepareChild(s);
		if (v >= 0) fillRec(r, v);
		else
		{
			s_ffWhy[15]++;
			if (v == -3) _ffDissolve.push_back(e.slot);   // (drawn by a normal visit at its home child meanwhile)
		}
	}
	// (fast flips) a pinned slot's dead place: formed into its run as if live, quads collapsed to a point, written to its PinData's dead.
	// occDst / occN: its occluders (as many as under a normal blend, collapsed) for when it becomes the live place.
	static void writeDead(const Slot& sl, PinData& pd, ax::V3F_T2F_C4B* q, uint32_t qoff, uint8_t nq, bool gpu, uint16_t lz, int pass, uint32_t gen,
						  ax::V3F_T2F_C4B* occDst, int occCap, int* occN)
	{
		for (uint32_t k = 0; k < nq * 4u; k++)
		{
			q[k] = sl.v[0];
			q[k].color = ax::Color32(0, 0, 0, 0);
		}
		if (gpu)
			for (uint32_t j = 0; j < nq; j++) setOwnerZ(q + (size_t)j * 4, lz, qoff + j, false);
		Place& d = pd.dead;
		d.pass = pass;
		d.gen = gen;
		d.off = qoff;
		d.nqs = nq;
		d.gpu = gpu;
		d.lz = lz;
		d.occIdx = -1;
		d.occCnt = 0;
		if (occN)
		{
			const int n = (gpu && sl.occN && !sl.occAnim && parallelogram(sl)) ? std::min<int>(sl.occN, occCap) : 0;
			const float z = (float)lz + (qoff < 32768 ? 512.f * (float)qoff : 0.f);
			for (int k = 0; k < n * 4; k++)
			{
				occDst[k] = sl.v[0];
				occDst[k].position = ax::Vec3(0.f, 0.f, z);
				occDst[k].color = ax::Color32(0, 0, 0, 0);
			}
			*occN = n;
		}
	}
public:
	static inline uint64_t s_ghostMade = 0, s_ghostRevived = 0;
	static inline uint64_t s_ghostWhy[10] = {};   // (refusals: off, other set in use, slot: not batch class / not ours / no pass / set / stale pass / ghost, segment, version)
	static inline int s_ghostSlotWhy = 0;
	static inline uint64_t s_reviveWhy[10] = {};
	static inline uint64_t s_mkWhy[6] = {};   // (perf CSV) segment marks by cause: removal, re-key, add, structure notice, patch failure, other
	void markKey(std::int64_t key, int why = 5)
	{
		s_mkWhy[why]++;
		if (ax::g_axOdSlotOn) ax::g_axOdSlot[16 + std::min(why, 5)] += 1.f;   // (OPENDASH_FRAMETL s16..s21: segment marks by reason)
		_structVer++;
		if (_segStart.empty()) return;
		size_t k = (size_t)(std::upper_bound(_segStart.begin(), _segStart.end(), key) - _segStart.begin());
		k = k ? k - 1 : 0;
		_segVer[k]++;
	}
private:
	// the slot's stream: (pass << 16) | segment
	Pass* segPass(int id)
	{
		if (id < 0) return nullptr;
		PassSet& S = _sets[(id >> 16) & 7];
		const size_t k = (size_t)(id & 0xFFFF);
		return k < S.byUid.size() ? S.byUid[k] : nullptr;
	}
	size_t childLowerBound(std::int64_t key)
	{
		auto it = std::lower_bound(_children.begin(), _children.end(), key, [](ax::Node* n, std::int64_t k) { return n->odSortKey() < k; });
		return (size_t)(it - _children.begin());
	}
	void computeLayout()
	{
		_relayout = false;
		_layoutVer++;
		_segStart.assign(1, INT64_MIN);
		const size_t n = _children.size();
		const size_t S = segSize();
		for (size_t i = S; i < n; i += S)
		{
			const std::int64_t k = _children.at(i)->odSortKey();
			if (k > _segStart.back()) _segStart.push_back(k);
		}
		_segVer.assign(_segStart.size(), 1);
	}
	// Oversized segments (_splitOver, ascending) re-split in place and empty ones (_splitEmpty, never segment 0) dropped; the other segments keep
	// their key range, version and passes, so a many-object re-key or add (a channel's blending flip) rebuilds only the segments it touched.
	std::vector<size_t> _splitOver, _splitEmpty;
	void splitInPlace()
	{
		const size_t S0 = segSize();
		// (too many segments for the children - empty ones accumulate in key ranges nothing returns to: the whole layout)
		if (_segStart.size() - _splitEmpty.size() > 4 * ((_children.size() + _away.size()) / S0 + 16)) { _relayout = true; return; }
		const size_t nOld = _segStart.size();
		// pass sets laid out on this layout keep step with it; any other is rebuilt whole when next drawn
		PassSet* sets[5];
		int ns = 0;
		for (int i = 0; i < 4; i++)
		{
			PassSet& S = _sets[i];
			if (S.valid && S.layoutVer == _layoutVer && S.segs.size() == nOld) sets[ns++] = &S;
			else S.valid = false;
		}
		// merged walk: each old segment is dropped (empty), kept, or kept and followed by its new pieces
		std::vector<std::int64_t> start;
		std::vector<uint32_t> ver;
		std::vector<std::unique_ptr<Pass>> segs[5];
		start.reserve(nOld + 64);
		ver.reserve(nOld + 64);
		for (int j = 0; j < ns; j++) segs[j].reserve(nOld + 64);
		size_t io = 0, ie = 0;
		for (size_t k = 0; k < nOld; k++)
		{
			if (ie < _splitEmpty.size() && _splitEmpty[ie] == k)
			{
				ie++;
				if (io < _splitOver.size() && _splitOver[io] == k) io++;   // (cannot be both)
				for (int j = 0; j < ns; j++)
				{
					Pass& d = *sets[j]->segs[k];
					sets[j]->drop(d);
					for (auto& r : d.runs) odReleaseRun(*r);
					for (auto& e : d.vbs)
					{
						if (e.b) _retired.emplace_back(e.b, _runFrame);
						if (e.ob) _retired.emplace_back(e.ob, _runFrame);
					}
					d.vbs.clear();
					d.vb = nullptr;
				}
				continue;
			}
			start.push_back(_segStart[k]);
			ver.push_back(_segVer[k]);
			for (int j = 0; j < ns; j++) segs[j].push_back(std::move(sets[j]->segs[k]));
			if (io < _splitOver.size() && _splitOver[io] == k)
			{
				io++;
				ver.back()++;   // (its range shrinks: rebuilt)
				const size_t lo = k == 0 ? 0 : childLowerBound(_segStart[k]);
				const size_t hi = k + 1 < nOld ? childLowerBound(_segStart[k + 1]) : _children.size();
				size_t a0 = 0, a1 = 0;
				awayRange(k, nOld, a0, a1);
				if (a0 < a1)
				{
					// (fast flips: away entries take stream places too - cut on the children's and theirs, merged by key, an
					// away entry after a child of its key as the build places it)
					for (size_t i = lo, j = a0, cnt = 0; i < hi || j < a1; cnt++)
					{
						const bool aw = j < a1 && (i >= hi || _away[j].key < _children.at(i)->odSortKey());
						const std::int64_t key = aw ? _away[j++].key : _children.at(i++)->odSortKey();
						if (cnt == 0 || cnt % S0 != 0 || key <= start.back()) continue;
						start.push_back(key);
						ver.push_back(1);
						for (int j2 = 0; j2 < ns; j2++) segs[j2].push_back(sets[j2]->make());
					}
				}
				else
				for (size_t i = lo + S0; i < hi; i += S0)
				{
					const std::int64_t key = _children.at(i)->odSortKey();
					if (key <= start.back()) continue;
					start.push_back(key);
					ver.push_back(1);
					for (int j = 0; j < ns; j++) segs[j].push_back(sets[j]->make());   // (invalid: built when drawn)
				}
			}
		}
		_segStart.swap(start);
		_segVer.swap(ver);
		for (int j = 0; j < ns; j++) sets[j]->segs.swap(segs[j]);
		s_localSplits++;
	}
public:
	static inline uint64_t s_localSplits = 0;
private:
	void visitSegmented(int pi, ax::Renderer* renderer, uint32_t flags, bool filtered, bool useBands)
	{
		// (ghosts skip markKey: the other pass sets' segments do not know of them - rebuilt when next used. Ghosts are made only
		// while set 3 alone has been in use for a while)
		if (pi != 3) _otherSetUse = _runFrame;
		if (pi != 3 && _otherSetsStale)
		{
			for (int j = 0; j < 5; j++)
				if (j != 3)
					for (auto& g : _sets[j].segs)
						if (g) g->valid = false;
			_otherSetsStale = false;
		}
		for (ax::Node* c : _addedSinceVisit.v) markKey(c->odSortKey(), 2);   // (their final keys)
		_addedSinceVisit.clear();
		// (the layout dates from a still-empty layer: re-split now, before building a big level's whole view as one segment)
		if (pi != 4 && _children.size() > 4 * segSize() * std::max<size_t>(1, _segStart.size())) _relayout = true;
		// (a segment the adds since the last build made oversized: re-split now, building it whole would only set _relayout again next frame;
		// measured only when it can be true: each gained child is an add or re-key, i.e. a structure version)
		if (pi != 4 && !_relayout && _segStart.size() > 1 &&
			(_earlyLayoutVer != _layoutVer || _earlyMax + (size_t)(uint32_t)(_structVer - _earlyStructVer) > 4 * segSize()))
		{
			size_t mx = 0;
			_splitOver.clear();
			_splitEmpty.clear();
			for (size_t k = 0, lo = 0; k < _segStart.size(); k++)
			{
				const size_t hi = k + 1 < _segStart.size() ? childLowerBound(_segStart[k + 1]) : _children.size();
				// (fast flips: its away entries count - and keep it from being dropped as empty)
				const size_t na = awayCount(k);
				if (hi - lo + na > 4 * segSize())
				{
					_splitOver.push_back(k);
				}
				else mx = std::max(mx, hi - lo + na);
				if (hi == lo && na == 0 && k > 0) _splitEmpty.push_back(k);
				lo = hi;
			}
			if (!_relayout && !_splitOver.empty()) splitInPlace();
			if (!_relayout && !_splitOver.empty()) mx = std::max(mx, segSize());   // (its pieces: at most segSize children each)
			_earlyMax = mx;
			_earlyStructVer = _structVer;
			_earlyLayoutVer = _layoutVer;
		}
		PassSet& S = _sets[pi];
		// occlusion (unfiltered pass): stale segments are built without issuing, then every segment's pre-pass, then its draws
		const bool occ = pi == 3 && occOn();
		_defer = occ;
		struct Issue
		{
			GDRangeNode* n; PassSet& S; ax::Renderer* r; uint32_t f; bool on;
			~Issue() { if (on) { n->_defer = false; n->issueOccluded(S, r, f); } }
		} issue{this, S, renderer, flags, occ};
		if (pi == 4 || _relayout || _segStart.empty() || !S.valid || S.epoch != _epoch || S.layoutVer != _layoutVer)
		{
			s_fullWhy[pi == 4 ? 0 : _relayout ? 1 : _segStart.empty() ? 2 : !S.valid ? 3 : S.epoch != _epoch ? 4 : 5]++;
			if (pi != 4 && (_relayout || _segStart.empty())) computeLayout();
			const size_t nseg = pi == 4 ? 1 : _segStart.size();
			while (S.segs.size() < nseg) S.segs.push_back(S.make());
			for (size_t k = nseg; k < S.segs.size(); k++)
			{
				// (a dropped segment's buffer may still be read by the frames in flight)
				Pass& d = *S.segs[k];
				S.drop(d);
				for (auto& r : d.runs)
					odReleaseRun(*r);
				for (auto& e : d.vbs)
				{
					if (e.b) _retired.emplace_back(e.b, _runFrame);
					if (e.ob) _retired.emplace_back(e.ob, _runFrame);
				}
				d.vbs.clear();
				d.vb = nullptr;
			}
			S.segs.resize(nseg);
			S.valid = pi != 4;
			S.epoch = _epoch;
			S.layoutVer = _layoutVer;
			s_builds++;
			size_t lo = 0;
			_stale.clear();
			for (size_t k = 0; k < nseg; k++)
			{
				const size_t hi = k + 1 < nseg ? childLowerBound(_segStart[k + 1]) : _children.size();
				if (occ && buildManyOn()) _stale.push_back({k, lo, hi, 0, 0});
				else buildSeg(S, pi, k, lo, hi, renderer, flags, filtered, useBands);
				lo = hi;
			}
			if (!_stale.empty()) buildStale(S, pi, renderer, flags, filtered, useBands);
			return;
		}
		size_t lo = 0;
		bool any = false;
		_stale.clear();
		for (size_t k = 0; k < S.segs.size(); k++)
		{
			const size_t hi = k + 1 < S.segs.size() ? childLowerBound(_segStart[k + 1]) : _children.size();
			Pass& P = *S.segs[k];
			bool ok = P.valid && P.builtVer == _segVer[k] && P.childCount == hi - lo;
			if (ok && useBands)
				ok = P.bandsCopy.size() == hi - lo && (hi == lo || std::memcmp(P.bandsCopy.data(), bands->data() + lo, hi - lo) == 0);
			if (ok)
			{
				s_replays++;
				if (!occ) replay(P, renderer, flags);
			}
			else
			{
				any = true;
				s_segBuilds++;
				if (ax::g_axOdSlotOn) { ax::g_axOdSlot[22] += 1.f; ax::g_axOdSlot[23] += (float)(hi - lo); }   // (s22 segments built, s23 their children)
				if (occ && buildManyOn()) _stale.push_back({k, lo, hi, 0, 0});
				else buildSeg(S, pi, k, lo, hi, renderer, flags, filtered, useBands);
			}
			lo = hi;
		}
		if (!_stale.empty()) buildStale(S, pi, renderer, flags, filtered, useBands);
		if (any) s_builds++;
	}
	void buildStale(PassSet& S, int pi, ax::Renderer* renderer, uint32_t flags, bool filtered, bool useBands)
	{
		size_t total = 0;
		for (const StaleSeg& g : _stale) total += g.hi - g.lo;
		if (_stale.size() >= 2 && total >= 256) buildMany(S, pi, renderer, flags);
		else
			for (const StaleSeg& g : _stale) buildSeg(S, pi, g.k, g.lo, g.hi, renderer, flags, filtered, useBands);
		_stale.clear();
	}
	void buildSeg(PassSet& S, int pi, size_t k, size_t lo, size_t hi, ax::Renderer* renderer, uint32_t flags, bool filtered, bool useBands)
	{
		Pass& P = *S.segs[k];
		OdMs t(s_phaseMs[1]);
		s_phaseMs[3] += (double)(hi - lo);
		_bA0 = _bA1 = 0;
		if (pi == 3 && fastFlipOn() && !_away.empty()) awayRange(k, S.segs.size(), _bA0, _bA1);   // (fast flips)
		build(P, (pi << 16) | (int)P.uid, renderer, flags, filtered, useBands, lo, hi);
		_bA0 = _bA1 = 0;
		P.builtVer = pi == 4 ? 0 : _segVer[k];
		P.childCount = hi - lo;
		if (useBands) P.bandsCopy.assign(bands->begin() + lo, bands->begin() + hi);
		else P.bandsCopy.clear();
		if (hi - lo > 4 * segSize()) _relayout = true;   // (re-split next frame)
	}
	// buildParallel: per child what the serial build would do - slot drawn (>= 0), -2 nothing, -3 a normal visit, -4 another
	// pass's - and its run key, so run formation reads one sequential array
	struct BRec
	{
		int code;
		ax::Sprite* owner;
		ax::rhi::Texture* rt;
		ax::rhi::Program* program;
		ax::rhi::ProgramState* ps;
		ax::rhi::VertexLayout* vl;
		ax::BlendFunc bf;
		uint64_t batchId;
		float gz;
		uint8_t nq;   // (the slot's quads in the stream)
		uint8_t pin;  // (fast flips: 0 not pinned, 1 pinned living at home, 2 pinned living away)
	};
	std::vector<BRec> _brec;
	std::vector<BRec> _arec;        // (fast flips: per away entry, its record in the build of its segment)
	std::vector<uint32_t> _awIns;   // (and the child it goes before)
	// (qoff: its first quad in the stream; dead: fast flips, a pinned slot's dead place - writeDead)
	struct BQuad { int slot; uint16_t lz; bool gpu; uint8_t nq; uint32_t qoff; bool dead; };
	std::vector<BQuad> _bquads;
	struct OwnEnt { ax::Sprite* p; uint32_t tag; uint16_t idx; };
	std::vector<OwnEnt> _ownHash = std::vector<OwnEnt>(2048);

	void fillRec(BRec& r, int slot)
	{
		const Slot& sl = _slots[slot];
		r.code = slot;
		r.owner = static_cast<ax::Sprite*>(sl.owner->_odOwner);
		r.rt = sl.rt;
		r.program = sl.program;
		r.ps = sl.ps;
		r.vl = sl.vl;
		r.bf = sl.bf;
		r.batchId = sl.batchId;
		r.gz = sl.gz;
		r.nq = (uint8_t)quadsOf(sl);
		r.pin = sl.pinned ? (sl.pinAway ? 2 : 1) : 0;
	}

	// build() for a big layer, same result: (1) per-child fast-path records on the OdPool, (2) serially the rest and run
	// formation from the records, (3) on the OdPool the quads written and their slots stamped
	void buildParallel(Pass& P, ax::Renderer* renderer, uint32_t flags, bool useBands, size_t lo, size_t hi)
	{
		const size_t n = hi;
		if (_brec.size() < n) _brec.resize(n);   // (never shrunk: a later segment would value-initialize it again)
		auto tA = std::chrono::steady_clock::now();
		OdPool::get().run(hi - lo, 256, [&](size_t b0, size_t e0) { fastRecords(b0 + lo, e0 + lo, useBands); });
		auto tB = std::chrono::steady_clock::now();
		s_phaseMs[4] += std::chrono::duration<double, std::milli>(tB - tA).count();
		_bquads.clear();
		if (_bA0 < _bA1)   // (fast flips: the segment's away entries)
		{
			awaySize();
			awayPrep(_bA0, _bA1, lo, hi, false);
		}
		const size_t qcount = formRuns(P, renderer, flags, lo, hi, _bA0, _bA1);
		auto tC = std::chrono::steady_clock::now();
		s_phaseMs[5] += std::chrono::duration<double, std::milli>(tC - tB).count();
		const size_t nb = _bquads.size();
		P.verts.resize(qcount * 4);
		if (occOn())
		{
			P.occTmp.resize(nb * 4 * odocc::kMaxRects);
			P.occFlag.resize(nb);
		}
		OdPool::get().run(nb, 512, [&](size_t b, size_t e) { writeQuads(P, b, e, 0, _curIndex, P.gen); });
		if (occOn()) compactOcc(P, 0);
		s_phaseMs[6] += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tC).count();
	}
	// (buildParallel, part 1) children [b, e): the fast-path verdict and record
	void fastRecords(size_t b, size_t e, bool useBands)
	{
		for (size_t i = b; i < e; i++)
		{
			if (i + 6 < e) OD_PREFETCH(_children.at(i + 6));
			BRec& r = _brec[i];
			r.code = -1;
			if (useBands && (*bands)[i] != band) { r.code = -4; continue; }
			ax::Node* c = _children.at(i);
			if (c->_odWatch != this) continue;
			auto* s = static_cast<ax::Sprite*>(c);
			if (s->_odSlotOwner != this || s->_odSlot < 0) continue;
			const Slot& sl = _slots[s->_odSlot];
			if (sl.keyed && sl.valid && sl.owner == s && sl.ver == s->odQuadVersion() && !s->odTransformUpdated()) fillRec(r, s->_odSlot);
		}
	}
	// (buildParallel, part 2, serial) the rest of children [lo, hi) and run formation, appended to _bquads (fast flips: a0 / a1 = the segment's
	// away entries, merged in before the child _awIns names; a pinned slot's place here is dead when it lives at its other key)
	size_t formRuns(Pass& P, ax::Renderer* renderer, uint32_t flags, size_t lo, size_t hi, size_t a0 = 0, size_t a1 = 0)
	{
		const size_t n = hi;
		size_t qcount = 0;   // (stream quads so far)
		const bool gpuOn = gpuMoveOn();
		size_t fast = 0;
		// (a normal visit below can change other children: the later records are re-checked through prepareChild)
		bool visited = false;
		const bool pinsHere = fastFlipOn() && ((_curIndex >> 16) & 7) == 3;
		for (size_t i = lo, ap = a0; i < n || ap < a1;)
		{
			const bool awt = ap < a1 && (i >= n || _awIns[ap] <= i);   // (an away entry's turn)
			const size_t ci = i;
			BRec& rec = awt ? _arec[ap] : _brec[i];
			if (awt) ap++;
			else i++;
			bool dead = false;
			if (rec.code == -4) continue;
			if (awt)
			{
				if (rec.code >= 0 && visited) rec.code = -1;
				awayResolve(rec, _away[ap - 1]);
				if (rec.code < 0) continue;
				dead = rec.pin != 2;
				s_ffWhy[dead ? 14 : 13]++;
			}
			else if (rec.code >= 0 && !visited) fast++;
			else if (rec.code == -2 && !visited) continue;   // (buildMany's verdicts: -2 nothing, -5 a normal visit)
			else
			{
				ax::Node* c = _children.at(ci);
				const int r = rec.code == -5 && !visited ? -3 : prepareChild(c);
				if (r == -3)
				{
					if (isBatchType(c))
					{
						if (auto* sp = static_cast<ax::Sprite*>(c); sp->_odSlotOwner == this && sp->_odSlot >= 0)
						{
							_slots[sp->_odSlot].valid = false;
							_slots[sp->_odSlot].pass = -1;
							if (_slots[sp->_odSlot].pinned) _ffDissolve.push_back(sp->_odSlot);   // (fast flips)
						}
					}
					closeRun(renderer);
					P.ops.push_back({-1, c});
					if (!_defer)
					{
						c->visit(renderer, _modelViewTransform, flags);
						visited = true;
					}
					continue;
				}
				if (r < 0) continue;
				fillRec(rec, r);
			}
			if (!awt) dead = pinsHere && rec.pin == 2;
			// run formation (appendSlot's, from the record)
			const bool gpu = gpuOn && rec.program && rec.program->getProgramType() == ax::rhi::ProgramType::POSITION_TEXTURE_COLOR;
			ax::Sprite* ow = gpu ? rec.owner : nullptr;
			auto findOwner = [&](RRun& r) -> OwnEnt* {
				size_t h = (reinterpret_cast<uintptr_t>(ow) >> 4) * 0x9E3779B97F4A7C15ull >> 53;   // 11 bits
				for (;; h = (h + 1) & 2047)
				{
					OwnEnt& e = _ownHash[h];
					if (e.tag != r.tag || e.p == ow) return &e;
				}
			};
			if (_runOpen)
			{
				RRun& r = *P.runs[P.runUsed - 1];
				const ax::BlendFunc rbf = runBlend(rec.bf, gpu);
				bool brk = r.rhiTexture != rec.rt || r.blend != rbf || r.batchId != rec.batchId || r.globalZ != rec.gz || r.gpu != gpu;
				if (brk) s_brkWhy[r.rhiTexture != rec.rt ? 0 : r.blend != rbf ? 1 : r.batchId != rec.batchId ? 2 : r.globalZ != rec.gz ? 3 : 4]++;
				if (!brk && ow && r.owners.size() >= kMaxOwners)
				{
					OwnEnt* e = findOwner(r);
					brk = e->tag != r.tag;
					if (brk) s_brkWhy[5]++;
				}
				if (brk) closeRun(renderer);
			}
			if (!_runOpen)
			{
				if (P.runUsed == P.runs.size()) P.runs.push_back(std::make_unique<RRun>());
				RRun& r = *P.runs[P.runUsed++];
				ax::rhi::Program* prog = gpu ? gpuProgramFor(runBlend(rec.bf, gpu)) : rec.program;
				if (r.program != prog)
				{
					if (r.ps) r.ps->release();
					if (r.ps2) { r.ps2->release(); r.ps2 = nullptr; }   // (the alternate: made again from the new one)
					r.ps = gpu ? new ax::rhi::ProgramState(prog) : rec.ps->clone();
					r.psStamp = 0;
					r.program = prog;
				}
				r.gpu = gpu;
				r.tag = ++s_runTag;
				r.owners.assign(1, nullptr);
				r.rhiTexture = rec.rt;
				r.vl = rec.vl;
				r.blend = runBlend(rec.bf, gpu);
				r.batchId = rec.batchId;
				r.globalZ = rec.gz;
				r.firstQuad = qcount;
				r.quads = 0;
				r.firstB = _bquads.size();
				r.nB = 0;
				_runOpen = true;
			}
			RRun& r = *P.runs[P.runUsed - 1];
			uint16_t lz = 0;
			if (ow)
			{
				OwnEnt* e = findOwner(r);
				if (e->tag != r.tag)
				{
					e->p = ow;
					e->tag = r.tag;
					e->idx = (uint16_t)r.owners.size();
					r.owners.push_back(ow);
				}
				lz = e->idx;
			}
			_bquads.push_back({rec.code, lz, gpu, rec.nq, (uint32_t)qcount, dead});
			qcount += rec.nq;
			r.quads += rec.nq;
			r.nB++;
		}
		s_fastChildren += fast;
		s_phaseMs[7] += (double)(hi - lo - fast);
		closeRun(renderer);
		return qcount;
	}
	// (buildParallel, part 3) quads [b, e) of _bquads - a segment's start at b0 - into the stream, their slots stamped
	void writeQuads(Pass& P, size_t b, size_t e, size_t b0, int pass, uint32_t gen)
	{
		const bool occ = occOn();
		for (size_t i = b; i < e; i++)
		{
			if (i + 4 < e) OD_PREFETCH(&_slots[_bquads[i + 4].slot]);
			const BQuad& bq = _bquads[i];
			Slot& sl = _slots[bq.slot];
			const uint32_t q = bq.qoff;
			if (bq.dead)   // (fast flips: the slot's place fields are its live place's - untouched here)
			{
				int no = 0;
				writeDead(sl, _pinData[bq.slot], P.verts.data() + (size_t)q * 4, q, bq.nq, bq.gpu, bq.lz, pass, gen,
						  occ ? P.occTmp.data() + (i - b0) * 4 * odocc::kMaxRects : nullptr, odocc::kMaxRects, occ ? &no : nullptr);
				if (occ) P.occFlag[i - b0] = (uint8_t)no;
				continue;
			}
			sl.gpu = bq.gpu;
			sl.lz = bq.lz;
			leaveStream(sl, pass);
			sl.pass = pass;
			sl.gen = gen;
			sl.ghost = false;
			sl.off = q;
			sl.nqs = bq.nq;
			emitSlot(P.verts.data() + (size_t)q * 4, sl, sl.bf);
			if (bq.gpu)
				for (uint32_t j = 0; j < bq.nq; j++) setOwnerZ(P.verts.data() + (size_t)(q + j) * 4, bq.lz, q + j, zAdditive(sl.bf));
			sl.occIdx = -1;
			sl.occCnt = 0;
			if (occ) P.occFlag[i - b0] = (uint8_t)emitOcc(P.occTmp.data() + (i - b0) * 4 * odocc::kMaxRects, sl, sl.bf, q, odocc::kMaxRects);
		}
	}
	// (buildParallel, part 4) the occluders compacted, run by run in quad order
	void compactOcc(Pass& P, size_t b0)
	{
		P.occ.clear();
		for (size_t i = 0; i < P.runUsed; i++)
		{
			RRun& r = *P.runs[i];
			r.occFirst = P.occ.size() / 4;
			r.occ = 0;
			if (!r.gpu) continue;
			for (size_t k = r.firstB, e = r.firstB + r.nB; k < e; k++)
				if (const int n = P.occFlag[k - b0])
				{
					Slot& sl = _slots[_bquads[k].slot];
					Place* dp = _bquads[k].dead ? &_pinData[_bquads[k].slot].dead : nullptr;   // (fast flips: a dead place's occluders)
					(dp ? dp->occIdx : sl.occIdx) = (int32_t)(P.occ.size() / 4);
					(dp ? dp->occCnt : sl.occCnt) = (uint8_t)n;
					const auto src = P.occTmp.begin() + (k - b0) * 4 * odocc::kMaxRects;
					P.occ.insert(P.occ.end(), src, src + 4 * n);
					r.occ += n;
				}
		}
	}
	// Several stale segments of the occlusion pass build together (nothing is issued meanwhile, so order doesn't matter):
	// one parallel job over their children, serial run formation, one parallel job over their quads.
	struct StaleSeg { size_t k, lo, hi, b0, nb; size_t a0 = 0, a1 = 0; };   // (a0 / a1: fast flips' away entries)
	std::vector<StaleSeg> _stale;
	struct BuildPiece { size_t lo, hi, seg; };
	std::vector<BuildPiece> _pieces;   // (buildMany's work items)
	static bool buildManyOn()
	{
		static const bool on = OdPool::get().threads() > 1;
		return on;
	}
	void buildMany(PassSet& S, int pi, ax::Renderer* renderer, uint32_t flags)
	{
		OdMs t(s_phaseMs[1]);
		OdSlotLap bl;   // (OPENDASH_FRAMETL s35 begin, s36 records, s37 run formation, s38 quad writes, s39 finish)
		size_t top = 0;
		for (const StaleSeg& g : _stale)
		{
			s_phaseMs[3] += (double)(g.hi - g.lo);
			beginBuild(*S.segs[g.k], (pi << 16) | (int)S.segs[g.k]->uid, g.hi - g.lo);
			top = std::max(top, g.hi);
		}
		if (_brec.size() < top) _brec.resize(top);
		bl.lap(35);
		auto tA = std::chrono::steady_clock::now();
		// (work items: pieces of at most kPiece children / quads across the stale segments, not whole segments - a frame's few
		// segments of unequal cost left threads idle; each child / quad is written by exactly one item either way)
		static constexpr size_t kPiece = 128;
		_pieces.clear();
		for (const StaleSeg& g : _stale)
			for (size_t lo = g.lo; lo < g.hi; lo += kPiece)
				_pieces.push_back({lo, std::min(g.hi, lo + kPiece), 0});
		OdPool::get().run(_pieces.size(), 1, [&](size_t b, size_t e) {
			for (size_t k = b; k < e; k++)
			{
				fastRecords(_pieces[k].lo, _pieces[k].hi, false);
				// (the rest's prepareChild here too - nothing is visited in buildMany, so no child's verdict depends on another's)
				for (size_t i = _pieces[k].lo; i < _pieces[k].hi; i++)
				{
					BRec& r = _brec[i];
					if (r.code != -1) continue;
					const int v = prepCheck(_children.at(i));
					if (v >= 0) fillRec(r, v);
					else r.code = v == -1 ? -1 : v == -2 ? -2 : v == -3 ? -5 : -6;
				}
			}
		});
		{
			// (slots made serially - the slot array grows - then those sprites prepared on the pool)
			_prepLate.clear();
			for (const StaleSeg& g : _stale)
				for (size_t i = g.lo; i < g.hi; i++)
					if (_brec[i].code == -6)
					{
						slotOf(static_cast<ax::Sprite*>(_children.at(i)));
						_prepLate.push_back(i);
					}
			OdPool::get().run(_prepLate.size(), 64, [&](size_t b, size_t e) {
				for (size_t k = b; k < e; k++)
				{
					const size_t i = _prepLate[k];
					auto* s = static_cast<ax::Sprite*>(_children.at(i));
					fillRec(_brec[i], prepFill(s, _slots[s->_odSlot], s->getTexture(), s->odPS(), s->odTriangles()));
				}
			});
		}
		// (fast flips: each segment's away entries - their records and places among its children - on the pool, after
		// every child was prepared above, so each slot they read is as the children's records left it)
		if (pi == 3 && fastFlipOn() && !_away.empty())
		{
			awaySize();
			_pieces.clear();
			for (size_t k = 0; k < _stale.size(); k++)
			{
				StaleSeg& g = _stale[k];
				awayRange(g.k, S.segs.size(), g.a0, g.a1);
				for (size_t j = g.a0; j < g.a1; j += kPiece) _pieces.push_back({j, std::min(g.a1, j + kPiece), k});
			}
			OdPool::get().run(_pieces.size(), 1, [&](size_t b, size_t e) {
				for (size_t q = b; q < e; q++) awayPrep(_pieces[q].lo, _pieces[q].hi, _stale[_pieces[q].seg].lo, _stale[_pieces[q].seg].hi, false);
			});
		}
		bl.lap(36);
		auto tB = std::chrono::steady_clock::now();
		s_phaseMs[4] += std::chrono::duration<double, std::milli>(tB - tA).count();
		_bquads.clear();
		for (StaleSeg& g : _stale)
		{
			Pass& P = *S.segs[g.k];
			_cur = &P;
			_curIndex = (pi << 16) | (int)P.uid;
			g.b0 = _bquads.size();
			const size_t qcount = formRuns(P, renderer, flags, g.lo, g.hi, g.a0, g.a1);
			g.nb = _bquads.size() - g.b0;
			P.verts.resize(qcount * 4);
			if (occOn())
			{
				P.occTmp.resize(g.nb * 4 * odocc::kMaxRects);
				P.occFlag.resize(g.nb);
			}
		}
		_cur = nullptr;
		bl.lap(37);
		auto tC = std::chrono::steady_clock::now();
		s_phaseMs[5] += std::chrono::duration<double, std::milli>(tC - tB).count();
		{
			_pieces.clear();
			for (size_t k = 0; k < _stale.size(); k++)
				for (size_t b = _stale[k].b0; b < _stale[k].b0 + _stale[k].nb; b += 2 * kPiece)
					_pieces.push_back({b, std::min(_stale[k].b0 + _stale[k].nb, b + 2 * kPiece), k});
			OdPool::get().run(_pieces.size(), 1, [&](size_t b, size_t e) {
				for (size_t q = b; q < e; q++)
				{
					const StaleSeg& g = _stale[_pieces[q].seg];
					Pass& P = *S.segs[g.k];
					writeQuads(P, _pieces[q].lo, _pieces[q].hi, g.b0, (pi << 16) | (int)P.uid, P.gen);
				}
			});
			// (each segment's occluders compacted once all its quads are written)
			if (occOn())
				OdPool::get().run(_stale.size(), 1, [&](size_t b, size_t e) {
					for (size_t k = b; k < e; k++) compactOcc(*S.segs[_stale[k].k], _stale[k].b0);
				});
		}
		s_phaseMs[6] += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tC).count();
		bl.lap(38);
		for (const StaleSeg& g : _stale)
		{
			Pass& P = *S.segs[g.k];
			fitStream(P);
			if (uploadPrep(P)) s_ups.push_back(&P);
			P.valid = true;
			P.builtVer = _segVer[g.k];
			P.childCount = g.hi - g.lo;
			P.bandsCopy.clear();
			if (g.hi - g.lo > 4 * segSize()) _relayout = true;   // (re-split next frame)
		}
		bl.lap(39);
	}
	Pass* _cur = nullptr;   // the pass being built
	int _curIndex = 0;
	ax::rhi::Buffer* _ib = nullptr;
	size_t _ibQuads = 0;
	ax::rhi::Buffer* _ibRev = nullptr;   // (occlusion) the quad pattern back to front: slot j = quad _ibQuads - 1 - j
	std::vector<std::pair<ax::rhi::Buffer*, unsigned int>> _retired;   // replaced buffers, kept while frames may use them
	ax::Mat4 _mvp;

	static std::vector<GDRangeNode*>& liveNodes()
	{
		static std::vector<GDRangeNode*> v;
		return v;
	}
	static GDRangeNode* findLive(void* p)
	{
		if (!p) return nullptr;
		for (GDRangeNode* n : liveNodes())
			if (n == p) return n;
		return nullptr;
	}
	static void onChanged(ax::Node* n, int kind)
	{
		// (a blend flip within the unified pair: a patch when the slot is in a unified-blend GPU run, else a structure change)
		if (kind == 2)
		{
			kind = 1;
			if (unifyOn())
				if (GDRangeNode* o = findLive(n->_odWatch))
				{
					auto* s = static_cast<ax::Sprite*>(n);
					if (s->_odSlotOwner == o && s->_odSlot >= 0 && s->_odSlot < (int)o->_slots.size() && o->_slots[s->_odSlot].gpu &&
						o->_slots[s->_odSlot].valid)
						kind = 0;
				}
		}
		if (auto* d = OdNotifyDefer::tl)
		{
			// (on a pool thread: the notice is resolved to its slot here, the queued flag taken atomically)
			if (kind == 0)
			{
				GDRangeNode* o = findLive(n->_odWatch);
				if (!o) { n->_odWatch = nullptr; return; }
				auto* s = static_cast<ax::Sprite*>(n);
				if (s->_odSlotOwner != o || s->_odSlot < 0) return;
				if (!odAtomicExchange(o->_slots[s->_odSlot].queued, true))
					d->emplace_back(o, s->_odSlot + 2);
				return;
			}
			d->emplace_back(n, kind);
			return;
		}
		GDRangeNode* o = findLive(n->_odWatch);
		if (!o)
		{
			n->_odWatch = nullptr;
			return;
		}
		if (kind != 0)
		{
			s_notices1++;
			if (n->getParent() == o) o->markKey(n->odSortKey(), 3);
			else o->_epoch++;
			if (fastFlipOn())   // (fast flips: a pinned sprite's other place is rebuilt too)
				if (o->pinnedSlot(n)) o->markKey(o->_pinData[static_cast<ax::Sprite*>(n)->_odSlot].away, 3);
			auto* sp = static_cast<ax::Sprite*>(n);   // (only batch-type sprites are watched)
			if (sp->_odSlotOwner == o && sp->_odSlot >= 0 && sp->_odSlot < (int)o->_slots.size()) o->_slots[sp->_odSlot].keyed = false;
			return;
		}
		auto* s = static_cast<ax::Sprite*>(n);   // (only batch-type sprites are watched)
		if (s->_odSlotOwner != o || s->_odSlot < 0) return;
		Slot& sl = o->_slots[s->_odSlot];
		if (!sl.queued)
		{
			sl.queued = true;
			o->_dirtySlots.push_back(s->_odSlot);
		}
	}
	static void replayDeferred(std::vector<std::pair<ax::Node*, int>>& v)
	{
		for (auto& [node, kind] : v)
		{
			if (kind >= 2) static_cast<GDRangeNode*>(node)->_dirtySlots.push_back(kind - 2);
			else node->odNotify(kind);
		}
		v.clear();
	}
	void freeSlot(int i)
	{
		if (i < 0 || i >= (int)_slots.size()) return;
		Slot& sl = _slots[i];
		if (sl.ghost)
		{
			sl.ghost = false;
			markKey(sl.ghostKey, 0);
			_otherSetsStale = true;
		}
		if (fastFlipOn())   // (fast flips: its places in streams go - their runs' owner tables name its owner)
		{
			if (sl.pinned)
			{
				markKey(_pinData[i].home, 0);
				markKey(_pinData[i].away, 0);
				unpin(sl);
			}
			if (i < (int)_pinData.size())
			{
				PinData& d = _pinData[i];
				if (d.orphan.pass >= 0 && placeCurrent(d.orphan)) markKey(d.orphanKey, 0);
				d.orphan = Place{};
			}
		}
		if (sl.owner && sl.owner->_odWatch == this) sl.owner->_odWatch = nullptr;
		sl.owner = nullptr;
		sl.valid = false;
		sl.pass = -1;
		_freeSlots.push_back(i);   // (a queued entry is skipped: no owner)
	}
	Slot& slotOf(ax::Sprite* s)
	{
		if (s->_odSlotOwner == this && s->_odSlot >= 0) return _slots[s->_odSlot];
		if (GDRangeNode* o = findLive(s->_odSlotOwner)) o->freeSlot(s->_odSlot);   // (it moved here from another layer)
		int i;
		if (!_freeSlots.empty()) { i = _freeSlots.back(); _freeSlots.pop_back(); }
		else { i = (int)_slots.size(); _slots.emplace_back(); }
		_slots[i] = Slot{};
		_slots[i].owner = s;
		s->_odSlot = i;
		s->_odSlotOwner = this;
		return _slots[i];
	}

	// A quad whose four vertex colours are all 0 adds nothing under a blend that keeps the destination for a zero source:
	// collapsed to one point so the rasteriser drops it.
	static void emitQuad(ax::V3F_T2F_C4B* dst, const ax::V3F_T2F_C4B* src, const ax::BlendFunc& bf)
	{
		std::memcpy(dst, src, sizeof(ax::V3F_T2F_C4B) * 4);
		for (int k = 0; k < 4; k++)
			if (src[k].color.r | src[k].color.g | src[k].color.b | src[k].color.a) return;
		if (bf.dst != ax::rhi::BlendFactor::ONE && bf.dst != ax::rhi::BlendFactor::ONE_MINUS_SRC_ALPHA) return;
		dst[1].position = dst[2].position = dst[3].position = dst[0].position;
		s_nullQuadsA.fetch_add(1, std::memory_order_relaxed);
	}

	static bool standardQuad(const unsigned short* i)
	{
		return i[0] == 0 && i[1] == 1 && i[2] == 2 && i[3] == 3 && i[4] == 2 && i[5] == 1;
	}

	// a vertex buffer for `quads` quads and the shared index pattern (replaced buffers live on in _retired)
	void ensureCapacity(Pass& P, size_t quads)
	{
		auto* drv = axdrv;
		if (quads > P.capQuads)
		{
			size_t cap = std::max<size_t>(P.capQuads, 1024);
			while (cap < quads) cap *= 2;
			P.capQuads = cap;
		}
		if (!_ib || P.capQuads > _ibQuads)
		{
			const size_t cap = P.capQuads;
			std::vector<uint32_t> idx(cap * 6);
			for (size_t q = 0; q < cap; q++)
			{
				const uint32_t b = (uint32_t)(q * 4);
				uint32_t* o = idx.data() + q * 6;
				o[0] = b + 0; o[1] = b + 1; o[2] = b + 2; o[3] = b + 3; o[4] = b + 2; o[5] = b + 1;   // PolygonInfo::setQuad's
			}
			if (_ib) _retired.emplace_back(_ib, _runFrame);
			_ib = drv->createBuffer(idx.size() * sizeof(uint32_t), ax::rhi::BufferType::INDEX, ax::rhi::BufferUsage::STATIC, idx.data());
			_ibQuads = cap;
			if (occOn())
			{
				for (size_t j = 0; j < cap; j++)
				{
					const uint32_t b = (uint32_t)((cap - 1 - j) * 4);
					uint32_t* o = idx.data() + j * 6;
					o[0] = b + 0; o[1] = b + 1; o[2] = b + 2; o[3] = b + 3; o[4] = b + 2; o[5] = b + 1;
				}
				if (_ibRev) _retired.emplace_back(_ibRev, _runFrame);
				_ibRev = drv->createBuffer(idx.size() * sizeof(uint32_t), ax::rhi::BufferType::INDEX, ax::rhi::BufferUsage::STATIC, idx.data());
			}
		}
	}

	// the frame's change notices: patch the reported sprites' quads in place; anything else rebuilds the segment. A slot records ONE stream, so
	// the segment a sprite leaves (held by another pass set's segment) is rebuilt when next drawn.
	void leaveStream(const Slot& sl, int newPass)
	{
		if (sl.pass < 0 || sl.pass == newPass) return;
		if (Pass* O = segPass(sl.pass); O && O->gen == sl.gen && O->valid) odAtomicStore(O->valid, false);
	}
	bool patchSlot(int i)
	{
		if (i < 0 || i >= (int)_slots.size()) return true;
		Slot& sl = _slots[i];
		sl.queued = false;
		ax::Sprite* s = sl.owner;
		if (!s) return true;
		Pass* SP = segPass(sl.pass);
		if (!SP || !SP->valid || SP->gen != sl.gen)
			return s->getParent() != this;   // a sprite of the layer the recorded passes do not hold
		const ax::TrianglesCommand::Triangles& tri = s->odTriangles();
		if (s->getParent() != this || !s->isVisible() || !s->getChildren().empty() || tri.vertCount != 4 || tri.indexCount != 6 ||
			!standardQuad(tri.indices))
			return false;
		Pass& P = *SP;
		if ((size_t)(sl.off + sl.nqs) * 4 > P.verts.size()) return false;
		// (a blend flip within its run - onChanged's kind 2: the slot takes the new blend; another run's blend is a rebuild)
		if (const ax::BlendFunc nbf = s->getBlendFunc(); nbf != sl.bf)
		{
			if (!sl.gpu || runBlend(nbf, true) != runBlend(sl.bf, true)) return false;
			sl.bf = nbf;
		}
		ax::MathUtil::transformVertices(sl.v, tri.verts, 4, s->getNodeToParentTransform());
		sl.ver = s->odQuadVersion();
		sl.valid = true;
		s->odConsumeTransformUpdated();
		// (its mesh for the new quad: a different number of quads does not fit its place in the stream - rebuilt)
		slotMesh(sl, s, s->getBlendFunc(), sl.program);
		if (quadsOf(sl) != sl.nqs) return false;
		emitSlot(P.verts.data() + (size_t)sl.off * 4, sl, s->getBlendFunc());
		if (sl.gpu)
			for (uint32_t j = 0; j < sl.nqs; j++) setOwnerZ(P.verts.data() + (size_t)(sl.off + j) * 4, sl.lz, sl.off + j, zAdditive(s->getBlendFunc()));
		if (P.occOn)
		{
			slotOcc(sl, s);
			// (its occluder is re-posed or dropped to a point; a quad built without one gets none until its segment is rebuilt)
			if (sl.occIdx >= 0 && (size_t)(sl.occIdx + sl.occCnt) * 4 <= P.occ.size())
			{
				emitOcc(P.occ.data() + sl.occIdx * 4, sl, s->getBlendFunc(), sl.off, sl.occCnt);
				if (!P.occTouched) odAtomicStore(P.occTouched, true);
			}
		}
		if (!P.needUpload) odAtomicStore(P.needUpload, true);
		return true;
	}
	void processDirty()
	{
		const size_t n = _dirtySlots.size();
		static std::vector<ax::Sprite*> rebuild;
		rebuild.clear();
		if (n >= 1024 && OdPool::get().threads() > 1)
		{
			static std::mutex rm;
			OdPool::get().run(n, 128, [&](size_t b, size_t e) {
				thread_local std::vector<ax::Sprite*> mine;
				mine.clear();
				for (size_t k = b; k < e; k++)
				{
					if (k + 4 < e)
						if (const int j = _dirtySlots[k + 4]; j >= 0 && j < (int)_slots.size() && _slots[j].owner) OD_PREFETCH(_slots[j].owner);
					const int si = _dirtySlots[k];
					if (!patchSlot(si)) mine.push_back(_slots[si].owner);
				}
				if (!mine.empty())
				{
					std::lock_guard<std::mutex> l(rm);
					rebuild.insert(rebuild.end(), mine.begin(), mine.end());
				}
			});
		}
		else
			for (int i : _dirtySlots)
				if (!patchSlot(i)) rebuild.push_back(_slots[i].owner);
		// (a sprite its segment cannot patch: that segment is rebuilt)
		for (ax::Sprite* sp : rebuild)
			if (sp && sp->getParent() == this)   // (one that left the layer: its removal marked it)
			{
				// (fast flips: a pinned sprite's live place is at its away key when it lives away)
				const Slot* ps = fastFlipOn() ? pinnedSlot(sp) : nullptr;
				markKey(ps && ps->pinAway ? _pinData[sp->_odSlot].away : sp->odSortKey(), 4);
			}
		s_dirtyQuads += n;
		_dirtySlots.clear();
	}

	bool canReplay(const Pass& P, bool useBands) const
	{
		if (!P.valid || P.epoch != _epoch || P.childCount != _children.size()) return false;
		if (useBands)
			return P.bandsCopy.size() == bands->size() && std::memcmp(P.bandsCopy.data(), bands->data(), bands->size()) == 0;
		return P.bandsCopy.empty();
	}

	// the ring entry this segment's next write goes into: one no frame has drawn from for kVbSafe frames
	void beginWrite(Pass& P, size_t bytes)
	{
		const unsigned now = _runFrame;
		bytes = std::max<size_t>(bytes, sizeof(ax::V3F_T2F_C4B) * 4);
		// (GL / WebGPU: no ring - bufferData orphans, writeBuffer is queue-ordered.)
		static const bool glOne = ax::rhi::DriverContext::isOpenGL() || ax::rhi::DriverContext::isWebGPU();
		if (glOne && P.vbCur >= 0 && P.vbCur < (int)P.vbs.size() && P.vbs[P.vbCur].cap >= bytes)
		{
			P.vb = P.vbs[P.vbCur].b;
			P.ovb = P.vbs[P.vbCur].ob;
			return;
		}
		int pick = -1;
		for (int i = 0; i < (int)P.vbs.size(); i++)
		{
			const Pass::VbEnt& e = P.vbs[i];
			if (i != P.vbCur && e.cap >= bytes && (!e.read || now - e.lastRead >= kVbSafe)) { pick = i; break; }
		}
		if (pick < 0)
		{
			// (a ring entry too small now and idle long enough: replaced)
			for (int i = 0; i < (int)P.vbs.size(); i++)
				if (i != P.vbCur && (!P.vbs[i].read || now - P.vbs[i].lastRead >= kVbSafe))
				{
					_retired.emplace_back(P.vbs[i].b, _runFrame);
					if (P.vbs[i].ob) _retired.emplace_back(P.vbs[i].ob, _runFrame);
					P.vbs.erase(P.vbs.begin() + i);
					if (P.vbCur > i) P.vbCur--;
					break;
				}
			Pass::VbEnt e;
			e.cap = std::max<size_t>(bytes + bytes / 4, s_noMesh ? 0 : 64 * 1024);   // (a giant level has thousands of segments: 2 GB of floors)
			// (the ring already keeps writes away from frames in flight: one backing per buffer, not the backend's per-frame copies)
			ax::rhi::t_odSingleBacking = true;
			e.b = axdrv->createBuffer(e.cap, ax::rhi::BufferType::VERTEX, ax::rhi::BufferUsage::DYNAMIC);
			if (occOn()) e.ob = axdrv->createBuffer(e.cap, ax::rhi::BufferType::VERTEX, ax::rhi::BufferUsage::DYNAMIC);
			ax::rhi::t_odSingleBacking = false;
			P.vbs.push_back(e);
			pick = (int)P.vbs.size() - 1;
		}
		P.vbs[pick].read = false;
		P.vbCur = pick;
		P.vb = P.vbs[pick].b;
		P.ovb = P.vbs[pick].ob;
	}
	// (after a build: meshed sprites take more than one quad, so grow the index buffer / ring entry and repoint the runs)
	void fitStream(Pass& P)
	{
		// (the index pattern also serves the occluder stream, which holds up to odocc::kMaxRects quads per sprite)
		const size_t quads = std::max(P.verts.size(), P.occ.size()) / 4;
		const size_t bytes = P.verts.size() * sizeof(ax::V3F_T2F_C4B);
		ax::rhi::Buffer* ib0 = _ib;
		if (quads > P.capQuads || quads > _ibQuads) ensureCapacity(P, quads);
		const bool small = P.vbCur < 0 || P.vbCur >= (int)P.vbs.size() || P.vbs[P.vbCur].cap < bytes;
		if (small) beginWrite(P, bytes);
		if (small || _ib != ib0)
			for (size_t i = 0; i < P.runUsed; i++)
			{
				P.runs[i]->cmd.setVertexBuffer(P.vb);
				P.runs[i]->cmd.setIndexBuffer(_ib, ax::CustomCommand::IndexFormat::U_INT);
			}
	}
	void upload(Pass& P)
	{
		OdMs t(s_phaseMs[8]);
		if (uploadPrep(P)) uploadCopy(P);
	}
	// upload, part 1 (serial): the bookkeeping and a grown occluder buffer - false: nothing to copy
	bool uploadPrep(Pass& P)
	{
		P.needUpload = false;
		if (P.verts.empty() || !P.vb) return false;
		if (P.occTouched)
		{
			P.occTouched = false;
			P.occVer++;
		}
		if (P.ovb && P.occOn && !P.occ.empty())
		{
			Pass::VbEnt* e = P.vbCur >= 0 && P.vbCur < (int)P.vbs.size() && P.vbs[P.vbCur].ob == P.ovb ? &P.vbs[P.vbCur] : nullptr;
			// (a segment of multi-rect occluders can hold more occluder quads than it draws: grow the occluder buffer)
			const size_t obytes = P.occ.size() * sizeof(ax::V3F_T2F_C4B);
			if (obytes > P.ovb->getCapacity())
			{
				if (!e)
					P.ovb = nullptr;   // (no ring entry to grow: this segment draws without occlusion)
				else
				{
					_retired.emplace_back(e->ob, _runFrame);
					ax::rhi::t_odSingleBacking = true;
					e->ob = axdrv->createBuffer(obytes + obytes / 4, ax::rhi::BufferType::VERTEX, ax::rhi::BufferUsage::DYNAMIC);
					ax::rhi::t_odSingleBacking = false;
					e->obGen = 0;
					P.ovb = e->ob;
				}
			}
		}
		return true;
	}
	// upload, part 2: the copies into the segment's own buffers (Vulkan: any thread - issueOccluded runs them on the pool)
	void uploadCopy(Pass& P)
	{
		P.vb->updateData(P.verts.data(), P.verts.size() * sizeof(ax::V3F_T2F_C4B));
		s_upBytes.fetch_add(P.verts.size() * sizeof(ax::V3F_T2F_C4B), std::memory_order_relaxed);
		if (P.ovb && P.occOn && !P.occ.empty())
		{
			Pass::VbEnt* e = P.vbCur >= 0 && P.vbCur < (int)P.vbs.size() && P.vbs[P.vbCur].ob == P.ovb ? &P.vbs[P.vbCur] : nullptr;
			if (!e || e->obGen != P.gen || e->obVer != P.occVer)
			{
				P.ovb->updateData(P.occ.data(), P.occ.size() * sizeof(ax::V3F_T2F_C4B));
				s_upBytes.fetch_add(P.occ.size() * sizeof(ax::V3F_T2F_C4B), std::memory_order_relaxed);
				if (e)
				{
					e->obGen = P.gen;
					e->obVer = P.occVer;
				}
			}
		}
	}

	// (a_position.z = owner + 512 * quad index, see gd_offset.vert; past 32767 quads: owner only, no occlusion)
	static void setOwnerZ(ax::V3F_T2F_C4B* q, uint16_t lz, uint32_t qi, bool additive = false)
	{
		float z = (float)lz + (qi < 32768 ? 512.f * (float)qi : 0.f);
		if (additive) z = -z - 1.f;   // (unifyOn: the additive mark - exact, z + 1 <= 2^24)
		q[0].position.z = q[1].position.z = q[2].position.z = q[3].position.z = z;
	}

	// this frame's displacement of every owner in the run, built once for its draw and its pre-pass draw
	static inline uint64_t s_poseEpoch = 1;
	static inline std::atomic<uint32_t> s_tabStamp{0};
	const std::vector<float>& ownerTable(RRun& r)
	{
		if (r.tabFrame == _runFrame) return r.tab;
		r.tabFrame = _runFrame;
		// (no GPU pose changed since it was built for these owners: the same table)
		if (tabCurrent(r)) return r.tab;
		r.tabEpoch = s_poseEpoch;
		r.tabTag = r.tag;
		r.tabStamp = s_tabStamp.fetch_add(1, std::memory_order_relaxed) + 1;
		std::vector<float>& tab = r.tab;
		const size_t n = r.owners.size();
		tab.assign(n * 8, 0.f);
		tab[0] = tab[3] = 1.f;   // (owner 0: none - identity)
		tab[6] = 1.f;            // (and group alpha 1)
		for (size_t i = 1; i < n; i++)
		{
			const ax::Sprite* o = r.owners[i];
			float* t = tab.data() + i * 8;
			t[0] = o->_odAff[0]; t[1] = o->_odAff[1]; t[2] = o->_odAff[2]; t[3] = o->_odAff[3];
			t[4] = o->_odDelta.x; t[5] = o->_odDelta.y;
			t[6] = o->_odAlpha;
		}
		return tab;
	}
	bool tabCurrent(const RRun& r) const
	{
		return r.tabEpoch == s_poseEpoch && r.tabTag == r.tag && !r.tab.empty();
	}
	// the run's owner table into a program state's uniform block, unless it holds this table already (thread-safe per run)
	void copyTab(RRun& r, ax::rhi::ProgramState* ps, uint32_t& stamp)
	{
		static const auto locName = std::string("u_offsets");
		if (stamp == r.tabStamp) return;
		const auto lo = ps->getUniformLocation(locName);
		stamp = r.tabStamp;
		if (lo) ps->setUniform(lo, r.tab.data(), r.tab.size() * sizeof(float));
	}
	void setGpuUniforms(RRun& r, ax::rhi::ProgramState* ps, const float depth[4], uint32_t& stamp)
	{
		static const auto depthName = std::string("u_depth"), locName = std::string("u_offsets");
		const auto lm = ps->getUniformLocation(ax::rhi::Uniform::MVP_MATRIX);
		const auto ld = ps->getUniformLocation(depthName);
		const auto lo = ps->getUniformLocation(locName);
		if (lm) ps->setUniform(lm, _mvp.m, sizeof(_mvp.m));
		if (ld) ps->setUniform(ld, depth, 4 * sizeof(float));
		const std::vector<float>& tab = ownerTable(r);
		// (a draw copies the block up to the run's last owner - the shader reads no owner past it)
		if (lm && ld && lo)
			ps->odSetUsed((uint32_t)std::max({lm.offset + 64, ld.offset + 16, lo.offset + (int)(tab.size() * sizeof(float))}));
		if (lo && ps->odCachedBlock < 0) ps->odCachedBlock = lo.cpuOffset;   // (the owner table's own block: kept while unchanged)
		if (stamp == r.tabStamp) return;   // (the program state holds this table already)
		stamp = r.tabStamp;
		if (lo) ps->setUniform(lo, tab.data(), tab.size() * sizeof(float));
	}
	// (occlusion) the depth state of a run's draw / pre-pass draw: only into the screen (an offscreen target's depth is not ours)
	static inline ax::rhi::CompareFunc s_prevDepthFunc = ax::rhi::CompareFunc::LESS;
	static void depthOn(bool write)
	{
		ax::Renderer* rd = ax::Director::getInstance()->getRenderer();
		const bool screen = rd->getRenderTarget() && rd->getRenderTarget()->isDefaultRenderTarget();
		s_prevDepthFunc = rd->getDepthCompareFunc();
		(screen ? s_depthScreen : s_depthOther)++;
		rd->setDepthTest(screen);
		rd->setDepthWrite(screen && write);
		rd->setDepthCompareFunc(ax::rhi::CompareFunc::LESS);
	}
	static void depthOff()
	{
		ax::Renderer* rd = ax::Director::getInstance()->getRenderer();
		rd->setDepthTest(false);
		rd->setDepthWrite(false);
		rd->setDepthCompareFunc(s_prevDepthFunc);
	}
	bool occluded(const RRun& r, const Pass& P) const { return P.depthBase >= 0 && P.ovb && r.gpu && r.globalZ == 0.f; }
	void addOccRun(RRun& r, ax::Renderer* renderer, Pass& P)
	{
		if (!r.ops) { r.ops = new ax::rhi::ProgramState(occProgram()); r.opsStamp = 0; }
		const float depth[4] = {(float)P.depthBase, 1.f, 2.f, 0.f};
		setGpuUniforms(r, r.ops, depth, r.opsStamp);
		r.ocmd.init(r.globalZ, r.blend);
		r.ocmd.odSetColorWriteMask(ax::rhi::ColorWriteMask::NONE);
		r.ocmd.setWeakPSVL(r.ops, r.vl);
		r.ocmd.setDrawType(ax::CustomCommand::DrawType::ELEMENT);
		r.ocmd.setPrimitiveType(ax::CustomCommand::PrimitiveType::TRIANGLE);
		r.ocmd.setVertexBuffer(P.ovb);
		// (front to back - issueOccluded: the run's occluders through the reversed pattern, its last quad first)
		if (_ibRev && r.occFirst + r.occ <= _ibQuads)
		{
			r.ocmd.setIndexBuffer(_ibRev, ax::CustomCommand::IndexFormat::U_INT);
			r.ocmd.setIndexDrawInfo((_ibQuads - r.occFirst - r.occ) * 6, r.occ * 6);
		}
		else
		{
			r.ocmd.setIndexBuffer(_ib, ax::CustomCommand::IndexFormat::U_INT);
			r.ocmd.setIndexDrawInfo(r.occFirst * 6, r.occ * 6);
		}
		static const ax::CustomCommand::CallBackFunc before = [] { depthOn(true); }, after = [] { depthOff(); };
		if (!r.ocmd.getBeforeCallback()) { r.ocmd.setBeforeCallback(before); r.ocmd.setAfterCallback(after); }
		s_occDraws++;
		renderer->addCommand(&r.ocmd);
	}
public:
	// (perf: ms in processDirty / segment builds / the occlusion issue phase, children rebuilt)
	static inline double s_phaseMs[12] = {};   // [4..6] buildParallel's record pass / serial run formation / quad writes, [7] non-fast children
	struct OdMs
	{
		// (only the perf log reads these: without it no clock read - on the web each is a call out to performance.now())
		static bool on()
		{
			static const bool t = odGetenv("OPENDASH_PERFLOG") != nullptr;
			return t;
		}
		double& acc;
		std::chrono::steady_clock::time_point t0;
		explicit OdMs(double& a) : acc(a)
		{
			if (on()) t0 = std::chrono::steady_clock::now();
		}
		~OdMs()
		{
			if (on()) acc += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		}
	};
	static inline uint64_t s_occDraws = 0, s_occQuads = 0, s_depthScreen = 0, s_depthOther = 0;   // (perf log)
	static inline uint64_t s_runDraws = 0, s_runQuads = 0;   // (perf log: colour-pass run draws / quads they draw)
	static inline std::atomic<uint64_t> s_upBytes{0};       // (perf log: vertex bytes uploaded - whole segment streams + occluder streams)
private:
	// the stale segments are built (deferred): this frame's draw orders, the pre-pass of every segment, then its draws
	void issueOccluded(PassSet& S, ax::Renderer* renderer, uint32_t flags)
	{
		ODSLOT(15);
		OdMs t(s_phaseMs[2]);
		static unsigned frame = ~0u;
		static int64_t order = 0;
		if (frame != _runFrame) { frame = _runFrame; order = 0; }
		for (auto& sp : S.segs)
		{
			Pass& P = *sp;
			const int64_t nq = (int64_t)(P.verts.size() / 4);
			P.depthBase = -1;
			if (P.valid && P.occOn && P.ovb && nq <= 32767 && order + nq < (int64_t(1) << 19) - 4)   // (depth 1 - (2k + 3) * 2^-20 > 0)
			{
				P.depthBase = order;
				order += nq;
			}
			if (P.needUpload)
			{
				// (before any command of the frame reads its ring entry)
				beginWrite(P, P.verts.size() * sizeof(ax::V3F_T2F_C4B));
				if (uploadPrep(P)) s_ups.push_back(&P);
			}
		}
		// (a frame the render thread renders: the stream and owner-table copies run in its job, before its commands.)
		const bool deferIssue = renderer->odDeferRender && !ax::rhi::DriverContext::isOpenGL();
		// the copies on the pool under Vulkan / WebGPU, on this thread for GL.
		if (deferIssue && !s_ups.empty())
		{
			renderer->odAddPreTask([this, ups = s_ups] {
				for (Pass* p : ups) uploadCopy(*p);
			});
			s_ups.clear();
		}
		{
			OdMs tu(s_phaseMs[8]);
			static const bool serialUp = ax::rhi::DriverContext::isOpenGL();
			if (!serialUp && s_ups.size() >= 2 && OdPool::get().threads() > 1)
				OdPool::get().run(s_ups.size(), 1, [this](size_t b, size_t e) { for (size_t i = b; i < e; i++) uploadCopy(*s_ups[i]); });
			else
				for (Pass* p : s_ups) uploadCopy(*p);
			s_ups.clear();
		}
		// (a deep job in flight draws with the runs' current program states: this frame's go to the alternates)
		if (ax::odrt::g_inFlight.load(std::memory_order_acquire) && ax::odrt::g_deep.load(std::memory_order_acquire))
			for (auto& sp : S.segs)
				for (const Op& op : sp->ops)
					if (op.run >= 0) odFlipRun(*sp->runs[op.run]);
		// every GPU-pose run's owner table and its program-state copies, on the pool
		{
			static std::vector<RRun*> tabRuns;
			tabRuns.clear();
			for (auto& sp : S.segs)
			{
				Pass& P = *sp;
				for (const Op& op : P.ops)
					if (op.run >= 0)
						if (RRun& r = *P.runs[op.run]; r.gpu && r.ps)
						{
							if (P.depthBase >= 0 && r.occ && occluded(r, P) && !r.ops) { r.ops = new ax::rhi::ProgramState(occProgram()); r.opsStamp = 0; }
							// (a run whose table is current and copied: ownerTable and the copies would return at once - not
							// sent to the pool)
							if (r.psStamp == r.tabStamp && (!r.ops || r.opsStamp == r.tabStamp) &&
								(r.tabFrame == _runFrame || tabCurrent(r)))
							{
								r.tabFrame = _runFrame;
								continue;
							}
							tabRuns.push_back(&r);
						}
			}
			static std::vector<uint8_t> tabCopy;   // (deferred: bit 0 the run's program state, 1 its pre-pass one, to be copied)
			tabCopy.assign(tabRuns.size(), 0);
			OdPool::get().run(tabRuns.size(), 4, [this, deferIssue](size_t b, size_t e) {
				for (size_t i = b; i < e; i++)
				{
					RRun& r = *tabRuns[i];
					ownerTable(r);
					if (deferIssue)
					{
						// (stamped now - setGpuUniforms below finds the copy done; the job does it)
						if (r.psStamp != r.tabStamp) { r.psStamp = r.tabStamp; tabCopy[i] |= 1; }
						if (r.ops && r.opsStamp != r.tabStamp) { r.opsStamp = r.tabStamp; tabCopy[i] |= 2; }
						continue;
					}
					copyTab(r, r.ps, r.psStamp);
					if (r.ops) copyTab(r, r.ops, r.opsStamp);
				}
			});
			if (deferIssue)
			{
				std::vector<std::pair<RRun*, uint8_t>> copies;
				for (size_t i = 0; i < tabRuns.size(); i++)
					if (tabCopy[i]) copies.push_back({tabRuns[i], tabCopy[i]});
				if (!copies.empty())
					renderer->odAddPreTask([copies = std::move(copies)] {
						static const auto locName = std::string("u_offsets");
						for (auto& [r, m] : copies)
							for (ax::rhi::ProgramState* ps : {(m & 1) ? r->ps : nullptr, (m & 2) ? r->ops : nullptr})
								if (ps)
									if (const auto lo = ps->getUniformLocation(locName))
										ps->setUniform(lo, r->tab.data(), r->tab.size() * sizeof(float));
					});
			}
		}
		auto t9 = std::chrono::steady_clock::now();
		// (the pre-pass front to back: the nearest depth lands first and the early depth test rejects what it hides)
		for (size_t si = 0; si < S.segs.size(); si++)
		{
			Pass& P = *S.segs[S.segs.size() - 1 - si];
			if (P.depthBase < 0) continue;
			for (size_t oi = 0; oi < P.ops.size(); oi++)
				if (const Op& op = P.ops[P.ops.size() - 1 - oi]; op.run >= 0)
					if (RRun& r = *P.runs[op.run]; r.occ && occluded(r, P))
					{
						s_occQuads += r.occ;
						addOccRun(r, renderer, P);
					}
		}
		auto t10 = std::chrono::steady_clock::now();
		s_phaseMs[9] += std::chrono::duration<double, std::milli>(t10 - t9).count();
		for (auto& sp : S.segs) replay(*sp, renderer, flags);
		s_phaseMs[10] += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t10).count();
	}
	bool _defer = false;   // (building for issueOccluded: record, issue nothing)
	static inline std::vector<Pass*> s_ups;   // (issueOccluded: the segments whose streams this frame re-sends)

	void addRun(RRun& r, ax::Renderer* renderer, Pass& P)
	{
		r.ps->setTexture(r.rhiTexture);
		const bool depth = occluded(r, P);
		if (r.gpu)
		{
			const float d[4] = {depth ? (float)P.depthBase : 0.f, depth ? 1.f : 0.f, 3.f, 0.f};
			setGpuUniforms(r, r.ps, d, r.psStamp);
		}
		else if (const auto loc = r.ps->getUniformLocation(ax::rhi::Uniform::MVP_MATRIX))
			r.ps->setUniform(loc, _mvp.m, sizeof(_mvp.m));
		r.cmd.init(r.globalZ, r.blend);
		r.cmd.setWeakPSVL(r.ps, r.vl);
		{
			static const ax::CustomCommand::CallBackFunc before = [] { depthOn(false); }, after = [] { depthOff(); };
			if (depth != (bool)r.cmd.getBeforeCallback())
			{
				r.cmd.setBeforeCallback(depth ? before : nullptr);
				r.cmd.setAfterCallback(depth ? after : nullptr);
			}
		}
		r.cmd.setDrawType(ax::CustomCommand::DrawType::ELEMENT);
		r.cmd.setPrimitiveType(ax::CustomCommand::PrimitiveType::TRIANGLE);
		r.cmd.setVertexBuffer(P.vb);
		if (P.vbCur >= 0)
		{
			P.vbs[P.vbCur].lastRead = _runFrame;
			P.vbs[P.vbCur].read = true;
		}
		r.cmd.setIndexBuffer(_ib, ax::CustomCommand::IndexFormat::U_INT);
		r.cmd.setIndexDrawInfo(r.firstQuad * 6, r.quads * 6);
		s_runDraws++;
		s_runQuads += r.quads;
		renderer->addCommand(&r.cmd);
	}

	void replay(Pass& P, ax::Renderer* renderer, uint32_t flags)
	{
		if (P.needUpload)
		{
			beginWrite(P, P.verts.size() * sizeof(ax::V3F_T2F_C4B));
			upload(P);
		}
		for (const Op& op : P.ops)
		{
			if (op.run >= 0) addRun(*P.runs[op.run], renderer, P);
			else op.node->visit(renderer, _modelViewTransform, flags);
		}
	}

	void build(Pass& P, int pi, ax::Renderer* renderer, uint32_t flags, bool filtered, bool useBands, size_t lo, size_t hi)
	{
		beginBuild(P, pi, hi - lo);
		_cur = &P;
		_curIndex = pi;
		// (a big segment: the fast-path verdicts are computed on the OdPool first)
		const bool preFast = hi - lo >= parBuildMin() && OdPool::get().threads() > 1 && !(filtered && !useBands);
		if (preFast)
		{
			buildParallel(P, renderer, flags, useBands, lo, hi);
			_cur = nullptr;
			fitStream(P);
			upload(P);
			P.valid = true;
			return;
		}
		// (fast flips: the segment's away entries, each appended before the child _awIns names - prepared when appended)
		size_t ap = _bA0;
		const size_t a1 = _bA1;
		if (ap < a1)
		{
			awaySize();
			awayPrep(ap, a1, lo, hi, true);
		}
		for (size_t i = lo; i < hi; i++)
		{
			while (ap < a1 && _awIns[ap] <= i) appendAway(ap++);
			ax::Node* c = _children.at(i);
			if (filtered && !(useBands ? (*bands)[i] == band : (filter && filter(c)))) continue;
			if (!retainOrInvalidate(c))
			{
				closeRun(renderer);
				P.ops.push_back({-1, c});
				if (!_defer) c->visit(renderer, _modelViewTransform, flags);
			}
		}
		while (ap < a1) appendAway(ap++);
		closeRun(renderer);
		_cur = nullptr;
		fitStream(P);
		upload(P);
		P.valid = true;
	}
	void beginBuild(Pass& P, int pi, size_t children)
	{
		P.valid = false;
		// (unique over every segment ever built: a slot recorded in a dropped segment never matches a new one at its index)
		static uint32_t s_genSeq = 0;
		P.gen = ++s_genSeq;
		P.verts.clear();
		P.occ.clear();
		P.occOn = occOn();
		P.ops.clear();
		P.runUsed = 0;
		ensureCapacity(P, children);
		beginWrite(P, children * 4 * sizeof(ax::V3F_T2F_C4B));
	}
	void closeRun(ax::Renderer* renderer)
	{
		if (!_runOpen) return;
		_runOpen = false;
		Pass& P = *_cur;
		RRun& r = *P.runs[P.runUsed - 1];
		if (r.quads == 0) { P.runUsed--; return; }
		P.ops.push_back({(int)P.runUsed - 1, nullptr});
		if (!_defer) addRun(r, renderer, P);
	}

	// a sprite drawn by the normal visit this frame has its transform-changed flag consumed there: its cached quad is stale
	bool retainOrInvalidate(ax::Node* c)
	{
		if (retainChild(c)) return true;
		if (isBatchType(c))
		{
			if (auto* s = static_cast<ax::Sprite*>(c); s->_odSlotOwner == this && s->_odSlot >= 0)
			{
				_slots[s->_odSlot].valid = false;
				_slots[s->_odSlot].pass = -1;
				if (_slots[s->_odSlot].pinned) _ffDissolve.push_back(s->_odSlot);   // (fast flips)
			}
		}
		return false;
	}

	bool retainChild(ax::Node* c)
	{
		const int r = prepareChild(c);
		// (fast flips: a pinned sprite living at its away key has its dead place here, at its child)
		if (r >= 0) appendSlot(_slots[r].owner, _slots[r], _slots[r].pinAway && _slots[r].pinned && ((_curIndex >> 16) & 7) == 3);
		return r != -3;
	}

	// retainChild without the append: >= 0 the slot of a sprite drawn from its cached quad, -2 kept but draws nothing,
	// -3 visited normally
	int prepareChild(ax::Node* c)
	{
		// fast path: a keyed sprite whose structure and quad did not change - the cached key and quad, nothing else read
		if (c->_odWatch == this)
		{
			auto* s = static_cast<ax::Sprite*>(c);
			if (s->_odSlotOwner == this && s->_odSlot >= 0)
			{
				Slot& sl = _slots[s->_odSlot];
				if (sl.keyed && sl.valid && sl.owner == s && sl.ver == s->odQuadVersion() && !s->odTransformUpdated())
				{
					s_fastChildren++;
					return s->_odSlot;
				}
			}
		}
		if (!isBatchType(c)) return -3;
		c->_odWatch = this;   // (every sprite of the layer reports its structure changes - becoming visible included)
		if (!c->getChildren().empty()) return -3;
		auto* s = static_cast<ax::Sprite*>(c);
		if (!s->isVisible()) return -2;   // (Node::visit returns before anything else)
		if (s->odNormalizedPosition()) return -3;
		ax::Texture2D* tex = s->getTexture();
		ax::rhi::ProgramState* ps = s->odPS();
		if (!tex || !tex->getRHITexture() || !ps || !ps->isBatchable() || !s->odVL()) return -3;
		if (!s->odVisitableByCamera()) return -2;
		const ax::TrianglesCommand::Triangles& tri = s->odTriangles();
		if (tri.vertCount == 0 || tri.indexCount == 0) return -2;
		if (tri.vertCount != 4 || tri.indexCount != 6 || !standardQuad(tri.indices)) return -3;
		Slot& sl = slotOf(s);
		return prepFill(s, sl, tex, ps, tri);
	}
	// (prepareChild's end: the slot's quad, key and mesh from the sprite - touches only the sprite and its slot)
	int prepFill(ax::Sprite* s, Slot& sl, ax::Texture2D* tex, ax::rhi::ProgramState* ps, const ax::TrianglesCommand::Triangles& tri)
	{
		const bool stale = !sl.valid || sl.ver != s->odQuadVersion() || s->odTransformUpdated();
		if (stale)
		{
			ax::V3F_T2F_C4B fresh[4];
			ax::MathUtil::transformVertices(fresh, tri.verts, 4, s->getNodeToParentTransform());
			std::memcpy(sl.v, fresh, sizeof(fresh));
			sl.ver = s->odQuadVersion();
			sl.valid = true;
			s->odConsumeTransformUpdated();
			slotOcc(sl, s);
		}
		sl.rt = tex->getRHITexture();
		sl.ps = ps;
		sl.program = ps->getProgram();
		sl.vl = s->odVL();
		sl.bf = s->getBlendFunc();
		sl.batchId = ps->getBatchId();
		sl.gz = s->getGlobalZOrder();
		sl.keyed = true;
		slotMesh(sl, s, sl.bf, sl.program);   // (quad, blend and program as they are now)
		return s->_odSlot;
	}

	// (buildMany, on the pool) prepareChild's verdict for a child the fast path left: -2 nothing, -3 a normal visit, -6 a batchable sprite
	// without a slot yet, >= 0 its prepared slot; -1 = left to prepareChild (vtable not classified yet). Touches only the child, its slot or a locked cache.
	int prepCheck(ax::Node* c)
	{
		const void* vt = *reinterpret_cast<void* const*>(c);
		int cls = -1;
		for (const auto& [v, yes] : _vtClass)
			if (v == vt) { cls = yes ? 1 : 0; break; }
		if (cls < 0) return -1;
		if (cls == 0) return -3;
		c->_odWatch = this;
		if (!c->getChildren().empty()) return -3;
		auto* s = static_cast<ax::Sprite*>(c);
		if (!s->isVisible()) return -2;
		if (s->odNormalizedPosition()) return -3;
		ax::Texture2D* tex = s->getTexture();
		ax::rhi::ProgramState* ps = s->odPS();
		if (!tex || !tex->getRHITexture() || !ps || !ps->isBatchable() || !s->odVL()) return -3;
		if (!s->odVisitableByCamera()) return -2;
		const ax::TrianglesCommand::Triangles& tri = s->odTriangles();
		if (tri.vertCount == 0 || tri.indexCount == 0) return -2;
		if (tri.vertCount != 4 || tri.indexCount != 6 || !standardQuad(tri.indices)) return -3;
		if (s->_odSlotOwner != this || s->_odSlot < 0) return -6;
		return prepFill(s, _slots[s->_odSlot], tex, ps, tri);
	}
	std::vector<size_t> _prepLate;

	// (fast flips, the serial build) away entry j: its sprite prepared now, appended at its away key - live there when the
	// slot lives away, else its dead place
	void appendAway(size_t j)
	{
		BRec& r = _arec[j];
		awayResolve(r, _away[j]);
		if (r.code < 0) return;
		Slot& sl = _slots[r.code];
		s_ffWhy[sl.pinAway ? 13 : 14]++;
		appendSlot(sl.owner, sl, !sl.pinAway);
	}
	// the sprite's cached quad into the pass being built, extending the open run or starting one (dead: fast flips, a
	// pinned slot's dead place - formed into the run as if live, written by writeDead)
	void appendSlot(ax::Sprite* s, Slot& sl, bool dead = false)
	{
		Pass& P = *_cur;
		const bool gpu = gpuMoveOn() && sl.program && sl.program->getProgramType() == ax::rhi::ProgramType::POSITION_TEXTURE_COLOR;
		auto* ow = gpu ? static_cast<ax::Sprite*>(s->_odOwner) : nullptr;
		if (_runOpen)
		{
			RRun& r = *P.runs[P.runUsed - 1];
			if (r.rhiTexture != sl.rt || r.blend != runBlend(sl.bf, gpu) || r.batchId != sl.batchId || r.globalZ != sl.gz || r.gpu != gpu ||
				(ow && ow->_odRunTag != r.tag && r.owners.size() >= kMaxOwners))
				closeRun(_director->getRenderer());
		}
		if (!_runOpen)
		{
			if (P.runUsed == P.runs.size()) P.runs.push_back(std::make_unique<RRun>());
			RRun& r = *P.runs[P.runUsed++];
			ax::rhi::Program* prog = gpu ? gpuProgramFor(runBlend(sl.bf, gpu)) : sl.program;
			if (r.program != prog)
			{
				if (r.ps) r.ps->release();
				if (r.ps2) { r.ps2->release(); r.ps2 = nullptr; }   // (the alternate: made again from the new one)
				r.ps = gpu ? new ax::rhi::ProgramState(prog) : sl.ps->clone();   // (the sprite's own uniforms; MVP + texture are set per run)
				r.psStamp = 0;
				r.program = prog;
			}
			r.gpu = gpu;
			r.tag = ++s_runTag;
			r.owners.assign(1, nullptr);
			r.rhiTexture = sl.rt;
			r.vl = sl.vl;
			r.blend = runBlend(sl.bf, gpu);
			r.batchId = sl.batchId;
			r.globalZ = sl.gz;
			r.firstQuad = P.verts.size() / 4;
			r.quads = 0;
			r.occFirst = P.occ.size() / 4;
			r.occ = 0;
			_runOpen = true;
		}
		RRun& r = *P.runs[P.runUsed - 1];
		uint16_t lz = 0;
		if (ow)
		{
			if (ow->_odRunTag != r.tag)
			{
				ow->_odRunTag = r.tag;
				ow->_odRunIdx = (uint16_t)r.owners.size();
				r.owners.push_back(ow);
			}
			lz = ow->_odRunIdx;
		}
		if (dead)
		{
			const uint32_t off = (uint32_t)(P.verts.size() / 4);
			const int nq = quadsOf(sl);
			P.verts.resize(P.verts.size() + 4 * (size_t)nq);
			ax::V3F_T2F_C4B o[4 * odocc::kMaxRects];
			int n = 0;
			writeDead(sl, _pinData[s->_odSlot], P.verts.data() + (size_t)off * 4, off, (uint8_t)nq, gpu, lz, _curIndex, P.gen, o, odocc::kMaxRects,
					  P.occOn && gpu ? &n : nullptr);
			if (n)
			{
				_pinData[s->_odSlot].dead.occIdx = (int32_t)(P.occ.size() / 4);
				_pinData[s->_odSlot].dead.occCnt = (uint8_t)n;
				P.occ.insert(P.occ.end(), o, o + 4 * n);
				r.occ += n;
			}
			r.quads += (size_t)nq;
			return;
		}
		sl.gpu = gpu;
		sl.lz = lz;
		leaveStream(sl, _curIndex);
		sl.pass = _curIndex;
		sl.gen = P.gen;
		sl.ghost = false;
		sl.off = (uint32_t)(P.verts.size() / 4);
		const int nq = quadsOf(sl);
		sl.nqs = (uint8_t)nq;
		P.verts.resize(P.verts.size() + 4 * (size_t)nq);
		emitSlot(P.verts.data() + (size_t)sl.off * 4, sl, sl.bf);
		if (gpu)
			for (int j = 0; j < nq; j++) setOwnerZ(P.verts.data() + (size_t)(sl.off + j) * 4, lz, sl.off + j, zAdditive(sl.bf));
		sl.occIdx = -1;
		sl.occCnt = 0;
		if (P.occOn && gpu)
		{
			ax::V3F_T2F_C4B o[4 * odocc::kMaxRects];
			if (const int n = emitOcc(o, sl, sl.bf, sl.off, odocc::kMaxRects))
			{
				sl.occIdx = (int32_t)(P.occ.size() / 4);
				sl.occCnt = (uint8_t)n;
				P.occ.insert(P.occ.end(), o, o + 4 * n);
				r.occ += n;
			}
		}
		r.quads += (size_t)nq;
	}

};

// GJBaseGameLayer::minZOrderForShaderZ / maxZOrderForShaderZ (:422613 / :422638): z-order range of shader layer 1..15
inline int gdMinZOrderForShaderZ(int l)
{
	static const int t[15] = {-1600, -1600, -1500, -1200, -900, -600, -300, 39, 100, 400, 700, 1000, 1400, 1400, 1400};
	return (l < 1 || l > 15) ? 0 : t[l - 1];
}
inline int gdMaxZOrderForShaderZ(int l)
{
	switch (l)
	{
	case 1: case 2: return -1600;
	case 8: return 61;
	case 15: return 1400;
	default: return (l >= 3 && l <= 14) ? gdMinZOrderForShaderZ(l + 1) - 1 : 0;
	}
}

// The ShaderLayer's draw side: the render texture (the GL frame in pixels, PC setupShader) and the sprite that draws it
// with GD's uber shader.
struct GDShaderRenderer
{
	ax::RenderTexture* rt = nullptr;
	ax::Sprite* sprite = nullptr;
	ax::rhi::ProgramState* ps = nullptr;
	bool ok = false;
	ax::Vec2 baseScale{1.f, 1.f};   // the sprite's scale that maps the full target onto the screen
	bool pixelating = false;        // the target texture is currently sampled without filtering (Pixelate)

	void init(ax::Size frame, ax::Size winSize)
	{
		// GD's RT is the GL frame in pixels (PC setupShader 0x481da0); keeping the scene's projection (setKeepMatrix) maps the
		// whole canvas onto it.
		const float csf = ax::Director::getInstance()->getContentScaleFactor();
		const bool useFrame = frame.width >= 1.f && frame.height >= 1.f && csf > 0.f;
		const int w = useFrame ? std::max(1, (int)std::lround(frame.width / csf)) : (int)std::ceil(winSize.width);
		const int h = useFrame ? std::max(1, (int)std::lround(frame.height / csf)) : (int)std::ceil(winSize.height);
		rt = ax::RenderTexture::create(w, h, ax::rhi::PixelFormat::RGBA8);
		if (!rt) return;
		rt->retain();
		if (useFrame) rt->setKeepMatrix(true);
		auto* prog = axpm->loadProgram("positionTextureColor_vs", "custom/gd_shader_fs", ax::rhi::VertexLayoutKind::Sprite);
		if (!prog) return;
		sprite = ax::Sprite::createWithTexture(rt->getSprite()->getTexture());
		sprite->retain();
		sprite->setFlippedY(rt->getSprite()->isFlippedY());
		sprite->setAnchorPoint(ax::Vec2(0.f, 0.f));
		sprite->setPosition(ax::Vec2(0.f, 0.f));
		baseScale = ax::Vec2(winSize.width / sprite->getContentSize().width, winSize.height / sprite->getContentSize().height);
		sprite->setScale(baseScale.x, baseScale.y);
		// GD's sprite takes its blend from the RT texture (not premultiplied): SRC_ALPHA / ONE_MINUS_SRC_ALPHA
		sprite->setBlendFunc(ax::BlendFunc::ALPHA_NON_PREMULTIPLIED);
		ps = new ax::rhi::ProgramState(prog);
		sprite->setProgramState(ps, true);
		ok = true;
	}
	void push(const GDShaderLayer& s)
	{
		for (const auto& [name, v] : s.uniforms)
		{
			const auto loc = ps->getUniformLocation(name);
			if (loc) ps->setUniform(loc, v.data(), v.size() * sizeof(float));
		}
		// GD's effect positions are in GL render-texture space (v = 0 at the bottom); an unflipped RT (Vulkan) runs v top-down
		const float flip = rt->getSprite()->isFlippedY() ? 0.f : 1.f;
		if (const auto loc = ps->getUniformLocation("_odFlipY")) ps->setUniform(loc, &flip, sizeof(float));
	}
	// a new target for another window size; the old one may still be drawn by frames in flight, so it goes a second later
	void reinit(ax::Size frame, ax::Size winSize)
	{
		if (sprite || rt)
		{
			static int s_key = 0;
			auto* oldSprite = sprite;
			auto* oldRt = rt;
			ax::Director::getInstance()->getScheduler()->schedule(
				[oldSprite, oldRt](float) {
					if (oldSprite) oldSprite->release();
					if (oldRt) oldRt->release();
				},
				&s_key, 0.f, 0, 1.f, false, "odShaderRt" + std::to_string(++s_key));
		}
		sprite = nullptr;
		rt = nullptr;
		ps = nullptr;
		ok = false;
		init(frame, winSize);
	}
	~GDShaderRenderer()
	{
		if (sprite) sprite->release();
		if (rt) rt->release();
	}
};
