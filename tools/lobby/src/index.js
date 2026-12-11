// EarthBound Enhanced: the online game list.
//
// Hosts register their game here every 60 seconds; players fetch the list.
// Nothing about the games themselves passes through: players connect to
// the host directly. A game not heard from for 150 seconds drops off.
//
//   POST /register  {"name","host","version","port","players","max","local","relay","open"}
//                   -> {"ok":true,"ip":"<your public address>","id":"..."}
//   POST /unregister {"id"}
//   GET  /list?version=0.9.0 -> {"games":[{"name","host","version","ip","port","players","max","local","relay","open","age"}]}
//                   (relay: the game's room on the internet relay, tools/relay, "" none)
//   GET  /ip        -> {"ip":"<your public address>"}
//
// One Durable Object keeps the list, in its storage as well as in memory:
// Cloudflare sends an object to sleep when nobody has asked for a while,
// and the list must still be there when it wakes. A few hundred games at
// most, so the free plan's limits are never near.
//
// A game's id (random, known only to its host) is what lets a host update
// or remove its game; its address may change between heartbeats (some
// home connections go out through a different address each time).

const TTL_MS = 150_000;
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
    this.state = state;
    this.games = new Map(); // id -> game
    this.loaded = false;
  }
  async load() {
    if (this.loaded) return;
    const all = await this.state.storage.list({ prefix: "g:" });
    for (const [k, g] of all) this.games.set(k.slice(2), g);
    this.loaded = true;
  }
  async prune(now) {
    const gone = [];
    for (const [id, g] of this.games) if (now - g.seen > TTL_MS) { this.games.delete(id); gone.push("g:" + id); }
    if (gone.length) await this.state.storage.delete(gone);
  }
  async fetch(req) {
    const url = new URL(req.url);
    const ip = req.headers.get("cf-connecting-ip") || "";
    const now = Date.now();
    await this.load();
    await this.prune(now);
    if (url.pathname === "/ip") return json({ ip });
    if (url.pathname === "/list" && req.method === "GET") {
      const want = clean(url.searchParams.get("version"), 15);
      const games = [];
      for (const g of this.games.values())
        if (!want || g.version === want)
          games.push({ name: g.name, host: g.host, version: g.version, ip: g.ip, port: g.port,
                       players: g.players, max: g.max, local: g.ip === ip ? g.local : "", relay: g.relay || "", open: g.open ? 1 : 0,
                       age: Math.round((now - g.seen) / 1000) });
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
      }
      const g = {
        name: clean(body.name, 24) || "A game", host: clean(body.host, 16) || "Player",
        version: clean(body.version, 15), ip, port, players, max,
        local: clean(body.local, 15), seen: now,
        relay: /^[A-Za-z0-9]{6}$/.test(String(body.relay ?? "")) ? String(body.relay).toUpperCase() : "",
        open: Number(body.open) === 1,
      };
      this.games.set(id, g);
      await this.state.storage.put("g:" + id, g);
      return json({ ok: true, ip, id });
    }
    if (url.pathname === "/unregister") {
      const id = clean(body.id, 32);
      if (id && this.games.has(id)) { this.games.delete(id); await this.state.storage.delete("g:" + id); }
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
