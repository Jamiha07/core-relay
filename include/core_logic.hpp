#pragma once

#include <cstdint>
#include <deque>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "relay_support.hpp"

namespace relay {

enum Robot { Engineer = 0, Scout = 1, Runner = 2 };

const char* robotName(int robot);
std::string cellName(Cell cell);

// Planning BFS. Occupants are ignored. Pass blocked to treat one tile as a wall.
std::optional<std::vector<Cell>> findPath(const Level& level, Cell start, Cell goal,
                                          std::optional<Cell> blocked = std::nullopt);
std::vector<Cell> reachableTiles(const Level& level, Cell start,
                                 std::optional<Cell> blocked = std::nullopt);

// Editable command lists. Each new route starts from the last planned position.
class PlanEditor {
public:
    explicit PlanEditor(const Level& level);
    bool addRoute(int robot, Cell target);
    void addWait(int robot);
    void clearPlan(int robot);
    const Plans& plans() const { return plans_; }
    Cell endpoint(int robot) const { return endpoint_[robot]; }

private:
    std::vector<Plans::Command>& listFor(int robot);

    Level level_;
    Plans plans_;
    Cell start_[3];
    Cell endpoint_[3];
};

// One run of the mission. Plans are copied into FIFO queues when the Simulation is built.
class Simulation {
public:
    Simulation(const Level& level, const Plans& plans);

    void reset();
    ReplayResult step();

    ReplayResult result() const { return result_; }
    int tick() const { return tick_; }
    Cell position(int robot) const { return pos_[robot]; }
    Cell cart() const { return cart_; }
    bool gateOpen() const;
    bool hasCore() const { return hasCore_; }
    bool cartFrozen() const { return frozen_; }
    std::size_t queueSize(int robot) const { return queues_[robot].size(); }
    const Plans::Command* nextCommand(int robot) const;
    const std::vector<std::string>& log() const { return log_; }

private:
    bool processRobot(int robot);
    std::string blockReason(int robot, Cell target) const;
    void moveCart();
    bool occupiedByRobot(Cell cell) const;
    void addEvent(const std::string& text);

    Level level_;
    Plans plans_;
    Cell pos_[3];
    Cell cart_;
    std::deque<Plans::Command> queues_[3];
    bool frozen_ = false;
    bool hasCore_ = false;
    int tick_ = 0;
    ReplayResult result_ = ReplayResult::Running;
    std::vector<std::string> log_;
};

// Task 5 maze: 7 x 7 grid, rooms at odd coordinates.
std::vector<std::string> carveMaze(std::mt19937& rng);

struct GeneratedMission {
    Level level;
    Plans plans;
    int deliveryTick = 0;
    uint32_t seed = 0;
    int attempt = 0;
};

struct GenerationResult {
    bool accepted = false;
    int attemptsUsed = 0;
    std::optional<GeneratedMission> mission;
};

GenerationResult generateMission(uint32_t seed, int maxAttempts = 100, bool forceReject = false);

} // namespace relay
