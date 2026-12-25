#include "graphboard/graph/KnowledgeGraph.hpp"

#include <algorithm>
#include <queue>
#include <unordered_set>

namespace graphboard {

std::vector<NeighborInfo> KnowledgeGraph::neighbors(EntityId id, bool includeIncoming) const {
    std::vector<NeighborInfo> result;
    for (const Edge* e : doc_.allEdges()) {
        if (e->source == id) {
            result.push_back({e->target, e->id, e->relation, true, e->weight});
        } else if (includeIncoming && e->target == id) {
            result.push_back({e->source, e->id, e->relation, false, e->weight});
        }
    }
    return result;
}

std::vector<EntityId> KnowledgeGraph::findByType(const std::string& entityType) const {
    std::vector<EntityId> out;
    for (const Node* n : doc_.allNodes()) {
        if (n->entityType == entityType) out.push_back(n->id);
    }
    return out;
}

std::vector<EntityId> KnowledgeGraph::findByTag(const std::string& tag) const {
    std::vector<EntityId> out;
    for (const Node* n : doc_.allNodes()) {
        if (std::find(n->tags.begin(), n->tags.end(), tag) != n->tags.end()) {
            out.push_back(n->id);
        }
    }
    return out;
}

std::vector<EntityId> KnowledgeGraph::searchByText(const std::string& keyword) const {
    std::vector<EntityId> out;
    for (const Node* n : doc_.allNodes()) {
        if (n->title.find(keyword) != std::string::npos ||
            n->content.find(keyword) != std::string::npos ||
            n->url.find(keyword) != std::string::npos ||
            n->entityType.find(keyword) != std::string::npos) {
            out.push_back(n->id);
        }
    }
    return out;
}

std::vector<EntityId> KnowledgeGraph::shortestPath(EntityId from, EntityId to,
                                                   bool undirected) const {
    if (!doc_.findNode(from) || !doc_.findNode(to)) return {};
    if (from == to) return {from};

    std::queue<EntityId> q;
    std::unordered_map<EntityId, EntityId> parent;
    q.push(from);
    parent[from] = kInvalidId;

    bool found = false;
    while (!q.empty() && !found) {
        EntityId cur = q.front();
        q.pop();
        for (const auto& nb : neighbors(cur, undirected)) {
            if (parent.count(nb.nodeId)) continue;
            parent[nb.nodeId] = cur;
            if (nb.nodeId == to) {
                found = true;
                break;
            }
            q.push(nb.nodeId);
        }
    }
    if (!found) return {};

    std::vector<EntityId> path;
    for (EntityId cur = to; cur != kInvalidId; cur = parent[cur]) {
        path.push_back(cur);
    }
    std::reverse(path.begin(), path.end());
    return path;
}

std::vector<EntityId> KnowledgeGraph::kHopNeighborhood(EntityId root, std::size_t maxHops) const {
    if (!doc_.findNode(root)) return {};
    std::vector<EntityId> visitedOrder;
    std::unordered_set<EntityId> visited;
    std::queue<std::pair<EntityId, std::size_t>> q;
    q.push({root, 0});
    visited.insert(root);
    visitedOrder.push_back(root);

    while (!q.empty()) {
        auto [cur, depth] = q.front();
        q.pop();
        if (depth >= maxHops) continue;
        for (const auto& nb : neighbors(cur, true)) {
            if (visited.insert(nb.nodeId).second) {
                visitedOrder.push_back(nb.nodeId);
                q.push({nb.nodeId, depth + 1});
            }
        }
    }
    return visitedOrder;
}

GraphStats KnowledgeGraph::computeStats() const {
    GraphStats stats;
    const auto nodes = doc_.allNodes();
    const auto edges = doc_.allEdges();
    stats.nodeCount = nodes.size();
    stats.edgeCount = edges.size();

    std::unordered_map<EntityId, std::size_t> degree;
    for (const Node* n : nodes) {
        stats.nodeKindCounts[nodeKindToString(n->kind)]++;
        if (n->kind == NodeKind::Group) stats.groupCount++;
        if (n->kind == NodeKind::Entity) stats.entityCount++;
        degree[n->id] = 0;
    }

    for (const Edge* e : edges) {
        stats.relationCounts[e->relation]++;
        degree[e->source]++;
        degree[e->target]++;
    }

    std::size_t totalDegree = 0;
    for (const auto& [id, deg] : degree) {
        totalDegree += deg;
        if (deg > stats.maxDegree) {
            stats.maxDegree = deg;
            stats.highestDegreeNode = id;
        }
    }
    if (stats.nodeCount > 0) {
        stats.averageDegree = static_cast<double>(totalDegree) / static_cast<double>(stats.nodeCount);
    }
    return stats;
}

} // namespace graphboard
