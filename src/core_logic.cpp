#include "core_logic.hpp"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <queue>

namespace relay {

namespace {

const int dRow[4] = {-1, 0, 1, 0}; // up, right, down, left
const int dCol[4] = {0, 1, 0, -1};

bool inBounds(const Level& level, Cell c) {
    return c.row >= 0 && c.row < (int)level.terrain.size() &&
           c.col >= 0 && c.col < (int)level.terrain[c.row].size();
}

bool walkable(const Level& level, Cell c) {
    return inBounds(level, c) && level.terrain[c.row][c.col] != '#';
}

int indexOf(const Level& level, Cell c) {
    return c.row * (int)level.terrain[0].size() + c.col;
}

Cell cellOf(const Level& level, int id) {
    int width = (int)level.terrain[0].size();
    return Cell{id / width, id % width};
}

struct Search {
    std::vector<int> dist;
    std::vector<int> parent;
};

Search bfs(const Level& level, Cell start, std::optional<Cell> blocked) {
    int total = (int)level.terrain.size() * (int)level.terrain[0].size();
    Search s{std::vector<int>(total, -1), std::vector<int>(total, -1)};
    std::queue<Cell> q;
    s.dist[indexOf(level, start)] = 0;
    q.push(start);
    while (!q.empty()) {
        Cell cur = q.front();
        q.pop();
        for (int k = 0; k < 4; ++k) {
            Cell next{cur.row + dRow[k], cur.col + dCol[k]};
            if (!walkable(level, next)) continue;
            if (blocked && next == *blocked) continue;
            int id = indexOf(level, next);
            if (s.dist[id] != -1) continue;
            s.dist[id] = s.dist[indexOf(level, cur)] + 1;
            s.parent[id] = indexOf(level, cur);
            q.push(next);
        }
    }
    return s;
}

} // namespace

const char* robotName(int robot) {
    static const char* names[3] = {"Engineer", "Scout", "Runner"};
    return names[robot];
}

std::string cellName(Cell cell) {
    return std::string(1, (char)('A' + cell.col)) + std::to_string(cell.row + 1);
}

std::optional<std::vector<Cell>> findPath(const Level& level, Cell start, Cell goal,
                                          std::optional<Cell> blocked) {
    if (!walkable(level, goal)) return std::nullopt;
    if (start == goal) return std::vector<Cell>{};
    Search s = bfs(level, start, blocked);
    int goalId = indexOf(level, goal);
    if (s.dist[goalId] == -1) return std::nullopt;
    std::vector<Cell> path;
    for (int id = goalId; id != indexOf(level, start); id = s.parent[id]) {
        path.push_back(cellOf(level, id));
    }
    std::reverse(path.begin(), path.end());
    return path;
}

std::vector<Cell> reachableTiles(const Level& level, Cell start, std::optional<Cell> blocked) {
    Search s = bfs(level, start, blocked);
    std::vector<Cell> cells;
    for (int id = 0; id < (int)s.dist.size(); ++id) {
        if (s.dist[id] != -1) cells.push_back(cellOf(level, id));
    }
    return cells;
}

PlanEditor::PlanEditor(const Level& level) : level_(level) {
    start_[Engineer] = level.engineer;
    start_[Scout] = level.scout;
    start_[Runner] = level.runner;
    for (int r = 0; r < 3; ++r) endpoint_[r] = start_[r];
}

std::vector<Plans::Command>& PlanEditor::listFor(int robot) {
    if (robot == Engineer) return plans_.engineer;
    if (robot == Scout) return plans_.scout;
    return plans_.runner;
}

bool PlanEditor::addRoute(int robot, Cell target) {
    if (!walkable(level_, target)) return false;
    auto path = findPath(level_, endpoint_[robot], target);
    if (!path) return false;
    for (Cell c : *path) listFor(robot).push_back(Plans::Command(c));
    endpoint_[robot] = target;
    return true;
}

void PlanEditor::addWait(int robot) {
    listFor(robot).push_back(std::nullopt);
}

void PlanEditor::clearPlan(int robot) {
    listFor(robot).clear();
    endpoint_[robot] = start_[robot];
}

Simulation::Simulation(const Level& level, const Plans& plans) : level_(level), plans_(plans) {
    reset();
}

void Simulation::reset() {
    pos_[Engineer] = level_.engineer;
    pos_[Scout] = level_.scout;
    pos_[Runner] = level_.runner;
    cart_ = level_.cartParking;
    frozen_ = false;
    hasCore_ = false;
    tick_ = 0;
    result_ = ReplayResult::Running;
    log_.clear();
    queues_[Engineer].assign(plans_.engineer.begin(), plans_.engineer.end());
    queues_[Scout].assign(plans_.scout.begin(), plans_.scout.end());
    queues_[Runner].assign(plans_.runner.begin(), plans_.runner.end());
}

bool Simulation::gateOpen() const {
    return pos_[Engineer] == level_.plate || pos_[Scout] == level_.plate ||
           pos_[Runner] == level_.plate;
}

const Plans::Command* Simulation::nextCommand(int robot) const {
    return queues_[robot].empty() ? nullptr : &queues_[robot].front();
}

void Simulation::addEvent(const std::string& text) {
    log_.push_back("Tick " + std::to_string(tick_) + " | " + text);
}

bool Simulation::occupiedByRobot(Cell cell) const {
    return pos_[Engineer] == cell || pos_[Scout] == cell || pos_[Runner] == cell;
}

std::string Simulation::blockReason(int robot, Cell target) const {
    Cell from = pos_[robot];
    if (std::abs(from.row - target.row) + std::abs(from.col - target.col) != 1) {
        return "not one square away";
    }
    if (!inBounds(level_, target)) return "outside the board";
    if (level_.terrain[target.row][target.col] == '#') return "wall";
    if (target == level_.gate && !gateOpen()) return "gate closed";
    for (int other = 0; other < 3; ++other) {
        if (other != robot && pos_[other] == target) {
            return std::string("occupied by ") + robotName(other);
        }
    }
    if (cart_ == target) return "occupied by cart";
    return "";
}

bool Simulation::processRobot(int robot) {
    std::string name = robotName(robot);
    if (queues_[robot].empty()) {
        addEvent(name + " has no command");
        return false;
    }
    Plans::Command cmd = queues_[robot].front();
    if (!cmd) {
        queues_[robot].pop_front();
        addEvent(name + " waits at " + cellName(pos_[robot]));
        return false;
    }
    Cell target = *cmd;
    std::string reason = blockReason(robot, target);
    if (!reason.empty()) {
        addEvent(name + " blocked at " + cellName(target) + " (" + reason + "), move kept");
        return false;
    }
    pos_[robot] = target;
    queues_[robot].pop_front();
    addEvent(name + " moves to " + cellName(target));

    if (target == level_.switchTile && !frozen_) {
        frozen_ = true;
        addEvent("Switch pressed, cart frozen");
    }
    if (robot == Runner) {
        if (target == level_.core && !hasCore_) {
            hasCore_ = true;
            addEvent("Runner collects the core");
        }
        if (target == level_.exit && hasCore_) {
            addEvent("Runner delivers the core");
            return true;
        }
    }
    return false;
}

void Simulation::moveCart() {
    if (frozen_) {
        addEvent("Cart stays frozen at " + cellName(cart_));
        return;
    }
    Cell target = (cart_ == level_.cartParking) ? level_.exit : level_.cartParking;
    if (occupiedByRobot(target)) {
        addEvent("Cart stays at " + cellName(cart_) + " (" + cellName(target) + " occupied)");
        return;
    }
    cart_ = target;
    addEvent("Cart moves to " + cellName(cart_));
}

ReplayResult Simulation::step() {
    if (result_ != ReplayResult::Running) return result_;
    ++tick_;
    for (int robot = Engineer; robot <= Runner; ++robot) {
        if (processRobot(robot)) {
            result_ = ReplayResult::Delivered;
            return result_;
        }
    }
    moveCart();
    addEvent("Gate " + std::string(gateOpen() ? "open" : "closed") +
             ", core " + (hasCore_ ? "carried" : "not carried"));
    if (tick_ == tickLimit) {
        result_ = ReplayResult::Failed;
        addEvent("Tick 12 reached without delivery, run failed");
    }
    return result_;
}

std::vector<std::string> carveMaze(std::mt19937& rng) {
    const int n = 7;
    std::vector<std::string> grid(n, std::string(n, '#'));
    std::vector<std::vector<bool>> visited(n, std::vector<bool>(n, false));
    const int steps[4][2] = {{-2, 0}, {0, 2}, {2, 0}, {0, -2}};

    std::vector<Cell> stack;
    grid[1][1] = '.';
    visited[1][1] = true;
    stack.push_back(Cell{1, 1});

    while (!stack.empty()) {
        Cell cur = stack.back();
        std::vector<int> options;
        for (int k = 0; k < 4; ++k) {
            Cell next{cur.row + steps[k][0], cur.col + steps[k][1]};
            if (next.row < 1 || next.row > 5 || next.col < 1 || next.col > 5) continue;
            if (visited[next.row][next.col]) continue;
            options.push_back(k);
        }
        if (options.empty()) {
            stack.pop_back();
            continue;
        }
        std::uniform_int_distribution<int> pick(0, (int)options.size() - 1);
        int k = options[pick(rng)];
        Cell mid{cur.row + steps[k][0] / 2, cur.col + steps[k][1] / 2};
        Cell next{cur.row + steps[k][0], cur.col + steps[k][1]};
        grid[mid.row][mid.col] = '.';
        grid[next.row][next.col] = '.';
        visited[next.row][next.col] = true;
        stack.push_back(next);
    }
    return grid;
}

namespace {

std::optional<GeneratedMission> tryBuild(const std::vector<std::string>& grid, std::mt19937& rng) {
    Level base{};
    base.terrain = grid;

    std::vector<Cell> rooms;
    for (int r : {1, 3, 5}) {
        for (int c : {1, 3, 5}) rooms.push_back(Cell{r, c});
    }
    std::uniform_int_distribution<int> pickRoom(0, (int)rooms.size() - 1);
    Cell runnerStart = rooms[pickRoom(rng)];
    base.runner = runnerStart;

    Search s = bfs(base, runnerStart, std::nullopt);
    Cell farthest{-1, -1};
    int best = -1;
    for (int r = 0; r < (int)grid.size(); ++r) {
        for (int c = 0; c < (int)grid[0].size(); ++c) {
            int d = s.dist[r * (int)grid[0].size() + c];
            if (d > best) {
                best = d;
                farthest = Cell{r, c};
            }
        }
    }
    auto toFarthest = findPath(base, runnerStart, farthest);
    if (!toFarthest) return std::nullopt;

    std::vector<Cell> route{runnerStart};
    route.insert(route.end(), toFarthest->begin(), toFarthest->end());
    Cell parking = route.back();
    route.pop_back();

    int moves = (int)route.size() - 1;
    if (moves < 4) return std::nullopt;

    int gateIndex = moves / 2;
    Cell gate = route[gateIndex];
    Cell core = route[gateIndex + 1];
    Cell exit = route[moves];

    Level level = base;
    level.exit = exit;
    level.cartParking = parking;
    level.gate = gate;
    level.core = core;

    if (findPath(level, runnerStart, core, gate)) return std::nullopt;

    std::vector<Cell> reachable;
    for (Cell c : reachableTiles(level, runnerStart, gate)) {
        if (!(c == parking)) reachable.push_back(c);
    }
    std::vector<SupportPlacement> placements = supportPlacements(reachable, route);

    for (const SupportPlacement& p : placements) {
        Level trial = level;
        trial.engineer = p.engineer;
        trial.plate = p.plate;
        trial.scout = p.scout;
        trial.switchTile = p.switchTile;

        auto engineerPath = findPath(trial, p.engineer, p.plate, gate);
        if (!engineerPath) continue;
        auto scoutPath = findPath(trial, p.scout, p.switchTile, gate);
        if (!scoutPath) continue;

        Plans direct;
        for (Cell c : *engineerPath) direct.engineer.push_back(Plans::Command(c));
        for (Cell c : *scoutPath) direct.scout.push_back(Plans::Command(c));
        for (int i = 1; i < (int)route.size(); ++i) direct.runner.push_back(Plans::Command(route[i]));

        std::shared_ptr<Simulation> sim;
        ReplayHooks hooks;
        hooks.start = [&sim](const Level& l, const Plans& pl) {
            sim = std::make_shared<Simulation>(l, pl);
        };
        hooks.step = [&sim]() { return sim->step(); };

        auto win = validateReplay(trial, direct, hooks);
        if (win) {
            GeneratedMission mission;
            mission.level = trial;
            mission.plans = win->plans;
            mission.deliveryTick = win->deliveryTick;
            return mission;
        }
    }
    return std::nullopt;
}

} // namespace

GenerationResult generateMission(uint32_t seed, int maxAttempts, bool forceReject) {
    std::mt19937 rng(seed);
    GenerationResult out;
    for (int attempt = 1; attempt <= maxAttempts; ++attempt) {
        out.attemptsUsed = attempt;
        std::vector<std::string> grid = carveMaze(rng);
        if (forceReject) continue;
        std::optional<GeneratedMission> mission = tryBuild(grid, rng);
        if (mission) {
            mission->seed = seed;
            mission->attempt = attempt;
            out.accepted = true;
            out.mission = mission;
            return out;
        }
    }
    return out;
}

} // namespace relay
