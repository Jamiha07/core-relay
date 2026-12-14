# Task 10: Playtest, Traces & Verification

## 1. Fixed Map Traces (Broken vs. Repaired)
- **Broken Plan:** Engineer `B2 > A2`, Scout `B4`, Runner `B3 > C3 > D3 > E3`.
  - **Tick 1:** Engineer moves to B2 (gate opens), Scout moves to B4 (switch pressed, cart freezes), Runner moves to B3.
  - **Tick 2:** Engineer processes first and moves to A2, leaving the plate so the gate closes. Runner attempts C3, is blocked by the closed gate, and C3 remains at the front of its queue. Outcome at Tick 12: FAILED.
- **Repaired Plan (Minimum 1 Wait):** Engineer `B2 > Wait > A2`, Scout `B4`, Runner `B3 > C3 > D3 > E3`.
  - **Why 1 Wait is minimum:** Because Engineer updates before Runner on every tick, Engineer must wait on B2 during Tick 2 while Runner enters C3. On Tick 3, Engineer leaves to A2 while Runner collects the core at D3, delivering to E3 on Tick 4.

## 2. Procedural Maze & Seed 2026 Results
- **Maze Counts (7x7):** 17 floor tiles (9 rooms and 8 passages).
- **Seed 2026 Repeatability:** Accepted on **attempt 1**; delivered on **Tick 9** on initial run and again after Reset + Run.

## 3. Additional Verification Checks
- **Console (`./build/core_tests`) vs. Raylib GUI:** Identical robot positions, queue fronts, and Tick 4 delivery.
- **Clear Scout Plan / Delay Scout:** Clearing Scout's plan results in Runner winning on Tick 5; delaying Scout by 1 tick causes delivery failure.
- **7x7 Board Edge Clicks:** Outer row and column clicks mapped accurately to grid coordinates.
- **Classmate Playtest Observation:** Tester spotted the closed-gate block at C3 on Tick 2 via the red frame and event log, clicked Reset, and fixed it by adding one Wait for the Engineer.
