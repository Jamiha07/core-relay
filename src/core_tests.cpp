#include <iostream>
#include <set>

#include "core_logic.hpp"

using namespace relay;

namespace {

int failures = 0;

void check(bool ok, const std::string& label) {
    std::cout << (ok ? "[PASS] " : "[FAIL] ") << label << "\n";
    if (!ok) ++failures;
}

std::string pathText(const std::vector<Cell>& path) {
    std::string s;
    for (std::size_t i = 0; i < path.size(); ++i) {
        s += cellName(path[i]);
        if (i + 1 < path.size()) s += " -> ";
    }
    return s.empty() ? "(no moves)" : s;
}

void printLog(const Simulation& sim) {
    for (const std::string& line : sim.log()) std::cout << "  " << line << "\n";
}

Plans editedPlan(const std::vector<Plans::Command>& engineer) {
    Plans p = trainingPlan();
    p.engineer = engineer;
    return p;
}

} // namespace

int main() {
    std::cout << "=== Task 1: BFS route ===\n";
    auto route = findPath(trainingLevel(), Cell{2, 0}, Cell{2, 4});
    std::cout << "A3 to E3: " << (route ? pathText(*route) : "none") << "\n";
    check(route && *route == std::vector<Cell>({{2, 1}, {2, 2}, {2, 3}, {2, 4}}),
          "Checkpoint A3 to E3 gives B3, C3, D3, E3 with gate closed");
    check(findPath(trainingLevel(), Cell{2, 0}, Cell{2, 0}) && findPath(trainingLevel(), Cell{2, 0}, Cell{2, 0})->empty(),
          "Same start and goal adds zero moves");

    std::cout << "\n=== Task 2: command queues ===\n";
    PlanEditor editor(trainingLevel());
    check(editor.addRoute(Engineer, Cell{1, 1}), "Engineer route to B2 accepted");
    editor.addWait(Engineer);
    check(editor.addRoute(Engineer, Cell{1, 0}), "Engineer route to A2 accepted from last endpoint");
    check(editor.plans().engineer.size() == 3, "Engineer list holds B2, Wait, A2 (3 entries)");
    check(!editor.addRoute(Scout, Cell{1, 2}), "Wall target C2 rejected for Scout");
    check(editor.plans().scout.empty(), "Scout list unchanged after rejected wall target");
    Simulation queued(trainingLevel(), editor.plans());
    check(queued.queueSize(Engineer) == 3 && queued.nextCommand(Engineer) != nullptr,
          "Queues copied from the lists at run start");

    std::cout << "\n=== Task 3 and Task 4: lecture trace ===\n";
    Simulation lecture(trainingLevel(), trainingPlan());
    while (lecture.step() == ReplayResult::Running) {
    }
    printLog(lecture);
    check(lecture.result() == ReplayResult::Delivered && lecture.tick() == 4,
          "Successful plan delivers on tick 4");

    std::cout << "\n=== Repair test: remove both Engineer waits ===\n";
    Simulation broken(trainingLevel(), editedPlan({Cell{1, 1}, Cell{1, 0}}));
    while (broken.step() == ReplayResult::Running) {
    }
    printLog(broken);
    check(broken.result() == ReplayResult::Failed, "Plan without waits fails");

    std::cout << "\n=== Repair test: one Engineer wait ===\n";
    Simulation repaired(trainingLevel(), editedPlan({Cell{1, 1}, std::nullopt, Cell{1, 0}}));
    while (repaired.step() == ReplayResult::Running) {
    }
    check(repaired.result() == ReplayResult::Delivered && repaired.tick() == 4,
          "One wait restores delivery on tick 4");

    std::cout << "\n=== Additional checks ===\n";
    Plans noScout = trainingPlan();
    noScout.scout.clear();
    Simulation clearedScout(trainingLevel(), noScout);
    while (clearedScout.step() == ReplayResult::Running) {
    }
    check(clearedScout.result() == ReplayResult::Delivered && clearedScout.tick() == 5,
          "Clear Scout plan: Runner wins on tick 5");

    Plans delayed = trainingPlan();
    delayed.scout.insert(delayed.scout.begin(), std::nullopt);
    Simulation delayedSim(trainingLevel(), delayed);
    while (delayedSim.step() == ReplayResult::Running) {
    }
    check(delayedSim.result() == ReplayResult::Failed, "Scout delayed by one tick: delivery fails");

    Simulation again(trainingLevel(), trainingPlan());
    while (again.step() == ReplayResult::Running) {
    }
    check(again.log() == lecture.log(), "Reset and repeat gives the same events");

    std::cout << "\n=== Task 5: maze ===\n";
    std::mt19937 rng(2026);
    auto grid = carveMaze(rng);
    int floor = 0;
    for (auto& row : grid) for (char ch : row) if (ch == '.') ++floor;
    Level mazeLevel{};
    mazeLevel.terrain = grid;
    auto reachable = reachableTiles(mazeLevel, Cell{1, 1});
    for (auto& row : grid) std::cout << "  " << row << "\n";
    check(floor == 17, "17 floor tiles (9 rooms and 8 passages)");
    check(reachable.size() == 17, "BFS from (1,1) reaches all 17 floor tiles");

    std::cout << "\n=== Task 6: generated mission ===\n";
    GenerationResult first = generateMission(2026);
    GenerationResult second = generateMission(2026);
    check(first.accepted && second.accepted, "Seed 2026 produces an accepted mission");
    if (first.accepted) {
        const GeneratedMission& m = *first.mission;
        std::cout << "  Seed " << m.seed << ", accepted attempt " << m.attempt << ", delivery tick " << m.deliveryTick << "\n";
        for (auto& row : m.level.terrain) std::cout << "  " << row << "\n";
        std::cout << "  Runner " << cellName(m.level.runner) << ", gate " << cellName(m.level.gate)
                  << ", core " << cellName(m.level.core) << ", exit " << cellName(m.level.exit)
                  << ", parking " << cellName(m.level.cartParking) << "\n";

        auto corePath = findPath(m.level, m.level.runner, m.level.core, m.level.gate);
        check(!corePath, "Core is unreachable with the gate blocked");

        Simulation replay(m.level, m.plans);
        while (replay.step() == ReplayResult::Running) {
        }
        check(replay.result() == ReplayResult::Delivered && replay.tick() <= tickLimit,
              "Stored winning replay delivers by tick 12");

        check(first.mission->plans.runner.size() == second.mission->plans.runner.size() &&
              first.mission->attempt == second.mission->attempt &&
              first.mission->level.terrain == second.mission->level.terrain,
              "Same seed gives an identical layout and attempt number");
    }

    GenerationResult rejected = generateMission(2026, 100, true);
    check(!rejected.accepted && rejected.attemptsUsed == 100,
          "Forced rejection: 100 attempts used, failure message path reached");
    if (!rejected.accepted) std::cout << "  Generation failed after 100 attempts. The fixed map is used instead.\n";

    std::cout << "\n" << (failures == 0 ? "All checks passed." : "Some checks failed.") << "\n";
    return failures == 0 ? 0 : 1;
}
