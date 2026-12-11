// EarthBound Enhanced: the internet relay.
//
// For games no one can reach directly (the host's router keeps its port
// closed), the game's packets go through here instead, over a WebSocket
// (plain HTTP, port 80, like the game list). Nothing is kept: a room lives
// as long as its host is connected.
//
//   GET /host          (WebSocket) a new room; the first message is the
//                      text "room CODE" (six letters and digits)
//   GET /join/CODE     (WebSocket) into that room; 404 when there is none,
//                      409 when it is full
//   GET /              a line saying what this is
//
// Messages (binary):
//   a player -> here   one or more packets, each: length (2 bytes, high
//                      first), then the packet
//   here -> the host   the player's number (1..15), then those packets
//   the host -> here   packets for players, each: number, length, packet
//   here -> a player   its packets (length, packet...)
// Text from here to the host: "join N" (player N came in), "left N".
// The text "ping" is answered "pong" without waking the room.
//
// One Durable Object per room, using WebSocket hibernation, so a quiet
// room costs nothing while it waits.

const CODE_CHARS = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";   // no I, O, 0, 1
const MAX_PEERS = 15;

function newCode() {
  const b = new Uint8Array(6);
  crypto.getRandomValues(b);
  let s = "";
  for (const v of b) s += CODE_CHARS[v % CODE_CHARS.length];
  return s;
}

export class Room {
  constructor(state) {
    this.state = state;
    this.state.setWebSocketAutoResponse(new WebSocketRequestResponsePair("ping", "pong"));
  }
  host() { return this.state.getWebSockets("host")[0]; }
  peer(n) { return this.state.getWebSockets("p" + n)[0]; }

  async fetch(req) {
    const role = req.headers.get("x-role"), code = req.headers.get("x-room") || "";
    if (role === "host") {
      const pair = new WebSocketPair();
      const [client, server] = Object.values(pair);
      for (const old of this.state.getWebSockets()) try { old.close(4001, "the host left"); } catch {}
      this.state.acceptWebSocket(server, ["host"]);
      server.serializeAttachment({ role: "host" });
      server.send("room " + code);
      return new Response(null, { status: 101, webSocket: client });
    }
    const host = this.host();
    if (!host) return new Response("no game with that code\n", { status: 404 });
    let n = 0;
    for (let i = 1; i <= MAX_PEERS && !n; i++) if (!this.peer(i)) n = i;
    if (!n) return new Response("that game is full\n", { status: 409 });
    const pair = new WebSocketPair();
    const [client, server] = Object.values(pair);
    this.state.acceptWebSocket(server, ["p" + n]);
    server.serializeAttachment({ role: "peer", n });
    host.send("join " + n);
    return new Response(null, { status: 101, webSocket: client });
  }

  async webSocketMessage(ws, msg) {
    if (typeof msg === "string") return;                  // (only "ping", answered above)
    const a = ws.deserializeAttachment() || {};
    const data = new Uint8Array(msg);
    if (a.role === "peer") {
      const host = this.host();
      if (!host || !data.length) return;
      const out = new Uint8Array(data.length + 1);
      out[0] = a.n;
      out.set(data, 1);
      host.send(out);
      return;
    }
    // from the host: [player][len hi][len lo][packet]..., gathered per player
    const per = new Map();
    for (let i = 0; i + 3 <= data.length; ) {
      const n = data[i], len = data[i + 1] << 8 | data[i + 2];
      if (i + 3 + len > data.length) break;
      if (!per.has(n)) per.set(n, []);
      per.get(n).push(data.subarray(i + 1, i + 3 + len));
      i += 3 + len;
    }
    for (const [n, parts] of per) {
      const p = this.peer(n);
      if (!p) continue;
      let size = 0;
      for (const x of parts) size += x.length;
      const out = new Uint8Array(size);
      let at = 0;
      for (const x of parts) { out.set(x, at); at += x.length; }
      try { p.send(out); } catch {}
    }
  }

  async webSocketClose(ws, code, reason) {
    this.gone(ws);
    try { ws.close(code === 1005 || code === 1006 ? 1000 : code, "bye"); } catch {}
  }
  async webSocketError(ws) { this.gone(ws); }
  gone(ws) {
    const a = ws.deserializeAttachment() || {};
    if (a.role === "host") {
      for (const p of this.state.getWebSockets()) if (p !== ws) try { p.close(4001, "the host left"); } catch {}
    } else if (a.role === "peer") {
      const host = this.host();
      if (host && host !== ws) try { host.send("left " + a.n); } catch {}
    }
  }
}

export default {
  async fetch(req, env) {
    const url = new URL(req.url);
    const ws = (req.headers.get("upgrade") || "").toLowerCase() === "websocket";
    if (url.pathname === "/host" && ws) {
      const code = newCode();
      const headers = new Headers(req.headers);
      headers.set("x-role", "host"); headers.set("x-room", code);
      return env.ROOMS.get(env.ROOMS.idFromName(code)).fetch(new Request(req, { headers }));
    }
    const m = url.pathname.match(/^\/join\/([A-Za-z0-9]{6})$/);
    if (m && ws) {
      const code = m[1].toUpperCase();
      const headers = new Headers(req.headers);
      headers.set("x-role", "peer"); headers.set("x-room", code);
      return env.ROOMS.get(env.ROOMS.idFromName(code)).fetch(new Request(req, { headers }));
    }
    if (url.pathname === "/" || url.pathname === "")
      return new Response("EarthBound Enhanced relay. Games connect here by themselves.\n", { headers: { "content-type": "text/plain" } });
    return new Response("not found\n", { status: 404 });
  },
};
