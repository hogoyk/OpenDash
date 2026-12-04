#include "Slider.h"
#include "GameToolbox/getTextureString.h"

#include "axmol/2d/Sprite.h"
#include "axmol/base/PointerEvent.h"

USING_NS_AX;

// SliderThumb::create/init (:53664-53710): a CCMenuItemImage of the two thumb files, maxOffset 200.
SliderThumb* SliderThumb::create(std::function<void(SliderThumb*)> callback, std::string_view normal,
								 std::string_view selected)
{
	auto ret = new (std::nothrow) SliderThumb();
	if (ret && ret->initWithNormalImage(GameToolbox::getTextureString(std::string(normal)),
										GameToolbox::getTextureString(std::string(selected)), "",
										[ret, callback](ax::Object*) { if (callback) callback(ret); }))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// SliderThumb::getValue (:53730-53762) - 2.2091 getRawValue
float SliderThumb::getRawValue()
{
	const float p = _rotated ? getPositionY() : getPositionX();
	const float len = _maxOffset * getScale();
	return (p + len * 0.5f) / len;
}

// 2.2091 SliderThumb::getValue (Android 0x6b53c0): the sticky value within its range, else the snap-step rounding
float SliderThumb::getValue()
{
	const float raw = getRawValue();
	if (_stickyValue >= 0.f && _stickyRange > 0.f && std::fabs(raw - _stickyValue) < _stickyRange) return _stickyValue;
	if (!(_snapStep > 0.f)) return raw;
	const float v = _snapStep * std::round(raw / _snapStep);
	if (v < 0.f) return 0.f;
	return v > 1.f ? 1.f : v;
}

// SliderThumb::setValue (:53764-53822)
void SliderThumb::setValue(float value)
{
	const float len = _maxOffset * getScale();
	const float off = value * len - len * 0.5f;
	if (_rotated) setPosition(getPositionX(), off);
	else setPosition(off, getPositionY());
}

// SliderTouchLogic::create/init (:53896-53978)
SliderTouchLogic* SliderTouchLogic::create(std::function<void(SliderThumb*)> callback, std::string_view normal,
										   std::string_view selected, float scale)
{
	auto ret = new (std::nothrow) SliderTouchLogic();
	if (!ret || !ret->init())
	{
		AX_SAFE_DELETE(ret);
		return nullptr;
	}
	ret->autorelease();
	ret->_rotated = false;
	ret->_length = scale * 200.f;
	ret->setPosition(0.f, 0.f);
	ret->_thumb = SliderThumb::create(callback, normal, selected);
	ret->addChild(ret->_thumb);
	ret->_thumb->setScale(scale);
	ret->_activateThumb = false;
	return ret;
}

// SliderTouchLogic::ccTouchBegan (:54639-54693): the menu picks the thumb (selected image shown),
// then the touch's offset from the thumb is kept so the thumb does not jump under the finger.
bool SliderTouchLogic::onPointerDown(PointerEvent* event)
{
	if (!GDMenu::onPointerDown(event))
		return false;
	_activateThumb = true;
	_position = convertToNodeSpace(pointerToWorld(event)) - _thumb->getPosition();
	return true;
}

// SliderTouchLogic::ccTouchMoved (:54317-54428): CCMenu's own move handling is replaced, so the thumb
// stays selected for the whole drag.
void SliderTouchLogic::onPointerMove(PointerEvent* event)
{
	if (_state != Menu::State::TRACKING_TOUCH)
		return;
	const Vec2 p = convertToNodeSpace(pointerToWorld(event)) - _position;
	const float v = _rotated ? p.y : p.x;
	const float half = _length * 0.5f;
	const float c = v < -half ? -half : (v > half ? half : v);
	if (_rotated) _thumb->setPosition(0.f, c);
	else _thumb->setPosition(c, 0.f);
	if (_activateThumb)
		_thumb->activate();
	if (_slider)
		_slider->updateBar();
}

// SliderTouchLogic::ccTouchEnded (:54719-54738): CCMenu::ccTouchEnded unselects and activates the
// thumb one last time.
void SliderTouchLogic::onPointerUp(PointerEvent* event)
{
	_activateThumb = false;
	GDMenu::onPointerUp(event);
}

Slider* Slider::create(std::function<void(SliderThumb*)> callback, std::string_view groove, std::string_view thumb,
					   std::string_view thumbSel, float scale)
{
	auto ret = new (std::nothrow) Slider();
	if (ret && ret->init(callback, "sliderBar.png", groove, thumb, thumbSel, scale))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

Slider* Slider::create(std::function<void(SliderThumb*)> callback, float scale)
{
	auto ret = new (std::nothrow) Slider();
	if (ret && ret->init(callback, "sliderBar.png", "slidergroove.png", "sliderthumb.png", "sliderthumbsel.png", scale))
	{
		ret->autorelease();
		return ret;
	}
	AX_SAFE_DELETE(ret);
	return nullptr;
}

// Slider::init (:54027-54095): groove (scaled) under the touch logic; the bar is a REPEAT-wrapped sprite behind it (child z -1), anchored
// bottom-left at (2, 4), texture rect width tracks the value (updateBar), max width = groove width - 4, height 8.
bool Slider::init(std::function<void(SliderThumb*)> callback, std::string_view bar, std::string_view groove,
				  std::string_view thumb, std::string_view thumbSel, float scale)
{
	if (!Node::init())
		return false;

	_touchLogic = SliderTouchLogic::create(callback, thumb, thumbSel, scale);
	_groove = Sprite::create(GameToolbox::getTextureString(std::string(groove)));
	_groove->setStretchEnabled(false);
	_groove->setScale(scale);
	addChild(_groove);
	addChild(_touchLogic);

	_sliderBar = Sprite::create(GameToolbox::getTextureString(std::string(bar)));
	_sliderBar->setStretchEnabled(false);
	_height = 8.f;
	_width = _groove->getContentSize().width - 4.f;
	_sliderBar->getTexture()->setTexParameters({.minFilter = rhi::SamplerFilter::LINEAR,
												.magFilter = rhi::SamplerFilter::LINEAR,
												.sAddressMode = rhi::SamplerAddressMode::REPEAT,
												.tAddressMode = rhi::SamplerAddressMode::REPEAT});
	_groove->addChild(_sliderBar, -1);
	_sliderBar->setAnchorPoint({0.f, 0.f});
	_sliderBar->setPosition({2.f, 4.f});
	_sliderBar->setScaleY(1.f);
	_touchLogic->_slider = this;
	return true;
}

SliderThumb* Slider::getThumb() { return _touchLogic->_thumb; }

float Slider::getValue() { return getThumb()->getValue(); }

void Slider::setValue(float value)
{
	getThumb()->setValue(value);
	updateBar();
}

// Slider::updateBar (:54280-54315)
void Slider::updateBar()
{
	const float v = getThumb()->getValue();
	const float w = _width > _width * v ? _width * v : _width;
	_sliderBar->setTextureRect({0.f, 0.f, w, _height});
}

void Slider::setBarVisibility(bool visible) { _sliderBar->setVisible(visible); }

// Slider::setMaxOffset (0x84bd0): the thumb's travel (SliderThumb +312, the touch logic's length); the groove is left alone
void Slider::setMaxOffset(float offset)
{
	const float v = getValue();
	auto* thumb = getThumb();
	const float scale = thumb->getScale();
	thumb->_maxOffset = offset;
	_touchLogic->_length = offset * scale;
	setValue(v);
}

// Slider::setRotated (0x84b30): the touch logic and thumb vertical, the value kept, the groove turned -90
void Slider::setRotated(bool)
{
	auto* thumb = getThumb();
	_touchLogic->_rotated = true;
	const float value = thumb->getValue();
	thumb->_rotated = true;
	thumb->setPosition(0.f, 0.f);
	thumb->setValue(value);
	_groove->setRotation(-90.f);
}
