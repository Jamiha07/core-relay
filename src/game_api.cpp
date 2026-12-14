#include "game_api.hpp"

#include "core_logic.hpp"

#include <cctype>
#include <memory>
#include <utility>

namespace relay {

struct Game::Impl {
    Level level;
    PlanEditor editor;                 // editable command lists (planning)
    std::optional<Plans> solution;     // known winning plan for this map
    std::unique_ptr<Simulation> sim;   // exists only once a run has begun

    Impl(const Level& l, std::optional<Plans> sol)
        : level(l), editor(l), solution(std::move(sol)) {}
};

namespace {

const std::vector<Plans::Command>& listOf(const Plans& p, int robot) {
    return robot == Engineer ? p.engineer : (robot == Scout ? p.scout : p.runner);
}

std::string describe(const Plans::Command* cmd) {
    if (!cmd) return "(empty)";
    if (!*cmd) return "Wait";
    return "Move " + cellName(**cmd);
}

}  // namespace

Game::Game() : impl_(std::make_unique<Impl>(trainingLevel(), trainingPlan())) {
    genMessage_ = "Fixed map loaded";
    refresh();
}

Game::~Game() = default;

void Game::loadFixed() {
    impl_ = std::make_unique<Impl>(trainingLevel(), trainingPlan());
    genMessage_ = "Fixed map loaded";
    refresh();
}

bool Game::generate(unsigned seed) {
    const GenerationResult r = generateMission(seed);
    if (r.accepted && r.mission) {
        const GeneratedMission& m = *r.mission;
        impl_ = std::make_unique<Impl>(m.level, m.plans);
        genMessage_ = "Seed " + std::to_string(m.seed) + ", accepted attempt " + std::to_string(m.attempt) +
                      ", winning replay delivers on tick " + std::to_string(m.deliveryTick);
        refresh();
        return true;
    }
    loadFixed();
    genMessage_ = "Generation failed after " + std::to_string(r.attemptsUsed) + " attempts. Fixed map loaded.";
    return false;
}

bool Game::addDestination(int who, Cell target) {
    if (impl_->sim) return false;      // plans are locked while a run exists
    const bool ok = impl_->editor.addRoute(who, target);
    refresh();
    return ok;
}

void Game::addWait(int who) {
    if (impl_->sim) return;
    impl_->editor.addWait(who);
    refresh();
}

void Game::clearPlan(int who) {
    if (impl_->sim) return;
    impl_->editor.clearPlan(who);
    refresh();
}

bool Game::loadSolution() {
    if (impl_->sim || !impl_->solution) return false;
    for (int r = 0; r < 3; ++r) impl_->editor.clearPlan(r);
    for (int r = 0; r < 3; ++r) {
        for (const Plans::Command& cmd : listOf(*impl_->solution, r)) {
            if (cmd) impl_->editor.addRoute(r, *cmd);   // each step is one adjacent tile
            else impl_->editor.addWait(r);
        }
    }
    refresh();
    return true;
}

void Game::beginRun() {
    impl_->sim = std::make_unique<Simulation>(impl_->level, impl_->editor.plans());
    refresh();
}

void Game::step() {
    if (!impl_->sim) beginRun();
    impl_->sim->step();
    refresh();
}

void Game::reset() {
    impl_->sim.reset();                // back to planning, editable plans are kept
    refresh();
}

void Game::refresh() {
    const Impl& m = *impl_;
    Snapshot s;
    s.level = m.level;
    s.plans = m.editor.plans();
    s.hasSolution = m.solution.has_value();

    if (m.sim) {
        const Simulation& sim = *m.sim;
        for (int i = 0; i < 3; ++i) {
            s.robot[i] = sim.position(i);
            s.nextCommand[i] = describe(sim.nextCommand(i));
        }
        s.cart = sim.cart();
        s.cartFrozen = sim.cartFrozen();
        s.gateOpen = sim.gateOpen();
        s.carryingCore = sim.hasCore();
        s.tick = sim.tick();
        s.outcome = sim.result() == ReplayResult::Delivered ? Outcome::Delivered
                  : sim.result() == ReplayResult::Failed    ? Outcome::Failed
                                                            : Outcome::InProgress;
        s.events = sim.log();

        // Find this tick's "<Robot> blocked at <Cell> (reason)" lines and turn them into highlight cells.
        if (s.tick > 0) {
            for (int i = 0; i < 3; ++i) {
                const std::string key = "Tick " + std::to_string(s.tick) + " | " + robotName(i) + " blocked at ";
                for (const std::string& e : s.events) {
                    if (e.compare(0, key.size(), key) != 0) continue;
                    std::size_t p = key.size();
                    if (p >= e.size() || e[p] < 'A' || e[p] > 'Z') continue;
                    const int col = e[p] - 'A';
                    ++p;
                    int row = 0;
                    while (p < e.size() && std::isdigit(static_cast<unsigned char>(e[p]))) {
                        row = row * 10 + (e[p] - '0');
                        ++p;
                    }
                    s.blocked[i] = Cell{row - 1, col};
                }
            }
        }
    } else {
        s.robot[Engineer] = m.level.engineer;
        s.robot[Scout] = m.level.scout;
        s.robot[Runner] = m.level.runner;
        s.cart = m.level.cartParking;
        for (int i = 0; i < 3; ++i) {
            const std::vector<Plans::Command>& list = listOf(s.plans, i);
            s.nextCommand[i] = list.empty() ? "(empty)" : describe(&list.front());
        }
    }
    snap_ = std::move(s);
}

}  // namespace relay
