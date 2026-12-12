CREATE TABLE pattern_monitor_counters (
    pattern INTEGER PRIMARY KEY CHECK (pattern BETWEEN 0 AND 4),
    executions INTEGER NOT NULL DEFAULT 0 CHECK (executions >= 0)
);
INSERT INTO pattern_monitor_counters(pattern) VALUES (0), (1), (2), (3), (4);

CREATE TABLE pattern_monitor_events (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    pattern INTEGER NOT NULL REFERENCES pattern_monitor_counters(pattern),
    class_name TEXT NOT NULL,
    operation TEXT NOT NULL,
    description TEXT NOT NULL,
    timestamp TEXT NOT NULL,
    campus_id TEXT NOT NULL,
    order_id TEXT NOT NULL,
    previous_strategy TEXT NOT NULL,
    strategy TEXT NOT NULL,
    pending_count INTEGER NOT NULL
);
CREATE INDEX pattern_monitor_events_pattern_id ON pattern_monitor_events(pattern, id DESC);

CREATE TABLE pattern_monitor_queue_state (
    campus_id TEXT NOT NULL REFERENCES campuses(id),
    strategy TEXT NOT NULL CHECK (strategy IN ('fifo','sjf','urgent_first')),
    pending_count INTEGER NOT NULL CHECK (pending_count > 0),
    signature TEXT NOT NULL,
    PRIMARY KEY (campus_id, strategy)
);

PRAGMA user_version = 3;
