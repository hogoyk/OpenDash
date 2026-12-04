#version 310 es
precision highp float;
precision highp int;
// GD 2.2081 ShaderLayer uber fragment shader (GeometryDash.exe @0x604740), logic untouched: uniforms in one std140
// block (bool uniforms as float, tested != 0.0), CC_Texture0 -> u_tex0.

layout(location = COLOR0) in vec4 v_color;
layout(location = TEXCOORD0) in vec2 v_texCoord;
layout(set = 1, binding = 0) uniform sampler2D u_tex0;
layout(location = SV_Target0) out vec4 FragColor;

layout(std140, set = 0, binding = 1) uniform fs_ub {
    vec2 _textureScale;
    vec2 _textureScaleInv;
    float _screenAspect;
    float _screenAspectInv;
    float _shockWaveTime;
    float _shockWaveTime1;
    float _shockWaveTime2;
    float _shockWaveTime3;
    float _shockWaveTime4;
    float _shockWaveStrength;
    float _shockWaveWaves;
    vec2 _shockWaveCenter;
    float _shockWaveInvert;
    float _shockWaveMinSize;
    float _shockWaveMaxSize;
    float _shockWaveMaxDistVal;
    float _shockLineTime;
    float _shockLineTime1;
    float _shockLineTime2;
    float _shockLineTime3;
    float _shockLineTime4;
    float _shockLineAxis;
    float _shockLineDirection;
    float _shockLineDual;
    float _shockLineWaves;
    vec2 _shockLineStrength;
    float _shockLineCenter;
    float _shockLineMaxDistVal;
    float _glitchBot;
    float _glitchTop;
    float _glitchXOffset;
    vec2 _glitchColOffset;
    float _glitchRnd;
    float _chromaticXOff;
    float _chromaticYOff;
    vec2 _lensCircleOrigin;
    float _lensCircleStart;
    float _lensCircleEnd;
    float _lensCircleStrength;
    vec3 _lensCircleTint;
    float _lensCircleAdditive;
    vec2 _bulgeOrigin;
    float _bulgeValue;
    float _bulgeValue2;
    float _bulgeRadius;
    vec2 _pinchCenterPos;
    vec2 _pinchValue;
    vec2 _pinchCalc1;
    float _pinchRadius;
    float _blurUseRef;
    vec3 _blurRefColor;
    float _blurIntensity;
    float _blurFade;
    float _blurOnlyEmpty;
    vec2 _radialBlurCenter;
    float _radialBlurValue;
    vec2 _motionBlurValue;
    float _motionBlurMult;
    float _motionBlurDual;
    float _cGTime;
    float _cGRGBOffset;
    float _cGYOffset;
    float _cGStrength;
    float _cGHeight;
    float _cGLineStrength;
    float _cGLineThick;
    float _sepiaValue;
    vec4 _invertColorValue;
    float _grayscaleValue;
    vec3 _grayscaleTint;
    float _grayscaleUseLum;
    float _hueShiftCosA;
    float _hueShiftSinA;
    vec3 _colorChangeC;
    vec3 _colorChangeB;
    float _rowmod;
    float _colmod;
    float _rowmodCalc;
    float _colmodCalc;
    float _splitXStart;
    float _splitXRange;
    float _splitXRangeMult;
    float _splitYStart;
    float _splitYRange;
    float _splitYRangeMult;
    float _odFlipY;   // OpenDash: 1 when the render texture's v runs top-down (Vulkan) - GD's effects work bottom-up
};

// COMMON

// SHOCKWAVE

// SHOCKLINE

// GLITCH

// CHROMATIC

// LENSCIRCLE

// BULGE

// PINCH

// BLUR COMMON

// RADIALBLUR

#define radialBlurSamples 10
#define radialBlurSamplesInv 0.1

// MOTIONBLUR

#define mbSamples 9.0
#define mbSamplesLoop 9.0
const float mbSamplesInv = 1.0/mbSamples;

#define mbSamplesDual 9.0
#define mbSamplesLoopDual 5.0
const float mbSamplesDualInv = 1.0/mbSamplesDual;

// CHROMATICGLITCH

// SEPIA
const mat4 sepiaMat = mat4(0.393, 0.769, 0.189, 0.0, 0.349, 0.686, 0.168, 0.0, 0.272, 0.534, 0.131, 0.0, 0,0,0,0);

// INVERT

// GRAYSCALE

// HUESHIFT

// COLORCHANGE

const vec3 _hueShiftK = vec3(0.57735, 0.57735, 0.57735);

// SPLITSCREEN



// FUNCTIONS

// return 1 if v inside 1d range
float insideRange(float v, float bottom, float top) {
   return step(bottom, v) - step(top, v);
}

// GD's texture space (v = 0 at the BOTTOM of the screen, GL render texture) <-> this backend's; an involution.
vec2 gdTc(vec2 t) {
    // flip about the WHOLE texture: the content is drawn at the canvas origin, i.e. the last rows of a top-down
    // target - with Pixelate (textureScale < 1) it fills only v in [1 - textureScale, 1]
    return _odFlipY != 0.0 ? vec2(t.x, 1.0 - t.y) : t;
}
vec4 samp(vec2 p) {
    return texture(u_tex0, gdTc(p));
}

float rand(vec2 n) {
    return fract(sin(dot(n, vec2(12.9898, 4.1414))) * 437.5854);
}
    
float noise(vec2 n) {
    const vec2 d = vec2(0.0, 1.0);
    vec2 b = floor(n), f = smoothstep(vec2(0.0), vec2(1.0), fract(n));
    return mix(mix(rand(b), rand(b + d.yx), f.x), mix(rand(b + d.xy), rand(b + d.yy), f.x), f.y);
}

// MAIN
void main() 
{ 
	vec2 tcGD = gdTc(v_texCoord);
	vec2 targetVec = tcGD;

	// SHOCKWAVE
	if (_shockWaveTime > 0.0) {
        vec2 p = (targetVec*_textureScaleInv - _shockWaveCenter) * vec2(1.0, _screenAspect);

		float dis = max(length(p), 0.0001);

		float k = _shockWaveMaxDistVal != 0.0 ? clamp(1.0 - dis * _shockWaveMaxDistVal, 0.0, 1.0) : 1.0;
		if ((_shockWaveInvert != 0.0)) dis = _shockWaveMaxSize - max(dis, _shockWaveMinSize);

		k *= clamp(smoothstep(_shockWaveTime1, _shockWaveTime2, dis) - smoothstep(_shockWaveTime3, _shockWaveTime4, dis), 0.0, 1.0);

		// Ripples equation multiplied with ring circles so that it will be shockwave
		targetVec += k * ((p/dis) * sin(dis * _shockWaveWaves - _shockWaveTime) * _shockWaveStrength) * vec2(1.0, _screenAspectInv);
	}

	// SHOCKLINE
	if (_shockLineTime != 0.0) {
		float dis = (_shockLineAxis != 0.0) ? ((targetVec.y * _textureScaleInv.y - _shockLineCenter) * _screenAspect) : (targetVec.x * _textureScaleInv.x - _shockLineCenter);
        
		float k = _shockLineMaxDistVal == 0.0 ? 1.0 : (clamp(1.0 + (dis < 0.0 ? 1.0 : -1.0) * dis * _shockLineMaxDistVal, 0.0, 1.0));

		if ((_shockLineDual != 0.0)) dis = abs(dis);
		if ((_shockLineDirection != 0.0)) dis = 1.0-dis;

        k *= clamp(smoothstep(_shockLineTime1, _shockLineTime2, dis) - smoothstep(_shockLineTime3, _shockLineTime4, dis), 0.0, 1.0);
		targetVec += k * sin(dis*_shockLineWaves-_shockLineTime) * _shockLineStrength * vec2(1.0, _screenAspectInv);
	}


	// BULGE
	if (_bulgeValue > 0.0) {
         vec2 d = (targetVec*_textureScaleInv - _bulgeOrigin) * vec2(1.0, _screenAspect);

		float di = length(d);

		if (di < _bulgeRadius) {
			float fadeValue = pow(di / _bulgeRadius, 3.0);
			vec2 bulgedVec = (_bulgeOrigin * vec2(1.0, _screenAspect) + normalize(d) * tan(sqrt(dot(d, d)) * _bulgeValue) * _bulgeValue2) * _textureScale * vec2(1.0, _screenAspectInv);
			targetVec = targetVec * fadeValue + bulgedVec * (1.0 - fadeValue);
		}
	}

	// PINCH
	// Original function
	if (_pinchValue.x != 0.0 || _pinchValue.y != 0.0) {
         vec2 d = (targetVec*_textureScaleInv - _pinchCenterPos) * vec2(1.0, _screenAspect);

		float di = length(d);
		if (di < _pinchRadius) {
			float fadeValue = pow(di / _pinchRadius, 2.0);
			vec2 pinchedVec = (_pinchCenterPos * vec2(1.0, _screenAspect) + normalize(d) * atan(sqrt(dot(d, d)) * -_pinchValue * 20.0) * _pinchCalc1) * _textureScale * vec2(1.0, _screenAspectInv);
			targetVec = targetVec * fadeValue + pinchedVec * (1.0 - fadeValue);
		}
	}

	// GLITCH
	if (_glitchTop > 0.0) {
		// Random offset slices horizontally
		targetVec.x += _glitchXOffset * insideRange(targetVec.y, _glitchBot, _glitchTop);
	}

	// SPLITSCREEN
	if (_colmod != 1.0 || _rowmod != 1.0) {
		float normalizedX = (targetVec.x - _splitXStart) * _splitXRangeMult;
		normalizedX = (normalizedX < 0.5*_textureScale.x) ? normalizedX * _colmod : (normalizedX * _colmod) + _colmodCalc;
		targetVec.x = _splitXStart + fract(normalizedX) * _splitXRange;

		float normalizedY = (targetVec.y - _splitYStart) * _splitYRangeMult;
		normalizedY = (normalizedY < 0.5*_textureScale.y) ? normalizedY * _rowmod : (normalizedY * _rowmod) + _rowmodCalc;
		targetVec.y = _splitYStart + fract(normalizedY) * _splitYRange;
	}

	// --------------------- --------------------- ---------------------
	// --------------------- --------------------- ---------------------

	// APPLY THE COLOR
	FragColor = samp(targetVec);

	// --------------------- --------------------- ---------------------
	// --------------------- --------------------- ---------------------

	// CHROMATICGLITCH
	if (_cGRGBOffset != 0.0) {
		float cVal = (tcGD.y+_cGYOffset)*50.0*_cGHeight;
		targetVec.x += (noise(vec2(_cGTime,cVal))-noise(vec2(0,cVal)))*_cGStrength;
		vec4 r = samp(vec2(targetVec.x - _cGRGBOffset, targetVec.y));
		vec4 g = samp(vec2(targetVec.x, targetVec.y));
		vec4 b = samp(vec2(targetVec.x + _cGRGBOffset, targetVec.y));

		vec3 color = vec3(r.r, g.g, b.b);

		if (_cGLineThick > 0.0) {
			color -= smoothstep(_cGLineThick - 0.01, _cGLineThick + 0.01, sin((tcGD.y+_cGYOffset)*300.0*_cGHeight))*_cGLineStrength;
		}
	
		FragColor = vec4(color, (r.a+g.a+b.a)*0.3333);
	}

	// GLITCH
	if (_glitchTop > 0.0) {
		// Offset one channel
		if (_glitchRnd < 0.33) {
			vec4 col2 = samp(targetVec + _glitchColOffset);
			FragColor.r = col2.r;
			FragColor.a = max(FragColor.a, col2.a);
		}
		else if (_glitchRnd < 0.66) {
			vec4 col2 = samp(targetVec + _glitchColOffset);
			FragColor.g = col2.g;
			FragColor.a = max(FragColor.a, col2.a);
		}
		else {
			vec4 col2 = samp(targetVec + _glitchColOffset);
			FragColor.b = col2.b;
			FragColor.a = max(FragColor.a, col2.a);
		}
	}

	// CHROMATIC
	if (_chromaticXOff != 0.0 || _chromaticYOff != 0.0) {
		vec4 r = samp(targetVec + vec2(_chromaticXOff, _chromaticYOff));
		vec4 b = samp(targetVec + vec2(-_chromaticXOff, -_chromaticYOff));
		FragColor = vec4(r.r, FragColor.g, b.b, max(r.a, max(FragColor.a,b.a)));
	}

	// RADIALBLUR
	if (_radialBlurValue != 0.0) {
		vec4 result = FragColor;
		if ((_blurOnlyEmpty == 0.0) || result.a < 0.1) {
			vec2 uv = targetVec;
			vec2 blurVector = (_radialBlurCenter - uv) * _radialBlurValue;
			float modVal = 1.0 + 4.5*_blurFade;
			result *= modVal;
			for (int i = 1; i < radialBlurSamples; i++) {
				modVal -= _blurFade;
				uv.xy += blurVector.xy;
    			result += samp(uv) * modVal;
			}

			result *= radialBlurSamplesInv;
		
			// Output to screen
			if ((_blurUseRef != 0.0)) {
				FragColor = vec4((result.rgb + _blurRefColor * (1.0-result.a)), result.a * _blurIntensity);
			}
			else FragColor = result;
		}
	}
	// MOTIONBLUR
	else if (_motionBlurValue.x != 0.0 || _motionBlurValue.y != 0.0) 
	{
		//vec4 result = samp(targetVec);
		vec4 result = FragColor;

		if ((_blurOnlyEmpty == 0.0) || result.a < 0.1) {
			if ((_motionBlurDual != 0.0)) {
				for (float i = 1.0; i < mbSamplesLoopDual; ++i) {
					float modVal = 1.0 - (i * _blurFade);
					vec2 offset = _motionBlurValue * (i * mbSamplesDualInv);
					result += samp(targetVec + offset) * modVal;
					result += samp(targetVec - offset) * modVal;
				}
			}
			else {
				for (float i = 1.0; i < mbSamplesLoop; ++i) {
					float modVal = 1.0 - (i * _blurFade);
					vec2 offset = _motionBlurValue * (i * mbSamplesInv);
					result += samp(targetVec + offset) * modVal;
				}
			}

			result *= _motionBlurMult; // 1/(9 - 20 * _blurFade)

			if ((_blurUseRef != 0.0)) {
				FragColor = vec4((result.rgb + _blurRefColor * (1.0-result.a)), result.a * _blurIntensity);
			}
			else FragColor = result;
		}
	}

	// GRAYSCALE
	if (_grayscaleValue > 0.0) {
		float gray = (_grayscaleUseLum == 0.0) ? (FragColor.r + FragColor.g + FragColor.b)*0.333 : dot(FragColor.rgb, vec3(0.299, 0.587, 0.114));

		FragColor.rgb = FragColor.rgb*(1.0-_grayscaleValue) + vec3(gray)*_grayscaleValue*_grayscaleTint;
	}

	// SEPIA
	if (_sepiaValue > 0.0) {
		vec4 texColor = FragColor * sepiaMat;
		FragColor.rgb = FragColor.rgb*(1.0-_sepiaValue) + texColor.rgb*_sepiaValue;
	}

	// INVERTCOLOR
	if (_invertColorValue.a > 0.0) {
		vec4 texColor = 1.0 - FragColor;
		FragColor.rgb = FragColor.rgb * (1.0 - _invertColorValue.rgb) + texColor.rgb * _invertColorValue.rgb;
	}

	// HUESHIFT
	if (_hueShiftCosA != 0.0) {
		FragColor.rgb = vec3(FragColor.rgb * _hueShiftCosA + cross(_hueShiftK, FragColor.rgb) * _hueShiftSinA + _hueShiftK * dot(_hueShiftK, FragColor.rgb) * (1.0 - _hueShiftCosA));
	}

	// COLORCHANGE
	if (_colorChangeC.r > 0.0) {
		FragColor.rgb = FragColor.rgb * _colorChangeC + _colorChangeB;
	}

	// LENSCIRCLE
	if (_lensCircleStrength > 0.0) {
        float dist = distance(tcGD * _textureScaleInv * vec2(1.0, _screenAspect), _lensCircleOrigin);
        float k = _lensCircleStart == _lensCircleEnd ? ((dist >= _lensCircleEnd ? _lensCircleStrength : 0.0)) : _lensCircleStrength * (1.0 - smoothstep(_lensCircleEnd, _lensCircleStart, dist));
		if ((_lensCircleAdditive != 0.0)) FragColor.rgb = FragColor.rgb + (_lensCircleTint * k);
		else FragColor.rgb = FragColor.rgb * (1.0 - k) + (_lensCircleTint * k);
	}
}

