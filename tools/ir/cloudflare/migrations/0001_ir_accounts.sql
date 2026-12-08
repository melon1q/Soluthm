CREATE TABLE ir_users (
    id INTEGER PRIMARY KEY,
    alias TEXT NOT NULL UNIQUE,
    salt TEXT NOT NULL,
    password_hash TEXT NOT NULL
) STRICT;

CREATE TABLE ir_sessions (
    token_hash TEXT PRIMARY KEY NOT NULL,
    user_id INTEGER NOT NULL REFERENCES ir_users(id),
    expires_at INTEGER NOT NULL
) STRICT;
CREATE INDEX ir_session_expiry ON ir_sessions(expires_at);

CREATE TABLE ir_charts (
    chart_hash TEXT PRIMARY KEY NOT NULL CHECK(length(chart_hash) = 64 AND chart_hash NOT GLOB '*[^0-9a-f]*'),
    notes INTEGER NOT NULL CHECK(notes BETWEEN 1 AND 1000000),
    combo_limit INTEGER CHECK(combo_limit BETWEEN notes AND 10000000)
) STRICT;

CREATE TABLE ir_plays (
    id INTEGER PRIMARY KEY,
    user_id INTEGER NOT NULL REFERENCES ir_users(id),
    chart_hash TEXT NOT NULL REFERENCES ir_charts(chart_hash),
    attempt TEXT NOT NULL,
    ex_score INTEGER NOT NULL,
    accuracy_score INTEGER NOT NULL,
    lamp INTEGER NOT NULL,
    combo INTEGER NOT NULL,
    played_at INTEGER NOT NULL,
    UNIQUE(user_id, attempt)
) STRICT;
CREATE INDEX ir_history ON ir_plays(user_id, chart_hash, id DESC);

CREATE TABLE ir_bests (
    chart_hash TEXT NOT NULL REFERENCES ir_charts(chart_hash),
    user_id INTEGER NOT NULL REFERENCES ir_users(id),
    ex_score INTEGER NOT NULL,
    accuracy_score INTEGER NOT NULL,
    lamp INTEGER NOT NULL,
    combo INTEGER NOT NULL,
    PRIMARY KEY(chart_hash, user_id)
) STRICT;
CREATE INDEX ir_ranking ON ir_bests(chart_hash, ex_score DESC, accuracy_score DESC, user_id);

CREATE TRIGGER ir_update_best AFTER INSERT ON ir_plays
BEGIN
    INSERT INTO ir_bests(chart_hash,user_id,ex_score,accuracy_score,lamp,combo)
    VALUES(NEW.chart_hash,NEW.user_id,NEW.ex_score,NEW.accuracy_score,NEW.lamp,NEW.combo)
    ON CONFLICT(chart_hash,user_id) DO UPDATE SET
        accuracy_score = CASE
            WHEN excluded.ex_score > ex_score THEN excluded.accuracy_score
            WHEN excluded.ex_score = ex_score THEN max(accuracy_score, excluded.accuracy_score)
            ELSE accuracy_score END,
        ex_score = max(excluded.ex_score,ex_score),
        lamp = max(excluded.lamp,lamp),
        combo = max(excluded.combo,combo);
END;

CREATE TABLE ir_rivals (
    user_id INTEGER NOT NULL REFERENCES ir_users(id),
    rival_id INTEGER NOT NULL REFERENCES ir_users(id),
    PRIMARY KEY(user_id,rival_id),
    CHECK(user_id != rival_id)
) STRICT;
