# The online game list

A tiny Cloudflare Worker that keeps the list of online games for the
server browser. Hosts register every 30 seconds; players fetch the list
and then connect to the host directly. Nothing else goes through it.

## Deploying it (once)

1. Make a free Cloudflare account.
2. In this folder: `npx wrangler login`, then `npx wrangler deploy`.
3. Wrangler prints the address, e.g. `https://eb-lobby.<you>.workers.dev`.
   That address goes into the game as the default `lobby_url`.

The project's list lives at `https://eb-lobby.solidport.workers.dev`.

It runs on the free plan (one Durable Object holds the list in memory).

## Or from GitHub

The `lobby` workflow deploys it: add the repository secrets
`CLOUDFLARE_API_TOKEN` (made from Cloudflare's "Edit Cloudflare Workers"
token template) and `CLOUDFLARE_ACCOUNT_ID`, then run the workflow.
