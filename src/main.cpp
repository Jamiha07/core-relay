// Core Relay raylib interface: Task 7 (draw), Task 8 (plan with the mouse), Task 9 (playback).
// All mission rules live in the shared simulation behind relay::Game.

#include "raylib.h"

#include "game_api.hpp"

#include <algorithm>
#include <cstdlib>
#include <string>

using namespace relay;

namespace {

enum class Mode { Planning, Running, Paused, Ended };

constexpr int kWinW = 1180;
constexpr int kWinH = 720;
constexpr float kBoardX = 50.0f;
constexpr float kBoardY = 90.0f;
constexpr float kBoardMax = 560.0f;
constexpr float kTickSeconds = 0.5f;

// ---------- small helpers ----------

std::string cellName(Cell c) {
    return std::string(1, static_cast<char>('A' + c.col)) + std::to_string(c.row + 1);
}

const char* robotName(int i) {
    static const char* names[3] = {"Engineer", "Scout", "Runner"};
    return names[i];
}

char robotLetter(int i) { return "ESR"[i]; }

Color robotColor(int i) {
    static const Color colors[3] = {BLUE, DARKGREEN, MAROON};
    return colors[i];
}

struct Layout {
    float tile;
    int rows;
    int cols;
};

// Tile size comes from the loaded map, so a 5x5 and a 7x7 board both fit.
Layout layoutFor(const Level& level) {
    Layout l;
    l.rows = static_cast<int>(level.terrain.size());
    l.cols = l.rows > 0 ? static_cast<int>(level.terrain[0].size()) : 0;
    const int biggest = std::max(l.rows, l.cols);
    l.tile = biggest > 0 ? std::min(96.0f, kBoardMax / static_cast<float>(biggest)) : 64.0f;
    return l;
}

Rectangle cellRect(const Layout& l, Cell c) {
    return {kBoardX + static_cast<float>(c.col) * l.tile,
            kBoardY + static_cast<float>(c.row) * l.tile, l.tile, l.tile};
}

Vector2 cellCenter(const Layout& l, Cell c) {
    const Rectangle r = cellRect(l, c);
    return {r.x + r.width / 2.0f, r.y + r.height / 2.0f};
}

// Check the click is inside the board BEFORE dividing. A negative offset would otherwise
// round toward zero and be mistaken for row 0 or column 0.
bool screenToCell(Vector2 m, const Layout& l, Cell& out) {
    const float bx = m.x - kBoardX;
    const float by = m.y - kBoardY;
    if (bx < 0.0f || by < 0.0f) return false;
    if (bx >= static_cast<float>(l.cols) * l.tile || by >= static_cast<float>(l.rows) * l.tile) return false;
    out.col = static_cast<int>(bx / l.tile);
    out.row = static_cast<int>(by / l.tile);
    return true;
}

bool clicked(Rectangle r, bool enabled = true) {
    return enabled && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(GetMousePosition(), r);
}

void drawButton(Rectangle r, const char* label, bool enabled = true) {
    const bool hot = enabled && CheckCollisionPointRec(GetMousePosition(), r);
    DrawRectangleRec(r, !enabled ? LIGHTGRAY : (hot ? SKYBLUE : RAYWHITE));
    DrawRectangleLinesEx(r, 2.0f, enabled ? DARKGRAY : GRAY);
    const int w = MeasureText(label, 18);
    DrawText(label, static_cast<int>(r.x + (r.width - static_cast<float>(w)) / 2.0f),
             static_cast<int>(r.y + (r.height - 18.0f) / 2.0f), 18, enabled ? BLACK : GRAY);
}

std::string planText(const std::vector<Plans::Command>& list) {
    if (list.empty()) return "(empty)";
    std::string out;
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (i > 0) out += " > ";
        out += list[i].has_value() ? cellName(*list[i]) : "Wait";
    }
    if (out.size() > 54) out = out.substr(0, 51) + "...";
    return out;
}

const std::vector<Plans::Command>& planOf(const Plans& p, int i) {
    return i == 0 ? p.engineer : (i == 1 ? p.scout : p.runner);
}

// ---------- fixed widget rectangles ----------

const Rectangle kFixedBtn = {50, 20, 130, 36};
const Rectangle kSeedBox = {200, 20, 120, 36};
const Rectangle kGenBtn = {330, 20, 130, 36};

const Rectangle kRunBtn = {50, 665, 100, 36};
const Rectangle kPauseBtn = {160, 665, 100, 36};
const Rectangle kStepBtn = {270, 665, 100, 36};
const Rectangle kResetBtn = {380, 665, 100, 36};

const Rectangle kWaitBtn = {660, 20, 110, 36};
const Rectangle kClearBtn = {780, 20, 140, 36};
const Rectangle kSolBtn = {930, 20, 170, 36};

// ---------- drawing ----------

void drawBoard(const Snapshot& s, const Layout& l, int selected) {
    const Level& lv = s.level;

    // Axis labels: columns A, B, C...  rows 1, 2, 3...
    for (int c = 0; c < l.cols; ++c) {
        DrawText(std::string(1, static_cast<char>('A' + c)).c_str(),
                 static_cast<int>(kBoardX + (static_cast<float>(c) + 0.5f) * l.tile) - 5, static_cast<int>(kBoardY) - 24, 18, DARKGRAY);
    }
    for (int r = 0; r < l.rows; ++r) {
        DrawText(std::to_string(r + 1).c_str(), static_cast<int>(kBoardX) - 22,
                 static_cast<int>(kBoardY + (static_cast<float>(r) + 0.5f) * l.tile) - 9, 18, DARKGRAY);
    }

    // Terrain.
    for (int r = 0; r < l.rows; ++r) {
        for (int c = 0; c < l.cols; ++c) {
            const Rectangle rc = cellRect(l, {r, c});
            const bool wall = lv.terrain[static_cast<std::size_t>(r)][static_cast<std::size_t>(c)] == '#';
            DrawRectangleRec(rc, wall ? DARKGRAY : RAYWHITE);
            DrawRectangleLinesEx(rc, 1.0f, GRAY);
        }
    }

    // Static tiles stay visible after a robot leaves because they are drawn from the level.
    auto tag = [&](Cell c, Color fill, const char* label) {
        const Rectangle rc = cellRect(l, c);
        DrawRectangle(static_cast<int>(rc.x) + 3, static_cast<int>(rc.y) + 3, static_cast<int>(rc.width) - 6,
                      static_cast<int>(rc.height) - 6, Fade(fill, 0.45f));
        DrawText(label, static_cast<int>(rc.x) + 6, static_cast<int>(rc.y) + 5, 14, BLACK);
    };
    tag(lv.plate, GOLD, "PLATE");
    tag(lv.switchTile, SKYBLUE, "SWITCH");
    tag(lv.exit, GREEN, "EXIT");
    tag(lv.cartParking, LIGHTGRAY, "PARK");

    // Gate: closed = solid red bars, open = green outline.
    {
        const Rectangle rc = cellRect(l, lv.gate);
        if (s.gateOpen) {
            DrawRectangleLinesEx(rc, 4.0f, GREEN);
            DrawText("GATE open", static_cast<int>(rc.x) + 6, static_cast<int>(rc.y) + 5, 14, DARKGREEN);
        } else {
            DrawRectangle(static_cast<int>(rc.x) + 3, static_cast<int>(rc.y) + 3, static_cast<int>(rc.width) - 6,
                          static_cast<int>(rc.height) - 6, Fade(RED, 0.55f));
            DrawText("GATE closed", static_cast<int>(rc.x) + 6, static_cast<int>(rc.y) + 5, 14, WHITE);
        }
    }

    // Core on the floor until the Runner picks it up.
    if (!s.carryingCore) {
        const Vector2 p = cellCenter(l, lv.core);
        DrawCircle(static_cast<int>(p.x), static_cast<int>(p.y), l.tile * 0.16f, ORANGE);
        DrawText("CORE", static_cast<int>(p.x) - 16, static_cast<int>(p.y) + static_cast<int>(l.tile * 0.2f), 14, BLACK);
    }

    // Planned routes (selected robot bold, others faint). Drawn from the level's start cell.
    const Cell starts[3] = {lv.engineer, lv.scout, lv.runner};
    for (int i = 0; i < 3; ++i) {
        Cell from = starts[i];
        int step = 0;
        for (const Plans::Command& cmd : planOf(s.plans, i)) {
            if (!cmd.has_value()) continue;   // a Wait has no tile
            ++step;
            const Vector2 a = cellCenter(l, from);
            const Vector2 b = cellCenter(l, *cmd);
            DrawLineEx(a, b, i == selected ? 5.0f : 2.0f, Fade(robotColor(i), i == selected ? 0.9f : 0.35f));
            if (i == selected) {
                DrawText(std::to_string(step).c_str(), static_cast<int>(b.x) + 6, static_cast<int>(b.y) - 18, 14, robotColor(i));
            }
            from = *cmd;
        }
    }

    // Cart: purple square, outlined blue when frozen.
    {
        const Rectangle rc = cellRect(l, s.cart);
        const float pad = l.tile * 0.22f;
        const Rectangle body = {rc.x + pad, rc.y + pad, rc.width - 2 * pad, rc.height - 2 * pad};
        DrawRectangleRec(body, PURPLE);
        DrawText("C", static_cast<int>(body.x + body.width / 2) - 5, static_cast<int>(body.y + body.height / 2) - 9, 18, WHITE);
        DrawRectangleLinesEx(body, 3.0f, s.cartFrozen ? BLUE : Fade(BLACK, 0.0f));
        DrawText(s.cartFrozen ? "frozen" : "moving", static_cast<int>(rc.x) + 6, static_cast<int>(rc.y + rc.height) - 18, 14,
                 s.cartFrozen ? BLUE : DARKPURPLE);
    }

    // Robots. The Runner gets an orange ring while carrying the core.
    for (int i = 0; i < 3; ++i) {
        const Vector2 p = cellCenter(l, s.robot[static_cast<std::size_t>(i)]);
        const float radius = l.tile * 0.28f;
        if (i == 2 && s.carryingCore) DrawCircle(static_cast<int>(p.x), static_cast<int>(p.y), radius + 6.0f, ORANGE);
        DrawCircle(static_cast<int>(p.x), static_cast<int>(p.y), radius, robotColor(i));
        const char letter[2] = {robotLetter(i), '\0'};
        DrawText(letter, static_cast<int>(p.x) - 6, static_cast<int>(p.y) - 10, 20, WHITE);
    }

    // Selection highlight.
    if (selected >= 0) {
        DrawRectangleLinesEx(cellRect(l, s.robot[static_cast<std::size_t>(selected)]), 4.0f, YELLOW);
    }

    // Blocked destination: red frame and an X.
    for (int i = 0; i < 3; ++i) {
        const std::optional<Cell>& b = s.blocked[static_cast<std::size_t>(i)];
        if (!b.has_value()) continue;
        const Rectangle rc = cellRect(l, *b);
        DrawRectangleLinesEx(rc, 5.0f, RED);
        DrawText("X", static_cast<int>(rc.x + rc.width) - 18, static_cast<int>(rc.y) + 4, 20, RED);
    }
}

void drawPanel(const Snapshot& s, Mode mode, int selected, const std::string& status) {
    DrawText(("Tick " + std::to_string(s.tick) + " / " + std::to_string(tickLimit)).c_str(), 660, 76, 26, BLACK);

    std::string outcome = "Planning";
    Color oc = DARKGRAY;
    if (mode == Mode::Running) outcome = "Running";
    if (mode == Mode::Paused) outcome = "Paused";
    if (s.outcome == Outcome::Delivered) { outcome = "DELIVERED on tick " + std::to_string(s.tick); oc = DARKGREEN; }
    if (s.outcome == Outcome::Failed) { outcome = "FAILED (deadline or blocked)"; oc = RED; }
    DrawText(outcome.c_str(), 840, 80, 20, oc);

    int y = 125;
    DrawText("Command rows (editable plan)", 660, y, 18, DARKGRAY);
    y += 28;
    for (int i = 0; i < 3; ++i) {
        const std::string head = std::string(i == selected ? "> " : "  ") + robotName(i) + ": ";
        DrawText((head + planText(planOf(s.plans, i))).c_str(), 660, y, 17, i == selected ? robotColor(i) : DARKGRAY);
        y += 22;
        DrawText(("     next: " + s.nextCommand[static_cast<std::size_t>(i)]).c_str(), 660, y, 15, GRAY);
        y += 26;
    }

    y += 10;
    DrawText("Recent events", 660, y, 18, DARKGRAY);
    y += 26;
    const std::size_t total = s.events.size();
    const std::size_t from = total > 14 ? total - 14 : 0;
    for (std::size_t i = from; i < total; ++i) {
        const bool isBlock = s.events[i].find("blocked") != std::string::npos;
        DrawText(s.events[i].c_str(), 660, y, 15, isBlock ? RED : DARKGRAY);
        y += 22;
    }

    if (!status.empty()) DrawText(status.c_str(), 660, 690, 16, MAROON);
    DrawText("Keys: 1/2/3 select robot, F12 screenshot", 660, 665, 15, GRAY);
}

}  // namespace

int main() {
    InitWindow(kWinW, kWinH, "Core Relay");
    SetTargetFPS(60);

    Game game;
    game.loadFixed();

    Mode mode = Mode::Planning;
    float accumulator = 0.0f;
    int selected = -1;                 // -1 none, else 0 Engineer, 1 Scout, 2 Runner
    std::string seedText = "2026";
    bool seedFocus = false;
    std::string status;

    auto doStep = [&]() {
        game.step();
        if (game.snapshot().outcome != Outcome::InProgress) mode = Mode::Ended;
    };

    while (!WindowShouldClose()) {
        // ===== 1. input =====
        const Layout layout = layoutFor(game.snapshot().level);
        const bool editable = (mode == Mode::Planning);
        const Snapshot& s0 = game.snapshot();
        const Vector2 mouse = GetMousePosition();

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) seedFocus = CheckCollisionPointRec(mouse, kSeedBox);
        if (seedFocus) {
            for (int ch = GetCharPressed(); ch > 0; ch = GetCharPressed()) {
                if (ch >= '0' && ch <= '9' && seedText.size() < 9) seedText.push_back(static_cast<char>(ch));
            }
            if (IsKeyPressed(KEY_BACKSPACE) && !seedText.empty()) seedText.pop_back();
        }

        if (clicked(kFixedBtn)) {
            game.loadFixed();
            mode = Mode::Planning; accumulator = 0.0f; selected = -1; status = "Fixed map loaded";
        }
        if (clicked(kGenBtn)) {
            const unsigned seed = seedText.empty() ? 0u : static_cast<unsigned>(std::strtoul(seedText.c_str(), nullptr, 10));
            game.generate(seed);
            mode = Mode::Planning; accumulator = 0.0f; selected = -1; status = game.generationMessage();
        }

        if (clicked(kWaitBtn, editable && selected >= 0)) game.addWait(selected);
        if (clicked(kClearBtn, editable && selected >= 0)) game.clearPlan(selected);

        if (clicked(kSolBtn, editable && s0.hasSolution)) game.loadSolution();

        if (clicked(kRunBtn, mode == Mode::Planning || mode == Mode::Paused)) {
            if (mode == Mode::Planning) game.beginRun();
            mode = Mode::Running;                 // resume from Pause keeps the current queues
        }
        if (clicked(kPauseBtn, mode == Mode::Running)) mode = Mode::Paused;
        if (clicked(kStepBtn, mode == Mode::Planning || mode == Mode::Paused)) {
            if (mode == Mode::Planning) game.beginRun();
            mode = Mode::Paused;                  // Step never leaves the game running
            doStep();
        }
        if (clicked(kResetBtn)) {
            game.reset();
            mode = Mode::Planning; accumulator = 0.0f; status.clear();
        }

        if (editable) {
            if (IsKeyPressed(KEY_ONE)) selected = 0;
            if (IsKeyPressed(KEY_TWO)) selected = 1;
            if (IsKeyPressed(KEY_THREE)) selected = 2;

            Cell cell{0, 0};
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && screenToCell(mouse, layout, cell)) {
                const Snapshot& s = game.snapshot();
                int robotHere = -1;
                for (int i = 0; i < 3; ++i) {
                    if (s.robot[static_cast<std::size_t>(i)] == cell) robotHere = i;
                }
                if (robotHere >= 0 && (selected < 0 || robotHere != selected)) {
                    selected = robotHere;                 // click a robot to select it
                    status.clear();
                } else if (selected >= 0) {
                    if (game.addDestination(selected, cell)) {
                        status.clear();
                    } else {
                        status = "Rejected " + cellName(cell) + ": wall or unreachable";
                    }
                }
            }
        }

        // ===== 2. update =====
        if (mode == Mode::Running) {
            accumulator += GetFrameTime();
            while (accumulator >= kTickSeconds && mode == Mode::Running) {
                accumulator -= kTickSeconds;
                doStep();
            }
        }

        if (IsKeyPressed(KEY_F12)) TakeScreenshot("core_relay_screenshot.png");

        // ===== 3. draw =====
        const Snapshot& s = game.snapshot();
        const Layout drawLayout = layoutFor(s.level);

        BeginDrawing();
        ClearBackground(RAYWHITE);

        drawButton(kFixedBtn, "Fixed Map");
        DrawRectangleRec(kSeedBox, WHITE);
        DrawRectangleLinesEx(kSeedBox, 2.0f, seedFocus ? BLUE : DARKGRAY);
        DrawText((seedText.empty() ? "seed" : seedText.c_str()), static_cast<int>(kSeedBox.x) + 8, static_cast<int>(kSeedBox.y) + 9, 18,
                 seedText.empty() ? GRAY : BLACK);
        drawButton(kGenBtn, "Generate");

        drawBoard(s, drawLayout, selected);

        drawButton(kRunBtn, "Run", mode == Mode::Planning || mode == Mode::Paused);
        drawButton(kPauseBtn, "Pause", mode == Mode::Running);
        drawButton(kStepBtn, "Step", mode == Mode::Planning || mode == Mode::Paused);
        drawButton(kResetBtn, "Reset");

        drawButton(kWaitBtn, "Wait", editable && selected >= 0);
        drawButton(kClearBtn, "Clear Plan", editable && selected >= 0);
        drawButton(kSolBtn, "Load Solution", editable && s.hasSolution);

        drawPanel(s, mode, selected, status);
        EndDrawing();
    }

    CloseWindow();
    return 0;
}
