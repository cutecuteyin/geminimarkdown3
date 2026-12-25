#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "graphboard/core/Types.hpp"

namespace graphboard {

class Document {
public:
    explicit Document(std::string title = "Untitled");

    const std::string& title() const noexcept { return title_; }
    void setTitle(std::string title);

    const std::string& filePath() const noexcept { return filePath_; }
    void setFilePath(std::string path) { filePath_ = std::move(path); }

    bool isDirty() const noexcept { return dirty_; }
    void markDirty() noexcept { dirty_ = true; }
    void clearDirty() noexcept { dirty_ = false; }

    bool isClosed() const noexcept { return closed_; }
    void setClosed(bool closed) noexcept { closed_ = closed; }

    std::uint64_t nextId() noexcept { return nextId_++; }
    void ensureNextIdAbove(EntityId id) noexcept {
        if (id >= nextId_) nextId_ = id + 1;
    }

    // Node operations
    EntityId addNode(Node node);
    bool restoreNode(const Node& node);
    Result<void> removeNode(EntityId id);
    Node* findNode(EntityId id);
    const Node* findNode(EntityId id) const;
    std::vector<Node*> allNodes();
    std::vector<const Node*> allNodes() const;
    std::size_t nodeCount() const noexcept { return nodes_.size(); }

    // Convenience insertion helpers (used by ToolModules)
    EntityId insertText(const std::string& text, Vec2 pos, const std::string& title = "");
    EntityId insertNote(const std::string& title, const std::string& body,
                        Vec2 pos, const std::vector<std::string>& tags = {});
    EntityId insertLink(const std::string& title, const std::string& url,
                        Vec2 pos, const std::string& description = "");
    EntityId insertGroup(const std::string& title, const std::vector<EntityId>& memberIds,
                         Vec2 pos = {0.0, 0.0}, Vec2 size = {320.0, 220.0});
    EntityId insertEntity(const std::string& name, const std::string& entityType,
                          Vec2 pos, const std::string& description = "");

    // Edge operations
    EntityId addEdge(Edge edge);
    bool restoreEdge(const Edge& edge);
    Result<void> removeEdge(EntityId id);
    Edge* findEdge(EntityId id);
    const Edge* findEdge(EntityId id) const;
    std::vector<Edge*> allEdges();
    std::vector<const Edge*> allEdges() const;
    std::size_t edgeCount() const noexcept { return edges_.size(); }

    // Grouping helper
    Result<void> addNodeToGroup(EntityId nodeId, EntityId groupId);
    Result<void> removeNodeFromGroup(EntityId nodeId, EntityId groupId);
    void fitGroupBounds(EntityId groupId, double padding = 24.0);

    // Clear all contents
    void clear();

private:
    std::string title_;
    std::string filePath_;
    std::uint64_t nextId_{1};
    bool dirty_{false};
    bool closed_{false};

    std::unordered_map<EntityId, Node> nodes_;
    std::unordered_map<EntityId, Edge> edges_;
};

} // namespace graphboard
