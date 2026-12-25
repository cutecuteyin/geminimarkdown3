#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "graphboard/core/Types.hpp"
#include "graphboard/document/Document.hpp"

namespace graphboard {

struct NeighborInfo {
    EntityId nodeId{kInvalidId};
    EntityId edgeId{kInvalidId};
    std::string relation;
    bool outgoing{true};
    double weight{1.0};
};

struct GraphStats {
    std::size_t nodeCount{0};
    std::size_t edgeCount{0};
    std::size_t groupCount{0};
    std::size_t entityCount{0};
    double averageDegree{0.0};
    EntityId highestDegreeNode{kInvalidId};
    std::size_t maxDegree{0};
    std::unordered_map<std::string, std::size_t> relationCounts;
    std::unordered_map<std::string, std::size_t> nodeKindCounts;
};

// Knowledge Graph / Relationship Graph analytics over a Document.
class KnowledgeGraph {
public:
    explicit KnowledgeGraph(const Document& doc) : doc_(doc) {}

    std::vector<NeighborInfo> neighbors(EntityId id, bool includeIncoming = true) const;
    std::vector<EntityId> findByType(const std::string& entityType) const;
    std::vector<EntityId> findByTag(const std::string& tag) const;
    std::vector<EntityId> searchByText(const std::string& keyword) const;

    // Shortest path (BFS, ignoring edge direction if undirected=true)
    std::vector<EntityId> shortestPath(EntityId from, EntityId to, bool undirected = true) const;

    // Subgraph neighborhood within k hops
    std::vector<EntityId> kHopNeighborhood(EntityId root, std::size_t maxHops) const;

    GraphStats computeStats() const;

private:
    const Document& doc_;
};

} // namespace graphboard
