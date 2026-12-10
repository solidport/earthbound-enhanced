// EarthBound Enhanced: the online game list.
//
// Hosts register their game here every 30 seconds; players fetch the list.
// Nothing about the games themselves passes through: players connect to
// the host directly. A game not heard from for 75 seconds drops off.
//
//   POST /register  {"name","host","version","port","players","max","local"}
//                   -> {"ok":true,"ip":"<your public address>","id":"..."}
//   POST /unregister {"id"}
//   GET  /list?version=0.9.0 -> {"games":[{"name","host","version","ip","port","players","max","local","age"}]}
//   GET  /ip        -> {"ip":"<your public address>"}
//
// One Durable Object keeps the whole list in memory (a list of a few
// hundred games at most), so the free plan's limits are never near.

const TTL_MS = 75_000;
const MAX_GAMES = 500;

function clean(s, max) {
  return String(s ?? "").replace(/[^\x20-\x7E]/g, "").slice(0, max).trim();
}
function json(obj, status = 200) {
  return new Response(JSON.stringify(obj), {
    status,
    headers: { "content-type": "application/json", "cache-control": "no-store" },
  });
}

export class Lobby {
  constructor(state) {
    this.games = new Map(); // id -> game
  }
  prune(now) {
    for (const [id, g] of this.games) if (now - g.seen > TTL_MS) this.games.delete(id);
  }
  async fetch(req) {
    const url = new URL(req.url);
    const ip = req.headers.get("cf-connecting-ip") || "";
    const now = Date.now();
    this.prune(now);
    if (url.pathname === "/ip") return json({ ip });
    if (url.pathname === "/list" && req.method === "GET") {
      const want = clean(url.searchParams.get("version"), 15);
      const games = [];
      for (const g of this.games.values())
        if (!want || g.version === want)
          games.push({ name: g.name, host: g.host, version: g.version, ip: g.ip, port: g.port,
                       players: g.players, max: g.max, local: g.ip === ip ? g.local : "", age: Math.round((now - g.seen) / 1000) });
      games.sort((a, b) => b.players - a.players || a.name.localeCompare(b.name));
      return json({ games: games.slice(0, 100) });
    }
    if (req.method !== "POST") return json({ error: "not found" }, 404);
    let body;
    try { body = await req.json(); } catch { return json({ error: "bad body" }, 400); }
    if (url.pathname === "/register") {
      const port = Number(body.port) | 0, players = Number(body.players) | 0, max = Number(body.max) | 0;
      if (!ip || port < 1 || port > 65535 || max < 2 || max > 16 || players < 1 || players > max)
        return json({ error: "bad game" }, 400);
      let id = clean(body.id, 32);
      if (!id || !this.games.has(id)) {
        if (this.games.size >= MAX_GAMES) return json({ error: "list full" }, 503);
        id = crypto.randomUUID().replace(/-/g, "").slice(0, 24);
      } else if (this.games.get(id).ip !== ip) return json({ error: "not yours" }, 403);
      this.games.set(id, {
        name: clean(body.name, 24) || "A game", host: clean(body.host, 16) || "Player",
        version: clean(body.version, 15), ip, port, players, max,
        local: clean(body.local, 15), seen: now,
      });
      return json({ ok: true, ip, id });
    }
    if (url.pathname === "/unregister") {
      const id = clean(body.id, 32), g = this.games.get(id);
      if (g && g.ip === ip) this.games.delete(id);
      return json({ ok: true });
    }
    return json({ error: "not found" }, 404);
  }
}

export default {
  async fetch(req, env) {
    const stub = env.LOBBY.get(env.LOBBY.idFromName("main"));
    return stub.fetch(req);
  },
};
