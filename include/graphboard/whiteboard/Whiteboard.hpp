#pragma once

#include <unordered_set>
#include <vector>

#include "graphboard/core/Types.hpp"
#include "graphboard/document/Command.hpp"
#include "graphboard/document/Document.hpp"

namespace graphboard {

struct Viewport {
    Vec2 pan{0.0, 0.0};
    double zoom{1.0};

    Vec2 screenToWorld(Vec2 screen) const {
        return {(screen.x - pan.x) / zoom, (screen.y - pan.y) / zoom};
    }
    Vec2 worldToScreen(Vec2 world) const {
        return {world.x * zoom + pan.x, world.y * zoom + pan.y};
    }
};

// Whiteboard canvas controller: viewport pan/zoom, hit-test, selection,
// z-ordering, drag/move (moves group children together), undo/redo integration.
class Whiteboard {
public:
    Whiteboard(Document& doc, UndoRedoStack& history)
        : doc_(doc), history_(history) {}

    Viewport& viewport() noexcept { return viewport_; }
    const Viewport& viewport() const noexcept { return viewport_; }

    void panBy(Vec2 delta);
    void zoomAt(Vec2 screenCenter, double factor);
    void resetView();

    // Selection
    void select(EntityId id, bool additive = false);
    void deselect(EntityId id);
    void clearSelection();
    bool isSelected(EntityId id) const;
    const std::unordered_set<EntityId>& selectedIds() const noexcept { return selection_; }

    // Hit testing in world coordinates (respects z-order, skips groups if leaf exists)
    EntityId hitTest(Vec2 worldPos) const;

    // Z-order management
    void bringToFront(EntityId id);
    void sendToBack(EntityId id);

    // Move selected nodes (or a single node + its group children) via undoable transaction
    void moveBy(const std::vector<EntityId>& ids, Vec2 delta);
    void moveSelectionBy(Vec2 delta);

    // Toggle pin/lock
    void setPinned(EntityId id, bool pinned);
    void setLocked(EntityId id, bool locked);

private:
    Document& doc_;
    UndoRedoStack& history_;
    Viewport viewport_;
    std::unordered_set<EntityId> selection_;
};

} // namespace graphboard
