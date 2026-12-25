#include "graphboard/document/Document.hpp"

#include <algorithm>
#include <limits>

namespace graphboard {

Document::Document(std::string title) : title_(std::move(title)) {}

void Document::setTitle(std::string title) {
    if (title_ != title) {
        title_ = std::move(title);
        dirty_ = true;
    }
}

EntityId Document::addNode(Node node) {
    if (node.id == kInvalidId) {
        node.id = nextId();
    } else {
        ensureNextIdAbove(node.id);
    }
    const EntityId id = node.id;
    nodes_[id] = std::move(node);
    dirty_ = true;
    closed_ = false;
    return id;
}

bool Document::restoreNode(const Node& node) {
    if (node.id == kInvalidId) return false;
    ensureNextIdAbove(node.id);
    nodes_[node.id] = node;
    dirty_ = true;
    closed_ = false;
    return true;
}

Result<void> Document::removeNode(EntityId id) {
    auto it = nodes_.find(id);
    if (it == nodes_.end()) {
        return Result<void>::err("Node not found: " + std::to_string(id));
    }

    // Detach from parent group if any
    if (it->second.parentGroup != kInvalidId) {
        if (auto* grp = findNode(it->second.parentGroup)) {
            auto& ch = grp->children;
            ch.erase(std::remove(ch.begin(), ch.end(), id), ch.end());
        }
    }

    // If removing a group, clear parentGroup on children
    for (EntityId childId : it->second.children) {
        if (auto* child = findNode(childId)) {
            if (child->parentGroup == id) child->parentGroup = kInvalidId;
        }
    }

    nodes_.erase(it);

    // Remove incident edges
    for (auto eit = edges_.begin(); eit != edges_.end();) {
        if (eit->second.source == id || eit->second.target == id) {
            eit = edges_.erase(eit);
        } else {
            ++eit;
        }
    }

    dirty_ = true;
    return Result<void>::ok();
}

Node* Document::findNode(EntityId id) {
    auto it = nodes_.find(id);
    return it != nodes_.end() ? &it->second : nullptr;
}

const Node* Document::findNode(EntityId id) const {
    auto it = nodes_.find(id);
    return it != nodes_.end() ? &it->second : nullptr;
}

std::vector<Node*> Document::allNodes() {
    std::vector<Node*> out;
    out.reserve(nodes_.size());
    for (auto& [id, node] : nodes_) out.push_back(&node);
    std::sort(out.begin(), out.end(), [](const Node* a, const Node* b) {
        if (a->zIndex != b->zIndex) return a->zIndex < b->zIndex;
        return a->id < b->id;
    });
    return out;
}

std::vector<const Node*> Document::allNodes() const {
    std::vector<const Node*> out;
    out.reserve(nodes_.size());
    for (const auto& [id, node] : nodes_) out.push_back(&node);
    std::sort(out.begin(), out.end(), [](const Node* a, const Node* b) {
        if (a->zIndex != b->zIndex) return a->zIndex < b->zIndex;
        return a->id < b->id;
    });
    return out;
}

EntityId Document::insertText(const std::string& text, Vec2 pos, const std::string& title) {
    Node n;
    n.kind = NodeKind::Text;
    n.title = title.empty() ? "Text" : title;
    n.content = text;
    n.position = pos;
    n.size = {180.0, 64.0};
    n.color = "#0F172A";
    n.zIndex = 1;
    return addNode(std::move(n));
}

EntityId Document::insertNote(const std::string& title, const std::string& body,
                              Vec2 pos, const std::vector<std::string>& tags) {
    Node n;
    n.kind = NodeKind::Note;
    n.title = title;
    n.content = body;
    n.tags = tags;
    n.position = pos;
    n.size = {240.0, 140.0};
    n.color = "#FEF08A";
    n.zIndex = 2;
    return addNode(std::move(n));
}

EntityId Document::insertLink(const std::string& title, const std::string& url,
                              Vec2 pos, const std::string& description) {
    Node n;
    n.kind = NodeKind::Link;
    n.title = title.empty() ? url : title;
    n.url = url;
    n.content = description;
    n.position = pos;
    n.size = {220.0, 84.0};
    n.color = "#0284C7";
    n.zIndex = 2;
    return addNode(std::move(n));
}

EntityId Document::insertGroup(const std::string& title, const std::vector<EntityId>& memberIds,
                               Vec2 pos, Vec2 size) {
    Node g;
    g.kind = NodeKind::Group;
    g.title = title;
    g.position = pos;
    g.size = size;
    g.color = "#E2E8F0";
    g.zIndex = -10; // Groups render behind member nodes
    const EntityId groupId = addNode(std::move(g));

    for (EntityId memberId : memberIds) {
        addNodeToGroup(memberId, groupId);
    }
    if (!memberIds.empty()) {
        fitGroupBounds(groupId);
    }
    return groupId;
}

EntityId Document::insertEntity(const std::string& name, const std::string& entityType,
                                Vec2 pos, const std::string& description) {
    Node n;
    n.kind = NodeKind::Entity;
    n.title = name;
    n.entityType = entityType;
    n.content = description;
    n.position = pos;
    n.size = {170.0, 72.0};
    n.color = "#4F46E5";
    n.zIndex = 3;
    return addNode(std::move(n));
}

EntityId Document::addEdge(Edge edge) {
    if (edge.id == kInvalidId) {
        edge.id = nextId();
    } else {
        ensureNextIdAbove(edge.id);
    }
    const EntityId id = edge.id;
    edges_[id] = std::move(edge);
    dirty_ = true;
    closed_ = false;
    return id;
}

bool Document::restoreEdge(const Edge& edge) {
    if (edge.id == kInvalidId) return false;
    ensureNextIdAbove(edge.id);
    edges_[edge.id] = edge;
    dirty_ = true;
    closed_ = false;
    return true;
}

Result<void> Document::removeEdge(EntityId id) {
    auto it = edges_.find(id);
    if (it == edges_.end()) {
        return Result<void>::err("Edge not found: " + std::to_string(id));
    }
    edges_.erase(it);
    dirty_ = true;
    return Result<void>::ok();
}

Edge* Document::findEdge(EntityId id) {
    auto it = edges_.find(id);
    return it != edges_.end() ? &it->second : nullptr;
}

const Edge* Document::findEdge(EntityId id) const {
    auto it = edges_.find(id);
    return it != edges_.end() ? &it->second : nullptr;
}

std::vector<Edge*> Document::allEdges() {
    std::vector<Edge*> out;
    out.reserve(edges_.size());
    for (auto& [id, edge] : edges_) out.push_back(&edge);
    std::sort(out.begin(), out.end(), [](const Edge* a, const Edge* b) { return a->id < b->id; });
    return out;
}

std::vector<const Edge*> Document::allEdges() const {
    std::vector<const Edge*> out;
    out.reserve(edges_.size());
    for (const auto& [id, edge] : edges_) out.push_back(&edge);
    std::sort(out.begin(), out.end(), [](const Edge* a, const Edge* b) { return a->id < b->id; });
    return out;
}

Result<void> Document::addNodeToGroup(EntityId nodeId, EntityId groupId) {
    if (nodeId == groupId) return Result<void>::err("Cannot add group to itself");
    Node* node = findNode(nodeId);
    Node* group = findNode(groupId);
    if (!node) return Result<void>::err("Node not found");
    if (!group || group->kind != NodeKind::Group) return Result<void>::err("Target is not a group");

    if (node->parentGroup != kInvalidId && node->parentGroup != groupId) {
        removeNodeFromGroup(nodeId, node->parentGroup);
    }

    auto& ch = group->children;
    if (std::find(ch.begin(), ch.end(), nodeId) == ch.end()) {
        ch.push_back(nodeId);
    }
    node->parentGroup = groupId;
    dirty_ = true;
    return Result<void>::ok();
}

Result<void> Document::removeNodeFromGroup(EntityId nodeId, EntityId groupId) {
    Node* node = findNode(nodeId);
    Node* group = findNode(groupId);
    if (!node || !group) return Result<void>::err("Node or group not found");
    auto& ch = group->children;
    ch.erase(std::remove(ch.begin(), ch.end(), nodeId), ch.end());
    if (node->parentGroup == groupId) node->parentGroup = kInvalidId;
    dirty_ = true;
    return Result<void>::ok();
}

void Document::fitGroupBounds(EntityId groupId, double padding) {
    Node* group = findNode(groupId);
    if (!group || group->kind != NodeKind::Group || group->children.empty()) return;

    double minX = std::numeric_limits<double>::max();
    double minY = std::numeric_limits<double>::max();
    double maxX = std::numeric_limits<double>::lowest();
    double maxY = std::numeric_limits<double>::lowest();
    bool any = false;

    for (EntityId childId : group->children) {
        if (const Node* c = findNode(childId)) {
            minX = std::min(minX, c->position.x);
            minY = std::min(minY, c->position.y);
            maxX = std::max(maxX, c->position.x + c->size.x);
            maxY = std::max(maxY, c->position.y + c->size.y);
            any = true;
        }
    }
    if (any) {
        group->position = {minX - padding, minY - padding - 20.0};
        group->size = {(maxX - minX) + padding * 2.0, (maxY - minY) + padding * 2.0 + 20.0};
        dirty_ = true;
    }
}

void Document::clear() {
    nodes_.clear();
    edges_.clear();
    nextId_ = 1;
    dirty_ = true;
}

} // namespace graphboard
