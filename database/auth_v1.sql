CREATE TABLE campuses (
    id TEXT PRIMARY KEY,
    name TEXT NOT NULL,
    location TEXT NOT NULL
);
CREATE TABLE faculties (
    id TEXT PRIMARY KEY,
    campus_id TEXT NOT NULL REFERENCES campuses(id),
    name TEXT NOT NULL,
    UNIQUE (id, campus_id)
);
CREATE TABLE users (
    id INTEGER PRIMARY KEY,
    full_name TEXT NOT NULL,
    student_id TEXT UNIQUE,
    username TEXT NOT NULL COLLATE NOCASE UNIQUE,
    email TEXT NOT NULL COLLATE NOCASE UNIQUE,
    password_hash TEXT NOT NULL CHECK(length(password_hash) = 64),
    password_salt TEXT NOT NULL CHECK(length(password_salt) = 32),
    password_iterations INTEGER NOT NULL CHECK(password_iterations >= 600000),
    role TEXT NOT NULL CHECK(role IN ('student', 'admin')),
    campus_id TEXT REFERENCES campuses(id),
    faculty_id TEXT,
    created_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%SZ','now')),
    FOREIGN KEY (faculty_id, campus_id) REFERENCES faculties(id, campus_id),
    CHECK ((role = 'student' AND student_id IS NOT NULL AND campus_id IS NOT NULL AND faculty_id IS NOT NULL)
        OR (role = 'admin' AND student_id IS NULL AND campus_id IS NULL AND faculty_id IS NULL))
);
CREATE TABLE sessions (
    token_hash TEXT PRIMARY KEY CHECK(length(token_hash) = 64),
    user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    expires_at INTEGER NOT NULL
);
CREATE INDEX sessions_expiry ON sessions(expires_at);
ALTER TABLE orders ADD COLUMN student_user_id INTEGER REFERENCES users(id);
ALTER TABLE orders ADD COLUMN campus_id TEXT REFERENCES campuses(id);
ALTER TABLE orders ADD COLUMN faculty_id TEXT REFERENCES faculties(id);
CREATE INDEX orders_student_owner ON orders(student_user_id, sequence);

INSERT INTO campuses VALUES
    ('heliopolis','Heliopolis Campus','Gesr El Suez'),
    ('nasr_city','Nasr City Campus','10th District, Nasr City');
INSERT INTO faculties VALUES
    ('engineering','heliopolis','Engineering and Technology'),
    ('economics','heliopolis','Economics and International Trade'),
    ('physical_therapy','heliopolis','Physical Therapy'),
    ('pharmacy','heliopolis','Pharmacy and Drug Technology'),
    ('computers','nasr_city','Computers and Information Systems'),
    ('arts','nasr_city','Arts and Design'),
    ('veterinary','nasr_city','Veterinary Medicine'),
    ('mass_communication','nasr_city','Mass Communication'),
    ('literary_studies','nasr_city','Literary Studies'),
    ('law','nasr_city','Law'),
    ('humanities','nasr_city','Humanities');
-- Nursing remains pending until its campus assignment is confirmed.
PRAGMA user_version = 1;
