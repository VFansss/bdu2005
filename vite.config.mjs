// The server for trying the page, started by `build.py run dev` and `run dev-lan`. Adapted from hell2k's vite.config.mjs.
// It serves the built site as it is, and puts the page together again when a source of it changes.
import { execFile } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import basicSsl from "@vitejs/plugin-basic-ssl";
import { defineConfig } from "vite";

const root = import.meta.dirname;
const site = process.env.BOMB2K5_WEB_DIR || path.join(root, "dist", "web");
const python = process.env.BOMB2K5_PYTHON || "python3";
const https = process.env.BOMB2K5_HTTPS === "1"; // other devices get threads only over HTTPS

const MIME = {
  ".css": "text/css; charset=utf-8",
  ".html": "text/html; charset=utf-8",
  ".js": "text/javascript; charset=utf-8",
  ".json": "application/json; charset=utf-8",
  ".md": "text/plain; charset=utf-8",
  ".svg": "image/svg+xml",
  ".wasm": "application/wasm",
};
const headers = {
  "Cross-Origin-Opener-Policy": "same-origin",
  "Cross-Origin-Embedder-Policy": "require-corp",
  "Cache-Control": "no-store",
};

function builtSite() {
  const sources = [path.join(root, "web"), path.join(root, "config"), path.join(root, "media", "logo.svg")];
  return {
    name: "bomb2k5-built-site",
    configureServer(server) {
      server.watcher.add(sources);
      server.watcher.on("change", (changed) => {
        if (!sources.some((source) => changed === source || changed.startsWith(source + path.sep))) return;
        const stage = "import build, pathlib, sys; build.stage_page(pathlib.Path(sys.argv[1]))";
        execFile(python, ["-c", stage, site], { cwd: root }, (error) => {
          if (error) server.config.logger.error(String(error));
          else server.ws.send({ type: "full-reload", path: "*" });
        });
      });
      server.middlewares.use((req, res, next) => {
        let name;
        try {
          name = decodeURIComponent((req.url || "/").split("?")[0]).slice(1) || "index.html";
        } catch {
          return next();
        }
        // The site is one flat folder: only names that are in it are answered, untouched by Vite.
        if (!fs.readdirSync(site).includes(name)) return next();
        for (const [key, value] of Object.entries(headers)) res.setHeader(key, value);
        res.setHeader("Content-Type", MIME[path.extname(name)] || "application/octet-stream");
        let body = fs.readFileSync(path.join(site, name));
        if (name === "index.html") body = String(body).replace("</head>", '<script type="module" src="/@vite/client"></script>\n</head>');
        res.end(body);
      });
    },
  };
}

export default defineConfig({
  root: site,
  appType: "custom", // unknown addresses are errors, not the page
  plugins: [builtSite(), ...(https ? [basicSsl()] : [])],
  server: { headers, strictPort: true, allowedHosts: [".ts.net"], fs: { allow: [site, path.join(root, "node_modules")] } },
});
