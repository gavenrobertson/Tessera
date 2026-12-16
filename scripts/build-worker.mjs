// Packs site/ into one Worker script (build/worker/index.js) for `wrangler deploy`.
import { readFileSync, readdirSync, statSync, mkdirSync, writeFileSync } from "node:fs";
import { join, relative, extname } from "node:path";

const root = "site";
const skip = new Set(["demo/capture.py"]);
const types = {
  ".html": "text/html; charset=utf-8",
  ".css": "text/css; charset=utf-8",
  ".js": "text/javascript; charset=utf-8",
  ".svg": "image/svg+xml",
  ".woff2": "font/woff2",
  ".txt": "text/plain; charset=utf-8",
  ".wasm": "application/wasm",
  ".webp": "image/webp",
};

const files = {};
(function walk(dir) {
  for (const name of readdirSync(dir)) {
    const path = join(dir, name);
    if (statSync(path).isDirectory()) { walk(path); continue; }
    const rel = relative(root, path).split("\\").join("/");
    const type = types[extname(name)];
    if (skip.has(rel) || !type) continue;
    files["/" + rel] = { type, body: readFileSync(path).toString("base64") };
  }
})(root);

const worker = `const FILES = ${JSON.stringify(files)};
const cache = new Map();
function bytes(b64) {
  let out = cache.get(b64);
  if (!out) { out = Uint8Array.from(atob(b64), (c) => c.charCodeAt(0)); cache.set(b64, out); }
  return out;
}
export default {
  fetch(request) {
    const url = new URL(request.url);
    if (request.method !== "GET" && request.method !== "HEAD")
      return new Response("Method not allowed", { status: 405, headers: { allow: "GET, HEAD" } });
    let path = url.pathname.endsWith("/") ? url.pathname + "index.html" : url.pathname;
    const file = FILES[path];
    if (!file) return new Response("Not found", { status: 404, headers: { "content-type": "text/plain" } });
    const longCache = path.startsWith("/fonts/");
    return new Response(request.method === "HEAD" ? null : bytes(file.body), {
      headers: {
        "content-type": file.type,
        "cache-control": longCache ? "public, max-age=31536000, immutable" : "public, max-age=300",
        "x-content-type-options": "nosniff",
        "referrer-policy": "strict-origin-when-cross-origin",
      },
    });
  },
};
`;
mkdirSync("build/worker", { recursive: true });
writeFileSync("build/worker/index.js", worker);
console.log(`packed ${Object.keys(files).length} files`);
