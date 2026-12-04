#pragma once

// GD 2.2091 DeathMarkerLayer (Android dml.c): local markers (stride 3: x, y, count) as tinted X's with count bubbles;
// global ones (stride 9 server records) as red markers with % / skull / wall / stars badges.

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "axmol/scene/Node.h"
#include "axmol/base/Types.h"
#include "axmol/math/Math.h"

class DeathMarkerLayer : public ax::Node
{
  public:
	// DeathMarkerLayer::DMCell (0x50 bytes)
	struct DMCell
	{
		ax::Vec2 pos;            // +0x00 (cell * 10 + 5)
		int cx = 0, cy = 0;      // +0x08 / +0x0c the cell
		int count = 0;           // +0x10
		int a = 0, b = 0, c = 0; // +0x14 / +0x18 / +0x1c (global records: the two badge percentages and a third value)
		int labelCount = 0;      // +0x20 the cluster's summed count (local)
		float labelY = 0.f;      // +0x24
		float labelX = 0.f;      // +0x28
		float scale = 1.f;       // +0x2c
		int priority = 0;        // +0x30 (4 the death cell, 3 the selected label, 2 labelled, 1 near the death, 0)
		int stars = 0;           // +0x34 (0..5)
		int skull = 0;           // +0x38 (0 / 1 glow / 2 glow + fire)
		int wall = 0;            // +0x3c
		ax::Node* marker = nullptr;   // +0x40 (retained)
		ax::Node* label = nullptr;    // +0x48 (retained)
	};

	// DeathMarkerLayer::create (0xca5260) / init (0xca376c): (cells, colour, global, animate, visible rect, death cell x/y (INT_MIN = none),
	// three timing floats, sound action, record stride, label container (null = this, z 2), coloured icons, flipped)
	static DeathMarkerLayer* create(const std::vector<int>& cells, ax::Color32 color, bool global, bool animate,
									const ax::Rect& rect, int deathX, int deathY, float durMin, float durMax, float window,
									int sound, int stride, ax::Node* container, bool coloredIcons, bool flipped);
	~DeathMarkerLayer() override;

	void updateVisibility(const ax::Rect& rect);   // 0xca19b4
	void setFlipped(bool flipped);                 // 0xc9feb4
	void setLabelsVisible(bool visible);           // 0xc9fe8c
	void queueDeathLabelSound(int action);         // 0xc9fe14
	static float timescale();                      // 0xc9e950: gv 0211 / 100, else 1

	float duration() const { return _duration; }   // +0x1b0
	int selected() const { return _selected; }     // +0x1b8
	const DMCell* selectedCell() const { return _selected >= 0 ? &_cells[_selected] : nullptr; }

  private:
	bool init(const std::vector<int>& cells, ax::Color32 color, bool global, bool animate, const ax::Rect& rect, int deathX,
			  int deathY, float durMin, float durMax, float window, int sound, int stride, ax::Node* container,
			  bool coloredIcons, bool flipped);
	static bool badgeWorthy(const DMCell& c);   // 0xc9e8f8
	bool labeled(const DMCell& c) const;        // 0xc9e930
	void buildCell(DMCell& c);                  // 0xc9e994
	void mountSection(uint32_t key);            // 0xca1884
	void unmountSection(uint32_t key);          // 0xca0674
	void resolveBadgeCollisions();              // 0xca13dc
	void tickDeathCountLabel();                 // 0xc9d270
	void playMarkerSound();                     // 0xc9d5e8
	void playPendingLabelSound();               // 0xc9d624

	std::vector<DMCell> _cells;                                  // +0x140
	std::unordered_map<uint32_t, std::vector<int>> _sections;    // +0x158 (240-unit sections: x << 16 | y)
	int _minSX = 0, _maxSX = -1, _minSY = 0, _maxSY = -1;        // +0x180..+0x18c the mounted range
	bool _allMounted = false;                                    // +0x190
	ax::Node* _batch = nullptr;                                  // +0x198 (GD: a CCSpriteBatchNode of the marker sheet)
	ax::Node* _container = nullptr;                              // +0x1a0 (retained)
	bool _global = false;                                        // +0x1a8
	bool _coloredIcons = true;                                   // +0x1a9
	ax::Color32 _color = ax::Color32(255, 255, 255);                     // +0x1aa
	float _duration = 0.f;                                       // +0x1b0
	float _timescale = 1.f;                                      // +0x1b4
	int _selected = -1;                                          // +0x1b8
	int _pendingSound = 0;                                       // +0x1bc
	bool _animate = false;                                       // +0x1c0
	bool _flipped = false;                                       // +0x1c1
	int _sound = 0;                                              // +0x1c4
};
