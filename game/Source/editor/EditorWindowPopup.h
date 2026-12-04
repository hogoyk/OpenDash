// GD 2.2091's EditorWindowPopup (0x123530, init 0x17dde0): the editor's non-modal windows
#pragma once
class EditorUI;
namespace ax { class Node; }
ax::Node* createEditorWindow(EditorUI* ui, int id);   // onPause(int) 0x1ac780
void closeEditorWindow(ax::Node* window);
void refreshEditorWindow(ax::Node* window);   // (the Grid window after a keybind changed its values)
