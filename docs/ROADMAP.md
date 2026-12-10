# Roadmap and acceptance criteria

| Phase | Deliverable | Exit criteria | Software status (evidence) |
|---|---|---|---|
| P0 | Foundation | Docs and protocol reviewed, repos initialized, blockers recorded | DONE except the commit gate: shared contracts identical, schemas validated by `tools/check_contracts.py`. No commit exists in either repo. |
| P1 | Hardware bring-up | Schematic/continuity, verified power and heater behavior, I2C scan and ADC identification, mapped channels, serial readings, supervised low-voltage actuator check only if approved | PARTIAL (software side): firmware builds with 15 host tests, profile v2 with evidence levels, both ADS1115 devices, per-ADC diagnostics, inert actuators. Physical verification BLOCKED. |
| P2 | Connectivity | Authenticated physical telemetry, reconnect, duplicate/stale/invalid tests | PARTIAL: backend ingest with device key, idempotency, websocket push and simulator are implemented and tested (25 backend tests). Firmware HTTP client NOT implemented. |
| P3 | Monitoring | Real readings and diagnostics; stale/offline visibly distinct from healthy | DONE: channel inspector (8 registers, 2 ADCs), per-ADC presence, stale/offline banners, response test with statistics and CSV, fault states surfaced. |
| P4 | Collection | Operator-labeled independent sessions, phase metadata, no automatic pseudo-labels | DONE: one open session per device, operator labels/phases, session list, samples tagged at ingest. |
| P5 | Datasets | Validation, exclusion of invalid/synthetic rows, export and immutable snapshots | DONE: per-session dataset list with counts and sources, CSV export with raw codes, statuses and hardware profile id. Synthetic rows excluded from training. |
| P6 | SVM | Session-grouped split/tuning, held-out metrics, saved complete pipeline | DONE: MinMaxScaler + SVC(rbf), session-grouped holdout, group-aware grid search, full pipeline stored. Honest holdout needs >= 3 sessions/class; score is nulled when impossible. |
| P7 | Registry | Model metadata, manual activation, rollback, profile/feature compatibility | DONE: registry stores labels, feature order, profile + mapping snapshot, dataset hash and source; activate/deactivate with compatibility enforcement. |
| P8 | Live detection | Reuse exact pipeline, no-model/stale/invalid tests, event history | PARTIAL: inference with no_model/stale/invalid_input gating, virtual ALARM/QUIET decision, event log. No long-run or UI automation yet. |
| P9 | Decision/actuation | Approved scenario mapping, fault policy, supervised bench test, audit and timeout | NOT IMPLEMENTED: actuation disabled (firmware flag 0, no backend route). |
| P10 | Research | Compare A/B/C on identical held-out sessions; independent realtime trials; report false alarms and missed detections | NOT STARTED: needs physical sessions. |
| P11 | Finalization | UI polish, clean setup instructions, regression tests, demo and report | PARTIAL: 7-tab UI verified in browser, LAN/startup docs, tests. Polish and demo remain. |

Never claim a phase passed without actual evidence. Keep unit/integration tests and real hardware checks separate.

Statuses above are software-only evidence. Anything involving heaters, sensors or
wiring stays BLOCKED until measured on the device; see docs/HARDWARE_MAPPING.md.

## Hybrid readiness and additional software (2026-12)

| Area | Status |
|---|---|
| Firmware HTTP client, buffering, backoff, TLS gating | implemented, 29 host tests, build clean, UNTESTED on device |
| DATABASE_URL + Alembic migration | verified on SQLite; PostgreSQL run PENDING |
| Model artifact storage abstraction + checksums | verified locally; Supabase backend UNTESTED |
| Supabase JWT (HS256) | verified with a signed token; JWKS path UNTESTED |
| Virtual alarm policy (versioned, state machine, ack) | implemented and tested; thresholds provisional |
| Retention: aggregate + prune monitoring only | implemented and tested; research samples protected |
| Telemetry soak (200 samples, ws, stale/recover) | verified locally |

## Supabase final configuration (2026-12)

| Area | Status |
|---|---|
| Modern API keys (publishable/secret) | implemented; startup rejects legacy service_role |
| JWKS-only auth, aud/iss/exp/sub enforced | implemented; verified with a locally signed token only |
| Session pooler 5432 | enforced by configuration check |
| RLS + Data API lockdown migration | added, verified on SQLite; PostgreSQL PENDING |
| Frontend Supabase auth (login, refresh, logout, WS frame) | implemented, 13 frontend tests, 6 Playwright checks |
| `.env` loaded only by scripts/run_backend.py | verified; placeholder values are refused |

## Supabase verification (2026-12-10)

Real project exercised: session pooler connect, migrations, RLS forced with zero
anon grants, storage roundtrip, JWKS ES256, magic-link token, full hybrid
workflow (sessions -> datasets -> SVM -> Supabase artifact -> activation ->
restart restore). Details in docs/SUPABASE_VERIFICATION.md. Frontend hybrid run
still needs VITE_SUPABASE_PUBLISHABLE_KEY.
