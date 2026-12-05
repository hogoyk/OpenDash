#include "MotionTrail.h"
#include "axmol/math/Vertex.h"
#include "axmol/renderer/Texture2D.h"
#include "axmol/renderer/TextureCache.h"
#include "axmol/base/Director.h"

#include <cmath>

USING_NS_AX;

MotionTrail* MotionTrail::create(float fade, float minSeg, float stroke, const Color32& color, std::string_view path)
{
	auto* streak = new MotionTrail();
	if (!streak->initWithFade(fade, minSeg, stroke, color, path))
	{
		delete streak;
		return nullptr;
	}
	streak->autorelease();
	return streak;
}

MotionTrail* MotionTrail::create(float fade, float minSeg, float stroke, const Color32& color, Texture2D* texture)
{
	auto* streak = new MotionTrail();
	if (!streak->initWithFade(fade, minSeg, stroke, color, texture))
	{
		delete streak;
		return nullptr;
	}
	streak->autorelease();
	return streak;
}

// CCMotionStreak::initWithFade (0x5eef0): axmol's setup (node at 0, anchor 0 ignored, fast mode, minSeg^2, 1/fade,
// texture, colour, scheduleUpdate), with GD's capacity: (2 + (int)(fade * 60)) * 5 points instead of fade * fps + 2
bool MotionTrail::initWithFade(float fade, float minSeg, float stroke, const Color32& color, Texture2D* texture)
{
	if (!MotionStreak::initWithFade(fade, minSeg, stroke, color, texture)) return false;
	_maxPoints = (unsigned int)(int)((float)(2 + (int)(fade * 60.f)) * 5.f);
	_pointState = static_cast<float*>(realloc(_pointState, sizeof(float) * _maxPoints));
	_pointVertexes = static_cast<Vec2*>(realloc(_pointVertexes, sizeof(Vec2) * _maxPoints));
	const unsigned int vertexCount = _maxPoints * 2;
	_vertices.resize(vertexCount);
	memset(_vertices.data(), 0, sizeof(V2F_T2F_C4B) * vertexCount);
	_customCommand.createVertexBuffer(sizeof(V2F_T2F_C4B), vertexCount, CustomCommand::BufferUsage::DYNAMIC);
	_customCommand.updateVertexBuffer(_vertices.data(), sizeof(V2F_T2F_C4B) * vertexCount);
	_nuPoints = _previousNuPoints = 0;
	_origin = Vec2::zero;
	return true;
}

// 0x5f0e0: the texture through the texture cache
bool MotionTrail::initWithFade(float fade, float minSeg, float stroke, const Color32& color, std::string_view path)
{
	return initWithFade(fade, minSeg, stroke, color, _director->getTextureCache()->addImage(path));
}

void MotionTrail::reset()
{
	_nuPoints = 0;
	_repeatTime = 0.f;
}

// CCMotionStreak::enableRepeatMode (0x5ee40)
void MotionTrail::enableRepeatMode(float speed)
{
	_repeatSpeed = speed;
	_repeatMode = true;
	_repeatTime = 0.f;
	if (_texture)
		_texture->setTexParameters({.minFilter = rhi::SamplerFilter::LINEAR, .magFilter = rhi::SamplerFilter::LINEAR,
									.sAddressMode = rhi::SamplerAddressMode::REPEAT,
									.tAddressMode = rhi::SamplerAddressMode::REPEAT});
}

// the node itself (MotionStreak's setPosition only moves the head)
void MotionTrail::placeNode(const Vec2& p)
{
	_position = p;
	_transformUpdated = _transformDirty = _inverseDirty = true;
	odNotify(0);
}

void MotionTrail::update(float dt)
{
	if (!_startingPositionInitialized) return;
	const float fadeStep = dt * _fadeDelta;

	// the points are kept relative to _origin (the node's position); an empty streak, or a head more than 8192 away
	// on either axis, moves the origin onto the head and the kept points and vertices with it
	Vec2 head = _positionR - _origin;
	if (_nuPoints == 0 || std::fabs(head.x) > 8192.f || std::fabs(head.y) > 8192.f)
	{
		for (unsigned int p = 0; p < _nuPoints; ++p)
		{
			_pointVertexes[p] -= head;
			_vertices[p * 2].position -= head;
			_vertices[p * 2 + 1].position -= head;
		}
		_origin = _positionR;
		placeNode(_origin);
		head = Vec2::zero;
	}

	// every point loses fadeStep of life; the dead ones are dropped and the rest packed down, alpha = life
	unsigned int dead = 0;
	for (unsigned int p = 0; p < _nuPoints; ++p)
	{
		_pointState[p] -= fadeStep;
		if (_pointState[p] <= 0.f)
		{
			++dead;
			continue;
		}
		const unsigned int to = p - dead;
		V2F_T2F_C4B* dst = &_vertices[to * 2];
		if (dead)
		{
			const V2F_T2F_C4B* src = &_vertices[p * 2];
			_pointState[to] = _pointState[p];
			_pointVertexes[to] = _pointVertexes[p];
			dst[0].position = src[0].position;
			dst[1].position = src[1].position;
			dst[0].color = src[0].color;
			dst[1].color = src[1].color;
		}
		const uint8_t alpha = _dontOpacityFade ? 255 : static_cast<uint8_t>(static_cast<int>(_pointState[to] * 255.f));
		dst[0].color.a = alpha;
		dst[1].color.a = alpha;
	}
	_nuPoints -= dead;

	if (_nuPoints < _maxPoints && _appendNewPoints)
	{
		bool place = true;
		if (_nuPoints)
		{
			const Vec2 toLast = _pointVertexes[_nuPoints - 1] - head;
			const bool closeToLast = _minSeg > toLast.x * toLast.x + toLast.y * toLast.y;
			bool closeToPrev = false;
			if (_nuPoints != 1)
			{
				const Vec2 toPrev = _pointVertexes[_nuPoints - 2] - head;
				closeToPrev = _minSeg + _minSeg > toPrev.x * toPrev.x + toPrev.y * toPrev.y;
			}
			if (closeToLast || closeToPrev)
				place = false;
			else if (_maxSeg != 0.f && _pointVertexes[_nuPoints - 1].distance(head) > _maxSeg)
			{
				// a jump past m_fMaxSeg: the streak restarts as one point at the head, which becomes the origin
				_nuPoints = 1;
				_origin = _positionR;
				placeNode(_origin);
				_pointVertexes[0] = Vec2::zero;
				_pointState[0] = 1.f;
				place = false;
			}
		}
		if (place)
		{
			const unsigned int n = _nuPoints;
			_pointVertexes[n] = head;
			_pointState[n] = 1.f;
			Color32 c = _displayedColor;
			c.a = 255;
			_vertices[n * 2].color = c;
			_vertices[n * 2 + 1].color = c;
			if (n && _fastMode)
			{
				if (n > 1) vertexLineToPolygon(_pointVertexes, _stroke, _vertices.data(), n, 1);
				else vertexLineToPolygon(_pointVertexes, _stroke, _vertices.data(), 0, 2);
			}
			_nuPoints = n + 1;
		}
	}

	if (!_fastMode) vertexLineToPolygon(_pointVertexes, _stroke, _vertices.data(), 0, _nuPoints);

	// repeat mode: the scroll advances by the points that died, wrapped once speed * time passes 1024
	if (_repeatMode)
	{
		if (dead) _repeatTime += static_cast<float>(dead);
		const float scroll = _repeatSpeed * _repeatTime;
		if (scroll > 1024.f) _repeatTime -= std::floor(scroll) / _repeatSpeed;
	}

	// texture v along the streak: rewritten when the point count changed, and every update in repeat mode
	if (!_nuPoints) return;
	if (_previousNuPoints == _nuPoints && !_repeatMode) return;
	const float vStep = 1.f / static_cast<float>(_nuPoints);
	for (unsigned int p = 0; p < _nuPoints; ++p)
	{
		const float v = _repeatMode ? (static_cast<float>(p) + _repeatTime) * _repeatSpeed : static_cast<float>(p) * vStep;
		_vertices[p * 2].texCoord = Tex2F(0.f, v);
		_vertices[p * 2 + 1].texCoord = Tex2F(1.f, v);
	}
	_previousNuPoints = _nuPoints;
}
