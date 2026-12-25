#include "graphboard/graph/ForceLayout.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace graphboard {

double ForceLayout::step(Document& doc, double temperature) const {
    std::vector<Node*> nodes;
    for (Node* n : doc.allNodes()) {
        if (n->kind != NodeKind::Group) {
            nodes.push_back(n);
        }
    }
    if (nodes.size() <= 1) return 0.0;

    std::unordered_map<EntityId, Vec2> disp;
    for (Node* n : nodes) disp[n->id] = {0.0, 0.0};

    // Deterministic seeding offset if two nodes overlap exactly
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        for (std::size_t j = i + 1; j < nodes.size(); ++j) {
            Node* a = nodes[i];
            Node* b = nodes[j];
            Vec2 delta = a->bounds().center() - b->bounds().center();
            double dist = delta.length();
            if (dist < 0.01) {
                delta = {static_cast<double>((i + 1) * 3 - (j % 5)),
                         static_cast<double>((j + 1) * 2 - (i % 4))};
                dist = std::max(delta.length(), 1.0);
            }
            const double rep = config_.repulsionStrength / (dist * dist);
            const Vec2 force = (delta / dist) * rep;
            disp[a->id] += force;
            disp[b->id] -= force;
        }
    }

    // Spring attraction along edges
    for (const Edge* e : doc.allEdges()) {
        Node* s = doc.findNode(e->source);
        Node* t = doc.findNode(e->target);
        if (!s || !t || s->kind == NodeKind::Group || t->kind == NodeKind::Group) continue;
        Vec2 delta = t->bounds().center() - s->bounds().center();
        double dist = std::max(delta.length(), 0.01);
        double stretch = (dist - config_.idealEdgeLength) * config_.attractionStrength * std::max(e->weight, 0.1);
        Vec2 force = (delta / dist) * stretch;
        disp[s->id] += force;
        disp[t->id] -= force;
    }

    // Mild gravity toward canvas center
    const Vec2 center{config_.width * 0.5, config_.height * 0.5};
    double maxMove = 0.0;
    for (Node* n : nodes) {
        if (n->pinned || n->locked) continue;
        Vec2 toCenter = center - n->bounds().center();
        disp[n->id] += toCenter * config_.gravity;

        Vec2 d = disp[n->id] * config_.damping;
        double len = d.length();
        double limit = std::min(config_.maxDisplacement, std::max(temperature, config_.minTemperature));
        if (len > limit && len > 0.0) {
            d = (d / len) * limit;
            len = limit;
        }
        n->position += d;
        maxMove = std::max(maxMove, len);
    }

    // Auto-fit group containers around settled children
    for (Node* n : doc.allNodes()) {
        if (n->kind == NodeKind::Group && !n->children.empty()) {
            doc.fitGroupBounds(n->id);
        }
    }
    doc.markDirty();
    return maxMove;
}

int ForceLayout::run(Document& doc, int overrideIterations) const {
    const int iters = (overrideIterations > 0) ? overrideIterations : config_.iterations;
    if (iters <= 0) return 0;

    double temp = config_.maxDisplacement;
    const double cooling = temp / static_cast<double>(iters);
    int executed = 0;

    for (int i = 0; i < iters; ++i) {
        double maxMove = step(doc, temp);
        ++executed;
        temp = std::max(config_.minTemperature, temp - cooling);
        if (maxMove < 0.05) break;
    }
    return executed;
}

} // namespace graphboard
