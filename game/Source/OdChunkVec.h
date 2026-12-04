#pragma once
// OdChunkVec: an append-only array in fixed chunks. Elements never move, so growing never copies (GDRangeNode's slot array is large
// per sprite); indexing as a vector, references stay valid.
#include <cstddef>
#include <memory>
#include <vector>

template <class T, size_t kShift = 10>
class OdChunkVec
{
	static constexpr size_t kChunk = size_t(1) << kShift;
	static constexpr size_t kMask = kChunk - 1;
	std::vector<std::unique_ptr<T[]>> _chunks;
	size_t _size = 0;

public:
	size_t size() const { return _size; }
	bool empty() const { return _size == 0; }
	T& operator[](size_t i) { return _chunks[i >> kShift][i & kMask]; }
	const T& operator[](size_t i) const { return _chunks[i >> kShift][i & kMask]; }
	T& emplace_back()
	{
		if ((_size >> kShift) >= _chunks.size()) _chunks.emplace_back(new T[kChunk]());
		T& e = (*this)[_size++];
		e = T{};
		return e;
	}
	template <class F>
	void forEach(F&& f)
	{
		for (size_t i = 0; i < _size; i++) f((*this)[i]);
	}
};
