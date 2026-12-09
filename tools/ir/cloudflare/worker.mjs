import { timingSafeEqual } from "node:crypto";

const encoder = new TextEncoder();
const tokenPattern = /^[0-9a-f]{64}$/;
const aliasPattern = /^[a-z0-9_]{3,24}$/;
const ttl = 86400;
const json = (data, status = 200, headers = {}) => Response.json(data, {
    status, headers: { "Cache-Control": "no-store", "X-Content-Type-Options": "nosniff", ...headers }
});
const error = (status, message) => json({ error: message }, status,
    status === 429 ? { "Retry-After": "60" } : {});

const hex = bytes => Array.from(new Uint8Array(bytes), byte => byte.toString(16).padStart(2, "0")).join("");
const unhex = value => Uint8Array.from(value.match(/../g), pair => parseInt(pair, 16));
const random = size => hex(crypto.getRandomValues(new Uint8Array(size)));
const digest = async value => hex(await crypto.subtle.digest("SHA-256", encoder.encode(value)));
const allowed = async (binding, key) => (await binding.limit({ key })).success;

async function passwordHash(password, salt, pepper) {
    const key = await crypto.subtle.importKey("raw", unhex(pepper),
        { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
    const material = await crypto.subtle.sign("HMAC", key, encoder.encode(password));
    const base = await crypto.subtle.importKey("raw", material, "PBKDF2", false, ["deriveBits"]);
    return hex(await crypto.subtle.deriveBits({
        name: "PBKDF2", hash: "SHA-256", salt: unhex(salt), iterations: 100000
    }, base, 256));
}

async function body(request) {
    if (request.headers.get("Content-Type")?.split(";")[0].trim() !== "application/json" || !request.body)
        return null;
    const reader = request.body.getReader();
    const bytes = new Uint8Array(4096);
    let length = 0;
    try {
        for (;;) {
            const { value, done } = await reader.read();
            if (done) break;
            if (length + value.length > bytes.length) {
                await reader.cancel();
                return null;
            }
            bytes.set(value, length);
            length += value.length;
        }
        const value = JSON.parse(new TextDecoder("utf-8", { fatal: true }).decode(bytes.subarray(0, length)));
        return value && typeof value === "object" && !Array.isArray(value) ? value : null;
    } catch {
        return null;
    } finally {
        reader.releaseLock();
    }
}

async function account(request, env, ip, register, now) {
    if (!await allowed(env.AUTH_LIMIT, "ip:" + ip)) return error(429, "rate_limited");
    const data = await body(request);
    if (typeof data?.alias !== "string" || !aliasPattern.test(data.alias) ||
        typeof data.password !== "string" || [...data.password].length < 15 ||
        encoder.encode(data.password).length > 256) return error(400, "invalid_credentials");
    if (!await allowed(env.AUTH_LIMIT, "alias:" + data.alias)) return error(429, "rate_limited");
    if (!tokenPattern.test(env.PASSWORD_PEPPER ?? "")) return error(503, "auth_unavailable");

    const db = env.DB;
    const user = await db.prepare("SELECT * FROM ir_users WHERE alias = ?").bind(data.alias).first();
    if (register && user) return error(409, "alias_taken");
    const salt = user?.salt ?? random(16);
    const hash = await passwordHash(data.password, salt, env.PASSWORD_PEPPER);
    if (!register && (!timingSafeEqual(unhex(hash), unhex(user?.password_hash ?? "00".repeat(32))) || !user))
        return error(401, "invalid_credentials");

    const token = random(32);
    const tokenHash = await digest(token);
    const expires = now + ttl;
    const session = db.prepare(`INSERT INTO ir_sessions(token_hash,user_id,expires_at)
        SELECT ?,id,? FROM ir_users WHERE alias=?`).bind(tokenHash, expires, data.alias);
    const cleanup = db.prepare(`DELETE FROM ir_sessions WHERE token_hash IN
        (SELECT token_hash FROM ir_sessions WHERE expires_at <= ? ORDER BY expires_at LIMIT 16)`).bind(now);
    if (register) {
        try {
            await db.batch([db.prepare("INSERT INTO ir_users(alias,salt,password_hash) VALUES(?,?,?)")
                .bind(data.alias, salt, hash), session, cleanup]);
        } catch (cause) {
            if (await db.prepare("SELECT id FROM ir_users WHERE alias=?").bind(data.alias).first())
                return error(409, "alias_taken");
            throw cause;
        }
    } else {
        await db.batch([session, cleanup]);
    }
    return json({ token, expires_at: expires });
}

async function leaderboard(db, chart, user) {
    const fields = "u.alias,b.ex_score,b.accuracy_score,b.lamp,b.combo";
    const [top, own] = await db.batch([
        db.prepare(`SELECT ${fields} FROM ir_bests b JOIN ir_users u ON u.id=b.user_id
            WHERE b.chart_hash=? ORDER BY b.ex_score DESC,b.accuracy_score DESC,b.user_id LIMIT 20`).bind(chart),
        db.prepare(`SELECT ${fields}, 1+(SELECT count(*) FROM ir_bests h
            WHERE h.chart_hash=b.chart_hash AND h.ex_score>b.ex_score) AS rank
            FROM ir_bests b JOIN ir_users u ON u.id=b.user_id WHERE b.chart_hash=? AND b.user_id=?`).bind(chart,user)
    ]);
    let rank = 0;
    const rows = top.results.map((row, index) => {
        if (index === 0 || top.results[index - 1].ex_score !== row.ex_score) rank = index + 1;
        return { ...row, rank };
    });
    return json({ top: rows, own: own.results[0] ?? null });
}

const integer = (value, min, max) => Number.isInteger(value) && value >= min && value <= max;

// Automatic chart registration: the server hashes the chart file itself and asks BMS-IR, then BMS Search, for its note count.
const defaultChartSource = "https://www.bms-ir.org/new/api/v1/public/chart.json";
const defaultSearchSource = "https://api.bmssearch.net/v1/patterns/sha256";
const negativeTtl = { not_found: 86400, notes_mismatch: 604800 };
const setting = (value, fallback) => integer(Number(value), 1, 1e9) ? Number(value) : fallback;

async function readBytes(stream, limit) {
    const reader = stream.getReader();
    const bytes = new Uint8Array(limit);
    let length = 0;
    try {
        for (;;) {
            const { value, done } = await reader.read();
            if (done) return bytes.subarray(0, length);
            if (length + value.length > limit) {
                await reader.cancel();
                return null;
            }
            bytes.set(value, length);
            length += value.length;
        }
    } finally {
        reader.releaseLock();
    }
}

// The status and JSON body of an outside service's answer; null when it cannot be read.
async function fetchJson(url) {
    try {
        const response = await fetch(url, {
            headers: { Accept: "application/json", "User-Agent": "Soluthm-IR/1.0" },
            redirect: "manual", signal: AbortSignal.timeout(3000) // a redirect is a 3xx, which is not ok
        });
        if (!response.body) return null;
        const bytes = await readBytes(response.body, 65536);
        if (!bytes) return null;
        return { status: response.status, data: JSON.parse(new TextDecoder("utf-8", { fatal: true }).decode(bytes)) };
    } catch {
        return null;
    }
}

// BMS Search answers by SHA-256 and repeats both file hashes, so the answer must be for this very file.
// { found: false }, { found: true, notes }, or null when it could not give a usable answer.
async function searchNotes(env, hash, md5) {
    const answer = await fetchJson(`${env.SEARCH_SOURCE_URL || defaultSearchSource}/${hash}`);
    if (!answer) return null;
    if (answer.status === 404) return answer.data?.message === "Not Found" ? { found: false } : null;
    const { data } = answer;
    if (answer.status !== 200 || String(data?.file?.hashSha256).toLowerCase() !== hash ||
        String(data.file.hashMd5).toLowerCase() !== md5 || !integer(data.totalNotes, 1, 1000000)) return null;
    return { found: true, notes: data.totalNotes };
}

// BMS-IR first, then BMS Search. { found: false } only when both answered that they do not know the chart;
// null when one could not answer and the other did not find it.
async function sourceNotes(env, hash, md5) {
    const first = await irNotes(env, md5);
    if (first?.found) return { ...first, by: "bms-ir" };
    const second = await searchNotes(env, hash, md5);
    if (second?.found) return { ...second, by: "bms-search" };
    return first && second ? { found: false } : null;
}

// { found: false }, { found: true, notes }, or null when BMS-IR could not give a usable answer.
async function irNotes(env, md5) {
    try {
        const url = new URL(env.CHART_SOURCE_URL || defaultChartSource);
        url.searchParams.set("md5", md5);
        const answer = await fetchJson(url);
        if (answer?.status !== 200) return null;
        const data = answer.data;
        const chart = data?.charts?.[0];
        if (data?.ok !== true || data.schema_version !== 1 || data.charts.length !== 1 ||
            String(chart?.md5).toLowerCase() !== md5) return null;
        if (chart.found === false) return { found: false };
        return chart.found === true && integer(chart.notes, 1, 1000000) ? { found: true, notes: chart.notes } : null;
    } catch {
        return null;
    }
}

const takeLookup = async (db, id, day, limit) => await db.prepare(`INSERT INTO ir_chart_quota(user_id,day,lookups)
    VALUES(?,?,1) ON CONFLICT(user_id,day) DO UPDATE SET lookups=lookups+1 WHERE lookups<? RETURNING lookups`)
    .bind(id, day, limit).first() !== null;
const returnLookup = (db, id, day) => db.prepare(
    "UPDATE ir_chart_quota SET lookups=lookups-1 WHERE user_id=? AND day=? AND lookups>0").bind(id, day);

async function registerChart(request, env, user, hash, notes, now) {
    if (!env.LOOKUP_LIMIT) return error(503, "auto_registration_unavailable");
    if (notes > 1000000) return error(400, "invalid_notes");
    if (!await allowed(env.LOOKUP_LIMIT, String(user))) return error(429, "rate_limited");
    if (request.headers.get("Content-Type")?.split(";")[0].trim() !== "application/octet-stream" || !request.body)
        return error(400, "invalid_chart");
    const limit = setting(env.MAX_CHART_BYTES, 262144);
    if (Number(request.headers.get("Content-Length")) > limit) return error(413, "chart_too_large");
    const bytes = await readBytes(request.body, limit);
    if (!bytes) return error(413, "chart_too_large");
    if (!bytes.length) return error(400, "invalid_chart");

    if (hex(await crypto.subtle.digest("SHA-256", bytes)) !== hash) return error(400, "file_mismatch");
    const md5 = hex(await crypto.subtle.digest("MD5", bytes));
    const db = env.DB;
    const registered = row => json({ registered: true, source: row.verified_by ?? row.source, notes: row.notes });

    const known = await db.prepare("SELECT notes,source,verified_by FROM ir_charts WHERE chart_hash=?").bind(hash).first();
    if (known) return known.notes === notes ? registered(known) : error(409, "notes_conflict");

    const cached = await db.prepare("SELECT notes,outcome,checked_at FROM ir_chart_requests WHERE chart_hash=?")
        .bind(hash).first();
    if (cached && cached.notes === notes && now - cached.checked_at < negativeTtl[cached.outcome]) {
        await db.prepare("UPDATE ir_chart_requests SET requests=requests+1 WHERE chart_hash=?").bind(hash).run();
        return cached.outcome === "not_found" ? error(404, "chart_unknown") : error(409, "notes_mismatch");
    }

    const day = Math.floor(now / 86400);
    if (!await takeLookup(db, user, day, setting(env.QUOTA_USER, 30))) return error(429, "quota_exceeded");
    if (!await takeLookup(db, 0, day, setting(env.QUOTA_GLOBAL, 2000))) {
        await returnLookup(db, user, day).run();
        return error(429, "quota_exceeded");
    }
    await db.prepare(`DELETE FROM ir_chart_quota WHERE rowid IN
        (SELECT rowid FROM ir_chart_quota WHERE day<? LIMIT 16)`).bind(day).run();

    const external = await sourceNotes(env, hash, md5);
    if (!external) { // a source could not answer: nothing is remembered and the lookup is not charged
        await db.batch([returnLookup(db, user, day), returnLookup(db, 0, day)]);
        return error(503, "retry_later");
    }
    if (!external.found || external.notes !== notes) {
        await db.prepare(`INSERT INTO ir_chart_requests(chart_hash,notes,md5,outcome,external_notes,requests,first_at,checked_at)
            VALUES(?,?,?,?,?,1,?,?) ON CONFLICT(chart_hash) DO UPDATE SET notes=excluded.notes,md5=excluded.md5,
            outcome=excluded.outcome,external_notes=excluded.external_notes,requests=requests+1,checked_at=excluded.checked_at`)
            .bind(hash, notes, md5, external.found ? "notes_mismatch" : "not_found",
                external.found ? external.notes : null, now, now).run();
        return external.found ? error(409, "notes_mismatch") : error(404, "chart_unknown");
    }
    await db.batch([
        db.prepare(`INSERT OR IGNORE INTO ir_charts(chart_hash,notes,source,md5,registered_at,verified_by)
            VALUES(?,?,'bms-ir',?,?,?)`).bind(hash, notes, md5, now, external.by),
        db.prepare("DELETE FROM ir_chart_requests WHERE chart_hash=?").bind(hash)
    ]);
    const stored = await db.prepare("SELECT notes,source,verified_by FROM ir_charts WHERE chart_hash=?").bind(hash).first();
    return stored?.notes === notes ? registered(stored) : error(409, "notes_conflict");
}

function validatePlay(data, notes, comboLimit) {
    const units = data?.units;
    if (!Array.isArray(units) || units.length !== 5 || !units.every(n => integer(n, 0, 2 * notes)) ||
        typeof data.attempt !== "string" || !/^[0-9a-f]{32}$/.test(data.attempt) ||
        !integer(data.lamp, 1, 8) || !integer(data.combo, 0, comboLimit)) return null;
    const [perfect, great, good, bad, poor] = units;
    const total = perfect + great + good + bad + poor;
    if (total > 2 * notes || (data.lamp > 1 && total !== 2 * notes) ||
        (data.lamp >= 7 && (bad || poor || data.combo < notes)) ||
        (data.lamp === 8 && (great || good))) return null;
    const ex = Math.floor((2 * perfect + great) / 2);
    const accuracy = Math.floor((100 * perfect + 80 * great + 50 * good) * 10000 / (2 * notes));
    if (data.ex_score !== ex || data.accuracy_score !== accuracy) return null;
    return { ex, accuracy };
}

async function handle(request, env) {
    const { pathname, searchParams } = new URL(request.url);
    const method = request.method;
    const ip = request.headers.get("CF-Connecting-IP") ?? "local";
    if (!await allowed(env.REQUEST_LIMIT, ip)) return error(429, "rate_limited");
    const now = Math.floor(Date.now() / 1000);
    if (method === "POST" && ["/v2/register", "/v2/login"].includes(pathname))
        return account(request, env, ip, pathname === "/v2/register", now);

    const chartRoute = /^\/v2\/(leaderboard|history|rivals)\/([0-9a-f]{64})\/([1-9][0-9]{0,6})$/.exec(pathname);
    const rivalRoute = /^\/v2\/rivals\/([a-z0-9_]{3,24})$/.exec(pathname);
    const registerRoute = method === "PUT" ? /^\/v2\/charts\/([0-9a-f]{64})\/([1-9][0-9]{0,6})$/.exec(pathname) : null;
    const logout = method === "POST" && pathname === "/v2/logout";
    if (!chartRoute && !rivalRoute && !registerRoute && !logout) return error(404, "unknown_route");

    const match = /^Bearer ([0-9a-f]{64})$/.exec(request.headers.get("Authorization") ?? "");
    if (!match) return error(401, "session_required");
    const db = env.DB;
    const tokenHash = await digest(match[1]);
    const session = await db.prepare("SELECT user_id FROM ir_sessions WHERE token_hash=? AND expires_at>?")
        .bind(tokenHash, now).first();
    if (!session) return error(401, "session_required");
    const user = session.user_id;
    if (method !== "GET" && !await allowed(env.WRITE_LIMIT, String(user))) return error(429, "rate_limited");

    if (logout) {
        await db.prepare("DELETE FROM ir_sessions WHERE token_hash=?").bind(tokenHash).run();
        return json({});
    }

    if (registerRoute) return registerChart(request, env, user, registerRoute[1], Number(registerRoute[2]), now);

    if (rivalRoute) {
        const alias = rivalRoute[1];
        const rival = await db.prepare("SELECT id FROM ir_users WHERE alias=?").bind(alias).first();
        if (!rival || rival.id === user) return error(400, "invalid_rival");
        if (method === "PUT") {
            const result = await db.prepare(`INSERT INTO ir_rivals(user_id,rival_id)
                SELECT ?,? WHERE (SELECT count(*) FROM ir_rivals WHERE user_id=?) < 20
                ON CONFLICT DO NOTHING`).bind(user,rival.id,user).run();
            if (!result.meta.changes && !await db.prepare("SELECT 1 FROM ir_rivals WHERE user_id=? AND rival_id=?")
                .bind(user,rival.id).first()) return error(409, "rival_limit");
        } else if (method === "DELETE") {
            await db.prepare("DELETE FROM ir_rivals WHERE user_id=? AND rival_id=?").bind(user,rival.id).run();
        } else return error(405, "invalid_method");
        return json({});
    }

    const [, route, chart, noteText] = chartRoute;
    const notes = Number(noteText);
    if (notes > 1000000) return error(400, "invalid_notes");
    const catalog = await db.prepare("SELECT notes,coalesce(combo_limit,notes) AS combo_limit FROM ir_charts WHERE chart_hash=?")
        .bind(chart).first();
    if (catalog && catalog.notes !== notes) return error(400, "invalid_notes");
    if (!catalog && method !== "GET") return error(422, "chart_not_registered");

    if (route === "leaderboard") {
        if (method === "POST") {
            const data = await body(request);
            const score = validatePlay(data, notes, catalog.combo_limit);
            if (!score) return error(400, "invalid_play");
            const result = await db.prepare(`INSERT INTO ir_plays(user_id,chart_hash,attempt,ex_score,accuracy_score,lamp,combo,played_at)
                VALUES(?,?,?,?,?,?,?,?) ON CONFLICT(user_id,attempt) DO NOTHING`)
                .bind(user,chart,data.attempt,score.ex,score.accuracy,data.lamp,data.combo,now).run();
            if (!result.meta.changes) {
                const prior = await db.prepare(`SELECT 1 FROM ir_plays WHERE user_id=? AND attempt=? AND chart_hash=?
                    AND ex_score=? AND accuracy_score=? AND lamp=? AND combo=?`)
                    .bind(user,data.attempt,chart,score.ex,score.accuracy,data.lamp,data.combo).first();
                if (!prior) return error(409, "attempt_conflict");
            }
        } else if (method !== "GET") return error(405, "invalid_method");
        return leaderboard(db, chart, user);
    }

    if (method !== "GET") return error(405, "invalid_method");
    if (route === "rivals") {
        const { results } = await db.prepare(`SELECT u.alias,b.ex_score,b.accuracy_score,b.lamp,b.combo
            FROM ir_rivals r JOIN ir_users u ON u.id=r.rival_id
            LEFT JOIN ir_bests b ON b.user_id=r.rival_id AND b.chart_hash=?
            WHERE r.user_id=? ORDER BY b.ex_score DESC,u.alias LIMIT 20`).bind(chart,user).all();
        const own = await db.prepare("SELECT ex_score,accuracy_score,lamp,combo FROM ir_bests WHERE chart_hash=? AND user_id=?")
            .bind(chart,user).first();
        return json({ rivals: results, own });
    }

    const before = searchParams.get("before");
    if (before !== null && (!/^[1-9][0-9]*$/.test(before) || !Number.isSafeInteger(Number(before))))
        return error(400, "invalid_cursor");
    const { results } = await db.prepare(`SELECT id,ex_score,accuracy_score,lamp,combo,played_at,
        datetime(played_at,'unixepoch') AS played_at_utc
        FROM ir_plays WHERE user_id=? AND chart_hash=? AND id<? ORDER BY id DESC LIMIT 21`)
        .bind(user,chart,before === null ? Number.MAX_SAFE_INTEGER : Number(before)).all();
    const more = results.length === 21;
    if (more) results.pop();
    return json({ plays: results, next_before: more ? results.at(-1).id : null });
}

export default {
    async fetch(request, env) {
        try {
            return await handle(request, env);
        } catch {
            return error(503, "service_unavailable");
        }
    }
};
