#ifndef JL2922_HPS_STRING_INPUT_BUFFER_H
#define JL2922_HPS_STRING_INPUT_BUFFER_H

#include <stdexcept>
#include <string>
#include "../serializer.h"

namespace hps {

class StringInputBuffer {
 public:
  StringInputBuffer(const std::string& str) : str(&str) { pos = 0; }

  // OpenDash: bounds-checked - a truncated / damaged save throws instead of reading past the end (UB)
  void read(char* content, size_t length) {
	if (length > str->size() || pos > str->size() - length) throw std::runtime_error("hps: read past end of input");
	str->copy(content, length, pos);
	pos += length;
  }

  char read_char() {
	if (pos >= str->size()) throw std::runtime_error("hps: read past end of input");
	const char ch = (*str)[pos];
	pos++;
	return ch;
  }

  template <class T>
  StringInputBuffer& operator>>(T& t) {
	Serializer<T, StringInputBuffer>::parse(t, *this);
	return *this;
  }

 private:
  const std::string* const str;

  size_t pos;
};

}  // namespace hps
#endif
