CREATE TABLE IF NOT EXISTS orders (
    sequence INTEGER PRIMARY KEY AUTOINCREMENT,
    id TEXT GENERATED ALWAYS AS ('ORD-' || (sequence + 1000)) STORED UNIQUE,
    student_name TEXT NOT NULL,
    title TEXT NOT NULL,
    type TEXT NOT NULL CHECK (type IN ('document', 'presentation', 'poster')),
    pages INTEGER NOT NULL CHECK (pages BETWEEN 1 AND 1000),
    copies INTEGER NOT NULL CHECK (copies BETWEEN 1 AND 100),
    urgent INTEGER NOT NULL CHECK (urgent IN (0, 1)),
    total_piastres INTEGER NOT NULL CHECK (total_piastres >= 0),
    status TEXT NOT NULL CHECK (status IN ('pending', 'printing', 'ready', 'completed')),
    created_at TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS order_services (
    order_id TEXT NOT NULL REFERENCES orders(id) ON DELETE CASCADE,
    position INTEGER NOT NULL CHECK (position >= 0),
    service TEXT NOT NULL CHECK (service IN ('color_printing', 'binding', 'lamination')),
    PRIMARY KEY (order_id, position),
    UNIQUE (order_id, service)
);
