#include "graphboard/whiteboard/Whiteboard.hpp"

#include <algorithm>
#include <unordered_set>

namespace graphboard {

void Whiteboard::panBy(Vec2 delta) {
    viewport_.pan += delta;
}

void Whiteboard::zoomAt(Vec2 screenCenter, double factor) {
    if (factor <= 0.0) return;
    const Vec2 before = viewport_.screenToWorld(screenCenter);
    viewport_.zoom = std::clamp(viewport_.zoom * factor, 0.1, 8.0);
    const Vec2 after = viewport_.worldToScreen(before);
    viewport_.pan += (screenCenter - after);
}

void Whiteboard::resetView() {
    viewport_.pan = {0.0, 0.0};
    viewport_.zoom = 1.0;
}

void Whiteboard::select(EntityId id, bool additive) {
    if (!additive) selection_.clear();
    if (doc_.findNode(id)) selection_.insert(id);
}

void Whiteboard::deselect(EntityId id) {
    selection_.erase(id);
}

void Whiteboard::clearSelection() {
    selection_.clear();
}

bool Whiteboard::isSelected(EntityId id) const {
    return selection_.count(id) > 0;
}

EntityId Whiteboard::hitTest(Vec2 worldPos) const {
    auto nodes = doc_.allNodes(); // sorted ascending by zIndex
    for (auto it = nodes.rbegin(); it != nodes.rend(); ++it) {
        if ((*it)->bounds().contains(worldPos)) {
            return (*it)->id;
        }
    }
    return kInvalidId;
}

void Whiteboard::bringToFront(EntityId id) {
    Node* target = doc_.findNode(id);
    if (!target) return;
    int maxZ = target->zIndex;
    for (const Node* n : doc_.allNodes()) maxZ = std::max(maxZ, n->zIndex);
    target->zIndex = maxZ + 1;
    doc_.markDirty();
}

void Whiteboard::sendToBack(EntityId id) {
    Node* target = doc_.findNode(id);
    if (!target) return;
    int minZ = target->zIndex;
    for (const Node* n : doc_.allNodes()) minZ = std::min(minZ, n->zIndex);
    target->zIndex = minZ - 1;
    doc_.markDirty();
}

void Whiteboard::moveBy(const std::vector<EntityId>& ids, Vec2 delta) {
    if (ids.empty()) return;
    std::unordered_set<EntityId> toMove;
    for (EntityId id : ids) {
        Node* n = doc_.findNode(id);
        if (!n || n->locked) continue;
        toMove.insert(id);
        if (n->kind == NodeKind::Group) {
            for (EntityId childId : n->children) {
                if (Node* c = doc_.findNode(childId); c && !c->locked) {
                    toMove.insert(childId);
                }
            }
        }
    }
    if (toMove.empty()) return;

    ScopedTransaction tx("MoveNodes", doc_, history_);
    std::unordered_set<EntityId> groupsToFit;
    for (EntityId id : toMove) {
        if (Node* n = doc_.findNode(id)) {
            tx.run(std::make_unique<MoveNodeCommand>(id, n->position + delta));
            if (n->parentGroup != kInvalidId && !toMove.count(n->parentGroup)) {
                groupsToFit.insert(n->parentGroup);
            }
        }
    }
    tx.commit();
    for (EntityId gid : groupsToFit) doc_.fitGroupBounds(gid);
}

void Whiteboard::moveSelectionBy(Vec2 delta) {
    std::vector<EntityId> ids(selection_.begin(), selection_.end());
    moveBy(ids, delta);
}

void Whiteboard::setPinned(EntityId id, bool pinned) {
    if (Node* n = doc_.findNode(id)) {
        n->pinned = pinned;
        doc_.markDirty();
    }
}

void Whiteboard::setLocked(EntityId id, bool locked) {
    if (Node* n = doc_.findNode(id)) {
        n->locked = locked;
        doc_.markDirty();
    }
}

} // namespace graphboard
