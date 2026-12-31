Build a complete, Heatblur/DCS-level External Flight Model (EFM) from scratch for this F-35 Arma Reforger mod (Enfusion Engine / Enforce Script). Do NOT stop until every task in `EFM_TRACKER.md` is checked `[x]` and all verification scripts exit with code 0.

## HARD RULES (NEVER VIOLATE)
1. CLEAN-ROOM QUARANTINE: NEVER read, open, grep inside, or copy from the existing flight model at `[LEGACY_FM_PATHS]`. Record those paths under `FORBIDDEN` in `EFM_TRACKER.md` and never inspect their contents. Only read non-FM integration files (prefabs `.et`, input `.conf`, bone/animation signal names, cockpit hooks).
2. NO STUBS OR SHORTCUTS: Never write `// TODO`, `// simplified`, `// placeholder`, or empty functions. Every function must contain full working math.
3. ZERO ALLOCATIONS IN TICK: Never use `new`, string formatting, or dynamic array resizing inside `EOnSimulate` or any function called by it.
4. ENFORCE SCRIPT ONLY: Use valid Enforce Script (`float`, `vector`, `ref array<float>`, `Math`, `Physics`, `IEntity`). Do NOT hallucinate C#, Unity (`Mathf`), or C++ (`std::`) syntax. Enfusion coordinate system is left-handed: X = right, Y = up, Z = forward.
5. ENFUSION PHYSICS CONSTRAINTS:
   - Simulate inside `EOnSimulate(IEntity owner, float timeSlice)` at 60 Hz with 6x internal sub-stepping (RK4 or semi-implicit Euler).
   - Call `SetDamping(0, 0)` and `EnableCCD()` on init.
   - Enfusion has NO runtime `SetCenterOfMass()`: keep rigid-body CoM fixed, shift `ApplyForceAt()` points by dynamic CG offset, and add explicit gravity torque `tau_cg = (r_cg - r_body) * (m * g)` (cross product).
6. ONE FILE PER STEP, NEVER STOP EARLY: Work strictly through `EFM_TRACKER.md` one module at a time. After finishing a file, immediately update `EFM_TRACKER.md`, run checks, and start the next unchecked item without asking the user.

## STEP 0: INITIALIZE STATE FILE
First, inspect ONLY permitted non-FM integration files (prefab, inputs, animations/bones — check if F-35B STOVL bones like Lift Fan / 3BSM exist). Then create `EFM_TRACKER.md` in the repo root with these exact milestones and execute them in order:

- [ ] M1: `Scripts/Game/F35_EFM/F35EFM_Types.c` — Pre-allocated state structs, config constants, flat 1D array 2D/3D LUT interpolator, quaternion/body-frame math helpers.
- [ ] M2: `Scripts/Game/F35_EFM/F35EFM_Atmosphere.c` — Full ISA atmosphere (0–20 km: T, P, rho, speed of sound, Mach, IAS/CAS/TAS, wind/turbulence).
- [ ] M3: `Scripts/Game/F35_EFM/F35EFM_MassBalance.c` — Dynamic mass, per-tank fuel burn, ordnance/asymmetric stores, continuous CG delta and inertia tensor (Ixx, Iyy, Izz).
- [ ] M4: `Scripts/Game/F35_EFM/F35EFM_AeroData.c` — F-35 aerodynamic LUTs as flat 1D float arrays (alpha -30..+90°, beta -30..+30°, Mach 0.0..1.8): CL, CD, CY, Cl, Cm, Cn, transonic wave-drag rise, Mach tuck, LERX/chine vortex lift.
- [ ] M5: `Scripts/Game/F35_EFM/F35EFM_AeroSolver.c` — Hybrid multi-station panel solver (L/R inner & outer wings, auto-LEF, flaperons, tailerons, canted rudders, fuselage) using local panel velocity `V + omega x r`, ground effect (<1 wingspan), and separation/transonic buffet signal generator.
- [ ] M6: `Scripts/Game/F35_EFM/F35EFM_Propulsion.c` — Non-linear F135 engine (N1/N2 spool lag, Mach/rho thrust & TSFC tables, AB delay & step, windmill drag, compressor stall risk). If STOVL bones exist in prefab, also implement Lift Fan, 3BSM (0–95°), roll posts, hover suckdown/HGI, and STOVL-CTOL blending.
- [ ] M7: `Scripts/Game/F35_EFM/F35EFM_FCS.c` — Gain-scheduled F-35 FBW CLAWs (G-command / AoA-command pitch with 1G auto-trim & 50° AoA / G limiters, stability-axis roll-rate command with taileron/flaperon mixing, yaw coordination, finite-rate actuators, hydraulic/damage degradation).
- [ ] M8: `Scripts/Game/F35_EFM/F35EFM_Gear.c` — Sub-stepped non-linear oleo-pneumatic gear (gas compression spring, asymmetric damping, raycast ground contact, tire slip/cornering/braking, nosewheel steering).
- [ ] M9: `Scripts/Game/F35_EFM/F35EFM_Replication.c` — Owner-authoritative multiplayer sync (compact pos/vel/quat/angVel/control snapshot + Hermite/velocity extrapolation for proxies).
- [ ] M10: `Scripts/Game/F35_EFM/F35EFM_Controller.c` — Main component tying `EOnSimulate` 60 Hz 6x sub-step loop, `ApplyForceAt` + CG gravity torque, input bindings, damage/hydraulic hooks, buffet camera/vapor/animation signal outputs.
- [ ] M11: Prefab wiring — Create or update aircraft prefab cleanly to attach `F35EFM_Controller` and disable the legacy FM component without touching legacy code.
- [ ] M12: `Tools/F35_EFM_Verify/audit_enforce.py` — Static checker verifying: (a) zero references to legacy FM files/classes, (b) zero `new` allocations inside `EOnSimulate` call graph, (c) zero TODO/stub markers, (d) Enforce Script syntax sanity.
- [ ] M13: `Tools/F35_EFM_Verify/verify_physics.py` — 1:1 Python math mirror of the LUTs, aero panels, CG torque, F135 (+ STOVL if enabled), FBW CLAWs, and oleo gear. Must pass automated tests for: ISA accuracy, 60s stable 1G trim (140 kt approach, M0.85 @ 30k ft, M1.6 @ 40k ft), 50° high-AoA pull, asymmetric load roll moment, 4.5 m/s oleo drop test, and extreme-input zero-NaN fuzzing.
- [ ] M14: Fix loop — Run both Python verification scripts via shell. If ANY check fails, fix both the Enforce Script and the mirror math until both scripts exit 0 with 100% pass rate.

## COMPLETION GATE
Only conclude when:
1. All 14 items in `EFM_TRACKER.md` are `[x]`.
2. `python3 Tools/F35_EFM_Verify/audit_enforce.py` exits 0.
3. `python3 Tools/F35_EFM_Verify/verify_physics.py` exits 0.
4. You output a concise summary of verified flight envelope numbers (trim AoA/thrust at all 3 regimes, max G/AoA, drop-test convergence) and remaining Enfusion Workbench manual tuning points.
