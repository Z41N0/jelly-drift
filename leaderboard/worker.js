// Jelly Drift's online leaderboard: a Cloudflare Worker with a D1 database.
//
// The game sends one kind of request, a POST with a form-style body:
//   id       the player's secret random id (only a salted hash of it is stored)
//   name     the name to show, 2 to 10 letters, numbers or dashes
//   score    pearls collected, or 0 to only look at the board
//   seconds  how long that run lasted
//
// The reply is plain text so the game needs no JSON parser. The first line is "OK <rank>", with
// rank 0 for a player who isn't on the board yet. One line per place follows:
//   <rank> <score> <1 if this is the player asking, else 0> <name>
// A refused request gets one word instead: NAME, SCORE, SLOW or BAD.

const TOP = 10;
const MAX_SCORE = 100000;
const PEARLS_PER_SECOND = 1.5;     // the game offers about one a second at its fastest
const REQUESTS_PER_MINUTE = 40;

const BLOCKED = ["FUCK", "SHIT", "BITCH", "CUNT", "DICK", "COCK", "PUSSY", "NIGG", "FAGG", "SLUT",
  "WHORE", "PENIS", "VAGIN", "PORN", "RAPE", "NAZI", "HITLER", "CHUT", "BHENCH", "MADARCH", "GANDU",
  "RANDI", "LUND", "BHOSD"];

async function hash(salt, text) {
  const bytes = new TextEncoder().encode(salt + ":" + text);
  const digest = await crypto.subtle.digest("SHA-256", bytes);
  return Array.from(new Uint8Array(digest), (b) => b.toString(16).padStart(2, "0")).join("");
}

export function nameAllowed(name) {
  if (!/^[A-Z0-9-]{2,10}$/.test(name) || !/[A-Z0-9]/.test(name)) return false;
  const plain = name.replace(/-/g, "").replace(/0/g, "O").replace(/1/g, "I").replace(/3/g, "E")
    .replace(/4/g, "A").replace(/5/g, "S");
  return !BLOCKED.some((word) => plain.includes(word));
}

export function scoreAllowed(score, seconds) {
  return Number.isInteger(score) && score >= 0 && score <= MAX_SCORE
    && Number.isFinite(seconds) && seconds >= 0
    && score <= seconds * PEARLS_PER_SECOND + 2;
}

async function overLimit(env, request) {
  const minute = Math.floor(Date.now() / 60000);
  const who = await hash(env.SALT, request.headers.get("CF-Connecting-IP") ?? "");
  const row = await env.DB.prepare(
    `INSERT INTO requests (who, minute, hits) VALUES (?1, ?2, 1)
     ON CONFLICT (who, minute) DO UPDATE SET hits = hits + 1 RETURNING hits`).bind(who, minute).first();
  if (row.hits === 1) await env.DB.prepare("DELETE FROM requests WHERE minute < ?1").bind(minute - 5).run();
  return row.hits > REQUESTS_PER_MINUTE;
}

async function board(env, player) {
  const [top, mine] = await env.DB.batch([
    env.DB.prepare("SELECT player, name, best FROM players ORDER BY best DESC, reached ASC, player ASC LIMIT ?1").bind(TOP),
    env.DB.prepare(
      `SELECT 1 + (SELECT COUNT(*) FROM players p WHERE p.best > me.best
         OR (p.best = me.best AND (p.reached < me.reached
         OR (p.reached = me.reached AND p.player < me.player)))) AS rank
       FROM players me WHERE me.player = ?1`).bind(player),
  ]);
  const lines = top.results.map((r, i) => `${i + 1} ${r.best} ${r.player === player ? 1 : 0} ${r.name}`);
  return [`OK ${mine.results[0]?.rank ?? 0}`, ...lines].join("\n") + "\n";
}

async function answer(request, env) {
  const text = await request.text();
  if (text.length > 300) return [400, "BAD"];
  const form = new URLSearchParams(text);
  const id = form.get("id") ?? "";
  const name = form.get("name") ?? "";
  const score = Number(form.get("score") ?? 0);
  const seconds = Number(form.get("seconds") ?? 0);
  if (!/^[0-9a-f]{32}$/.test(id)) return [400, "BAD"];
  if (await overLimit(env, request)) return [429, "SLOW"];
  if (!nameAllowed(name)) return [400, "NAME"];
  if (!scoreAllowed(score, seconds)) return [400, "SCORE"];

  const player = await hash(env.SALT, id);
  if (score > 0) {
    await env.DB.prepare(
      `INSERT INTO players (player, name, best, reached) VALUES (?1, ?2, ?3, ?4)
       ON CONFLICT (player) DO UPDATE SET name = excluded.name,
         reached = CASE WHEN excluded.best > best THEN excluded.reached ELSE reached END,
         best = MAX(best, excluded.best)`).bind(player, name, score, Date.now()).run();
  } else {
    // only looking, but a new name still reaches the board
    await env.DB.prepare("UPDATE players SET name = ?2 WHERE player = ?1 AND name <> ?2").bind(player, name).run();
  }
  return [200, await board(env, player)];
}

export default {
  async fetch(request, env) {
    const origin = request.headers.get("Origin");
    const headers = { "Content-Type": "text/plain; charset=utf-8", "Cache-Control": "no-store", "Vary": "Origin" };
    // the Windows game sends no Origin; a web page has to be one of the game's own
    if (origin) {
      if (!env.ALLOWED_ORIGINS.split(",").includes(origin)) return new Response("BAD", { status: 403, headers });
      headers["Access-Control-Allow-Origin"] = origin;
    }
    if (request.method !== "POST") return new Response("BAD", { status: 405, headers });
    try {
      const [status, body] = await answer(request, env);
      return new Response(body, { status, headers });
    } catch (e) {
      console.error(e);
      return new Response("BUSY", { status: 500, headers });
    }
  },
};
