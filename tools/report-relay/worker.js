// EarthBound Enhanced problem-report relay (Cloudflare Worker).
//
// The game posts a short JSON report (version, platform, the end of its log)
// here; this turns it into a GitHub issue on the project, or a comment on the
// open issue for the same problem. The GitHub key lives only here, never in
// the game. See README.md in this folder for setting it up.
//
// Secrets / variables (Workers > Settings > Variables):
//   GITHUB_TOKEN  fine-grained token, this repository only, Issues: read and write
//   REPO          e.g. solidport/earthbound-enhanced
//   LABEL         optional, default "auto-report"

const MAX_BODY = 160 * 1024;   // the game sends at most ~100 KB
const MAX_LOG_IN_ISSUE = 60000; // GitHub's issue body limit is 65536 characters

export default {
  async fetch(request, env) {
    if (request.method !== "POST") return text("EarthBound Enhanced report relay", 200);
    const len = Number(request.headers.get("content-length") || 0);
    if (len > MAX_BODY) return text("too large", 413);

    let r;
    try {
      const raw = await request.text();
      if (raw.length > MAX_BODY) return text("too large", 413);
      r = JSON.parse(raw);
    } catch {
      return text("bad request", 400);
    }
    if (r.app !== "EarthBound Enhanced" || typeof r.log !== "string") return text("bad request", 400);

    // light abuse protection: one report per address per minute
    const ip = request.headers.get("cf-connecting-ip") || "unknown";
    const cache = caches.default;
    const key = new Request("https://relay.invalid/rate/" + encodeURIComponent(ip));
    if (await cache.match(key)) return text("slow down", 429);
    await cache.put(key, new Response("1", { headers: { "cache-control": "max-age=60" } }));

    const clean = (s, n) => String(s ?? "").replace(/[\r\n`]/g, " ").slice(0, n);
    const version = clean(r.version, 20), platform = clean(r.platform, 20);
    const kind = r.kind === "crash" ? "crash" : "player";
    const signature = clean(r.signature, 120);
    const id = (await sha256(kind + "|" + signature)).slice(0, 8);
    const title = `[${kind === "crash" ? "Crash" : "Report"}] ${signature || "(no detail)"} [${id}]`.slice(0, 200);
    const log = r.log.length > MAX_LOG_IN_ISSUE ? r.log.slice(-MAX_LOG_IN_ISSUE) : r.log;
    const body =
      `Sent automatically by EarthBound Enhanced.\n\n` +
      `| | |\n|---|---|\n| Version | ${version} |\n| Platform | ${platform} |\n` +
      `| Launcher | ${Number(r.launcher) || 0} |\n| Kind | ${kind === "crash" ? "previous session ended unexpectedly" : "sent by the player"} |\n\n` +
      `<details><summary>Log (end)</summary>\n\n\`\`\`\n${log.replace(/```/g, "'''")}\n\`\`\`\n</details>\n`;

    const label = env.LABEL || "auto-report";
    const gh = (path, init = {}) => fetch("https://api.github.com" + path, {
      ...init,
      headers: {
        authorization: "Bearer " + env.GITHUB_TOKEN,
        accept: "application/vnd.github+json",
        "user-agent": "eb-report-relay",
        "x-github-api-version": "2022-11-28",
        ...(init.body ? { "content-type": "application/json" } : {}),
      },
    });

    // same problem already open? add to it instead of opening another
    const q = encodeURIComponent(`repo:${env.REPO} is:issue is:open label:${label} in:title "[${id}]"`);
    const found = await gh(`/search/issues?q=${q}&per_page=1`).then(x => x.ok ? x.json() : null).catch(() => null);
    let res, url;
    if (found && found.items && found.items.length) {
      res = await gh(`/repos/${env.REPO}/issues/${found.items[0].number}/comments`, {
        method: "POST", body: JSON.stringify({ body }) });
      url = found.items[0].html_url;
    } else {
      res = await gh(`/repos/${env.REPO}/issues`, {
        method: "POST", body: JSON.stringify({ title, body, labels: [label] }) });
      url = res.ok ? (await res.json()).html_url : "";
    }
    if (!res.ok) return text("could not file the report", 502);
    return new Response(JSON.stringify({ ok: true, issue: url }), { headers: { "content-type": "application/json" } });
  },
};

function text(s, status) {
  return new Response(s, { status, headers: { "content-type": "text/plain" } });
}

async function sha256(s) {
  const d = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(s));
  return [...new Uint8Array(d)].map(b => b.toString(16).padStart(2, "0")).join("");
}
