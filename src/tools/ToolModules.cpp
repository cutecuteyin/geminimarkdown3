#include "graphboard/tools/ToolModules.hpp"

#include <algorithm>

namespace graphboard {

Result<EntityId> SelectTool::invoke(ToolContext& ctx, const ToolRequest& req) {
    EntityId hit = ctx.whiteboard.hitTest(req.position);
    if (hit == kInvalidId) {
        ctx.whiteboard.clearSelection();
        return Result<EntityId>::ok(kInvalidId);
    }
    ctx.whiteboard.select(hit, false);
    if (req.delta.x != 0.0 || req.delta.y != 0.0) {
        ctx.whiteboard.moveSelectionBy(req.delta);
    }
    return Result<EntityId>::ok(hit);
}

Result<EntityId> InsertTextTool::invoke(ToolContext& ctx, const ToolRequest& req) {
    Node n;
    n.kind = NodeKind::Text;
    n.title = req.title.empty() ? "Text" : req.title;
    n.content = req.content;
    n.position = req.position;
    n.size = {180.0, 64.0};
    n.color = "#0F172A";
    n.zIndex = 1;
    auto cmd = std::make_unique<AddNodeCommand>(std::move(n));
    auto* raw = cmd.get();
    ctx.history.executeAndPush(std::move(cmd), ctx.doc);
    ctx.whiteboard.select(raw->insertedId());
    return Result<EntityId>::ok(raw->insertedId());
}

Result<EntityId> InsertNoteTool::invoke(ToolContext& ctx, const ToolRequest& req) {
    Node n;
    n.kind = NodeKind::Note;
    n.title = req.title.empty() ? "Note" : req.title;
    n.content = req.content;
    n.tags = req.tags;
    n.position = req.position;
    n.size = {240.0, 140.0};
    n.color = "#FEF08A";
    n.zIndex = 2;
    auto cmd = std::make_unique<AddNodeCommand>(std::move(n));
    auto* raw = cmd.get();
    ctx.history.executeAndPush(std::move(cmd), ctx.doc);
    ctx.whiteboard.select(raw->insertedId());
    return Result<EntityId>::ok(raw->insertedId());
}

Result<EntityId> InsertLinkTool::invoke(ToolContext& ctx, const ToolRequest& req) {
    if (req.url.empty()) {
        return Result<EntityId>::err("InsertLinkTool requires a non-empty URL");
    }
    Node n;
    n.kind = NodeKind::Link;
    n.title = req.title.empty() ? req.url : req.title;
    n.url = req.url;
    n.content = req.content;
    n.position = req.position;
    n.size = {220.0, 84.0};
    n.color = "#0284C7";
    n.zIndex = 2;
    auto cmd = std::make_unique<AddNodeCommand>(std::move(n));
    auto* raw = cmd.get();
    ctx.history.executeAndPush(std::move(cmd), ctx.doc);
    ctx.whiteboard.select(raw->insertedId());
    return Result<EntityId>::ok(raw->insertedId());
}

Result<EntityId> InsertGroupTool::invoke(ToolContext& ctx, const ToolRequest& req) {
    const EntityId groupId = ctx.doc.insertGroup(
        req.title.empty() ? "Group" : req.title,
        req.targetIds,
        req.position
    );
    ctx.whiteboard.select(groupId);
    return Result<EntityId>::ok(groupId);
}

Result<EntityId> InsertEntityTool::invoke(ToolContext& ctx, const ToolRequest& req) {
    Node n;
    n.kind = NodeKind::Entity;
    n.title = req.title.empty() ? "Entity" : req.title;
    n.entityType = req.entityType.empty() ? "Concept" : req.entityType;
    n.content = req.content;
    n.tags = req.tags;
    n.position = req.position;
    n.size = {170.0, 72.0};
    n.color = "#4F46E5";
    n.zIndex = 3;
    auto cmd = std::make_unique<AddNodeCommand>(std::move(n));
    auto* raw = cmd.get();
    ctx.history.executeAndPush(std::move(cmd), ctx.doc);
    ctx.whiteboard.select(raw->insertedId());
    return Result<EntityId>::ok(raw->insertedId());
}

Result<EntityId> ConnectEdgeTool::invoke(ToolContext& ctx, const ToolRequest& req) {
    if (!ctx.doc.findNode(req.sourceId) || !ctx.doc.findNode(req.targetId)) {
        return Result<EntityId>::err("ConnectEdgeTool requires valid sourceId and targetId");
    }
    Edge e;
    e.source = req.sourceId;
    e.target = req.targetId;
    e.relation = req.relation.empty() ? "related_to" : req.relation;
    auto cmd = std::make_unique<AddEdgeCommand>(std::move(e));
    auto* raw = cmd.get();
    ctx.history.executeAndPush(std::move(cmd), ctx.doc);
    return Result<EntityId>::ok(raw->insertedId());
}

Result<EntityId> ForceLayoutTool::invoke(ToolContext& ctx, const ToolRequest& req) {
    ctx.forceLayout.run(ctx.doc, req.iterations);
    return Result<EntityId>::ok(kInvalidId);
}

ToolManager::ToolManager() {
    registerTool(std::make_unique<SelectTool>());
    registerTool(std::make_unique<InsertTextTool>());
    registerTool(std::make_unique<InsertNoteTool>());
    registerTool(std::make_unique<InsertLinkTool>());
    registerTool(std::make_unique<InsertGroupTool>());
    registerTool(std::make_unique<InsertEntityTool>());
    registerTool(std::make_unique<ConnectEdgeTool>());
    registerTool(std::make_unique<ForceLayoutTool>());
}

void ToolManager::registerTool(std::unique_ptr<ITool> tool) {
    if (!tool) return;
    tools_[tool->id()] = std::move(tool);
}

Result<void> ToolManager::setActiveTool(const std::string& toolId) {
    if (!tools_.count(toolId)) {
        return Result<void>::err("Unknown tool: " + toolId);
    }
    activeToolId_ = toolId;
    return Result<void>::ok();
}

ITool* ToolManager::getTool(const std::string& toolId) {
    auto it = tools_.find(toolId);
    return it != tools_.end() ? it->second.get() : nullptr;
}

std::vector<std::string> ToolManager::listTools() const {
    std::vector<std::string> ids;
    ids.reserve(tools_.size());
    for (const auto& [id, _] : tools_) ids.push_back(id);
    std::sort(ids.begin(), ids.end());
    return ids;
}

Result<EntityId> ToolManager::invoke(const std::string& toolId, ToolContext& ctx,
                                     const ToolRequest& req) {
    ITool* tool = getTool(toolId);
    if (!tool) return Result<EntityId>::err("Tool not registered: " + toolId);
    return tool->invoke(ctx, req);
}

Result<EntityId> ToolManager::invokeActive(ToolContext& ctx, const ToolRequest& req) {
    return invoke(activeToolId_, ctx, req);
}

} // namespace graphboard
