#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "graphboard/core/Types.hpp"
#include "graphboard/document/Command.hpp"
#include "graphboard/document/Document.hpp"
#include "graphboard/graph/ForceLayout.hpp"
#include "graphboard/whiteboard/Whiteboard.hpp"

namespace graphboard {

struct ToolContext {
    Document& doc;
    Whiteboard& whiteboard;
    UndoRedoStack& history;
    ForceLayout& forceLayout;
};

struct ToolRequest {
    std::string title;
    std::string content;
    std::string url;
    std::string entityType;
    std::string relation{"related_to"};
    std::vector<std::string> tags;
    std::vector<EntityId> targetIds;
    EntityId sourceId{kInvalidId};
    EntityId targetId{kInvalidId};
    Vec2 position{0.0, 0.0};
    Vec2 delta{0.0, 0.0};
    int iterations{120};
};

class ITool {
public:
    virtual ~ITool() = default;
    virtual std::string id() const = 0;
    virtual std::string displayName() const = 0;
    virtual Result<EntityId> invoke(ToolContext& ctx, const ToolRequest& req) = 0;
};

class SelectTool : public ITool {
public:
    std::string id() const override { return "select"; }
    std::string displayName() const override { return "Select / Move"; }
    Result<EntityId> invoke(ToolContext& ctx, const ToolRequest& req) override;
};

class InsertTextTool : public ITool {
public:
    std::string id() const override { return "insert_text"; }
    std::string displayName() const override { return "Insert Text"; }
    Result<EntityId> invoke(ToolContext& ctx, const ToolRequest& req) override;
};

class InsertNoteTool : public ITool {
public:
    std::string id() const override { return "insert_note"; }
    std::string displayName() const override { return "Insert Note"; }
    Result<EntityId> invoke(ToolContext& ctx, const ToolRequest& req) override;
};

class InsertLinkTool : public ITool {
public:
    std::string id() const override { return "insert_link"; }
    std::string displayName() const override { return "Insert Link"; }
    Result<EntityId> invoke(ToolContext& ctx, const ToolRequest& req) override;
};

class InsertGroupTool : public ITool {
public:
    std::string id() const override { return "insert_group"; }
    std::string displayName() const override { return "Insert Group"; }
    Result<EntityId> invoke(ToolContext& ctx, const ToolRequest& req) override;
};

class InsertEntityTool : public ITool {
public:
    std::string id() const override { return "insert_entity"; }
    std::string displayName() const override { return "Insert Knowledge Entity"; }
    Result<EntityId> invoke(ToolContext& ctx, const ToolRequest& req) override;
};

class ConnectEdgeTool : public ITool {
public:
    std::string id() const override { return "connect_edge"; }
    std::string displayName() const override { return "Connect Relation Edge"; }
    Result<EntityId> invoke(ToolContext& ctx, const ToolRequest& req) override;
};

class ForceLayoutTool : public ITool {
public:
    std::string id() const override { return "force_layout"; }
    std::string displayName() const override { return "Run Force-Directed Layout"; }
    Result<EntityId> invoke(ToolContext& ctx, const ToolRequest& req) override;
};

class ToolManager {
public:
    ToolManager();

    void registerTool(std::unique_ptr<ITool> tool);
    Result<void> setActiveTool(const std::string& toolId);
    const std::string& activeToolId() const noexcept { return activeToolId_; }
    ITool* getTool(const std::string& toolId);
    std::vector<std::string> listTools() const;

    Result<EntityId> invoke(const std::string& toolId, ToolContext& ctx, const ToolRequest& req);
    Result<EntityId> invokeActive(ToolContext& ctx, const ToolRequest& req);

private:
    std::unordered_map<std::string, std::unique_ptr<ITool>> tools_;
    std::string activeToolId_{"select"};
};

} // namespace graphboard
