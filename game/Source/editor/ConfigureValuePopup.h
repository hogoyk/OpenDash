// GD 2.2091's ConfigureValuePopup (create 0x131960, init 0x131b40)
#pragma once
#include <functional>
#include <string>

// mode 1 = integers (arrows), 0 = floats (slider). closed(tag, value) when it closes with a changed value (vtable valuePopupClosed)
void showConfigureValuePopup(const std::string& title, float value, float minValue, float maxValue, int mode, const std::string& help, int tag,
							 std::function<void(int, float)> closed);
