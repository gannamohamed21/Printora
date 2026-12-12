# SQLite migrations

Printora opens the database selected at launch. The default is `database/printora.db`. On a new installation the order repository applies `database/schema.sql` before the account repository applies the versioned migrations. On startup and administrator provisioning, the account repository runs any pending migrations together in a SQLite transaction.

| Version | Source | Changes |
|---|---|---|
| 0 | `database/schema.sql` | Orders and selected print services. |
| 1 | `database/auth_v1.sql` | Accounts, sessions, campuses, faculties, and order ownership references. |
| 2 | `database/campus_v2.sql` | Account activity, campus strategies, and student notifications. |
| 3 | `database/monitor_v3.sql` | Persistent pattern events, five cumulative counters, and per-campus strategy checkpoints. |

## Version 3 upgrade

Before upgrading an existing installation, stop Printora and make a SQLite backup outside the repository. Use SQLite's backup API or an offline copy of the closed database. Keep the original database and every backup private. Launch the updated build using the same database path. A database at version 2 receives three new tables and an index, then its `user_version` advances to 3. Earlier databases apply the earlier migrations first. The upgrade preserves account, order, strategy, and notification records. Do not launch an older executable against the upgraded database.

## Monitor storage

- `pattern_monitor_events` stores the latest 200 actual events. The monitor returns newest first by event ID. The `(pattern, id)` index supports filtering.
- `pattern_monitor_counters` contains five rows. Event pruning does not subtract from the cumulative counters.
- `pattern_monitor_queue_state` stores a checkpoint per observed campus and strategy. It prevents logging an unchanged schedule repeatedly, including after a restart.
- On an existing database, the new tables initially contain no events and all counters start at zero. The prior in-memory implementation provided no complete recoverable event log. Nothing is reconstructed from screenshots or order records.
- Event rows, counter increments, pruning, and any associated queue checkpoint update commit together. If monitor storage fails, business operations retain their existing success or failure behavior.

The Admin interface excludes pre-account orders from history, queues, statistics, analytics, and status actions. The migration does not delete existing rows. Inspect ownership and back up the database before any separate data cleanup.

