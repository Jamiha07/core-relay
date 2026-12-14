#pragma once
// Bridge between the raylib interface (main.cpp) and the simulation in core_logic.
// main.cpp only talks to this class. Robots are plain ints: 0 Engineer, 1 Scout, 2 Runner.

#include "relay_support.hpp"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace relay {

enum class Outcome { InProgress, Delivered, Failed };

// Read-only picture of the simulation, rebuilt by Game after every change.
struct Snapshot {
    Level level;
    std::array<Cell, 3> robot;
    Cell cart;
    bool cartFrozen = false;
    bool gateOpen = false;
    bool carryingCore = false;
    int tick = 0;
    Outcome outcome = Outcome::InProgress;
    Plans plans;                                   // editable command lists
    std::array<std::string, 3> nextCommand;        // front of each queue
    std::array<std::optional<Cell>, 3> blocked;    // destination blocked on the last tick
    std::vector<std::string> events;               // newest last
    bool hasSolution = false;                      // a known winning plan can be loaded
};

class Game {
public:
    Game();
    ~Game();

    void loadFixed();
    bool generate(unsigned seed);                  // false = fixed map loaded instead
    std::string generationMessage() const { return genMessage_; }

    bool addDestination(int who, Cell target);
    void addWait(int who);
    void clearPlan(int who);
    bool loadSolution();                           // fills the plans with the known winning plan

    void beginRun();
    void step();
    void reset();

    const Snapshot& snapshot() const { return snap_; }

private:
    struct Impl;
    void refresh();
    std::unique_ptr<Impl> impl_;
    Snapshot snap_;
    std::string genMessage_;
};

} // namespace relay
