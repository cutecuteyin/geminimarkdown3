#pragma once

#include <cstddef>

#include "graphboard/document/Document.hpp"

namespace graphboard {

struct ForceLayoutConfig {
    double width{1200.0};
    double height{800.0};
    int iterations{120};
    double idealEdgeLength{180.0};
    double repulsionStrength{22000.0};
    double attractionStrength{0.06};
    double gravity{0.02};
    double damping{0.85};
    double maxDisplacement{60.0};
    double minTemperature{0.5};
};

// Fruchterman-Reingold force-directed layout engine.
// Group containers are auto-fitted after member nodes settle.
class ForceLayout {
public:
    explicit ForceLayout(ForceLayoutConfig config = {}) : config_(config) {}

    const ForceLayoutConfig& config() const noexcept { return config_; }
    void setConfig(const ForceLayoutConfig& cfg) noexcept { config_ = cfg; }

    // Runs layout simulation; respects node.pinned and node.locked.
    // Returns number of iterations actually executed.
    int run(Document& doc, int overrideIterations = -1) const;

    // Executes one simulation step with explicit temperature.
    double step(Document& doc, double temperature) const;

private:
    ForceLayoutConfig config_;
};

} // namespace graphboard
