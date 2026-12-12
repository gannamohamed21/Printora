ALTER TABLE users ADD COLUMN active INTEGER NOT NULL DEFAULT 1 CHECK(active IN (0,1));
CREATE TABLE campus_strategies (
    campus_id TEXT PRIMARY KEY REFERENCES campuses(id),
    strategy TEXT NOT NULL CHECK(strategy IN ('fifo','sjf','urgent_first'))
);
INSERT INTO campus_strategies SELECT id,'fifo' FROM campuses;
CREATE TABLE student_notifications (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    order_id TEXT NOT NULL REFERENCES orders(id) ON DELETE CASCADE,
    status TEXT NOT NULL,
    message TEXT NOT NULL,
    read INTEGER NOT NULL DEFAULT 0 CHECK(read IN (0,1)),
    created_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%SZ','now')),
    UNIQUE(order_id,status)
);
CREATE INDEX student_notifications_owner ON student_notifications(user_id,id);
PRAGMA user_version = 2;
