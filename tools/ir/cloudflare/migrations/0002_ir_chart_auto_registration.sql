ALTER TABLE ir_charts ADD COLUMN source TEXT NOT NULL DEFAULT 'operator' CHECK(source IN ('operator','bms-ir'));
ALTER TABLE ir_charts ADD COLUMN md5 TEXT;
ALTER TABLE ir_charts ADD COLUMN registered_at INTEGER;

-- Charts the server could not register by itself. It remembers the answer for a while and doubles as the
-- operator's list of requested charts.
CREATE TABLE ir_chart_requests (
    chart_hash TEXT PRIMARY KEY NOT NULL CHECK(length(chart_hash) = 64 AND chart_hash NOT GLOB '*[^0-9a-f]*'),
    notes INTEGER NOT NULL,
    md5 TEXT NOT NULL,
    outcome TEXT NOT NULL CHECK(outcome IN ('not_found','notes_mismatch')),
    external_notes INTEGER,
    requests INTEGER NOT NULL DEFAULT 1,
    first_at INTEGER NOT NULL,
    checked_at INTEGER NOT NULL
) STRICT;

-- Lookups of an outside source per UTC day. user_id 0 is the limit for everyone together.
CREATE TABLE ir_chart_quota (
    user_id INTEGER NOT NULL,
    day INTEGER NOT NULL,
    lookups INTEGER NOT NULL,
    PRIMARY KEY(user_id, day)
) STRICT;
CREATE INDEX ir_chart_quota_day ON ir_chart_quota(day);
