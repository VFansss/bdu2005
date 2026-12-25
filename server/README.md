# Relay for Memory Card Sync

A small server that lets two devices of the same player find each other. Saves pass through it encrypted, and it stores none of them. The program is hell2k's, in `src/third_party/hell2k/server/`; here there is only the configuration that publishes it on Cloudflare Workers under our name.

## Try it on this computer

1. `py build.py run relay` (needs [Bun](https://bun.sh))
2. `py build.py run web`, then open the page with `?relay=http://127.0.0.1:8787` at the end of its address, in two different browsers.

## Publish it

It needs a Cloudflare account; the free plan is enough. Only the owner of the project does this.

1. In this folder: `npm install`, then `npx wrangler login`.
2. `npm run check` prepares everything without publishing. `npm run deploy` publishes, and prints the address: `https://bomb2k5-server.<account>.workers.dev`.
3. `npx wrangler secret put MONITOR_TOKEN` asks for the password of the `/monitor` page. It never goes in a file.
4. Write the address in `relayUrl` in `config/web-portal.json`. From the next build, Memory Card Sync appears in the page and in the Android app. While `relayUrl` is empty both hide it.

A new version of the relay arrives when the pinned commit of hell2k moves: deploy again after that.
