// Screenshot a page at mobile, tablet and desktop widths so the render can be reviewed.
//
// One-time setup in the project:
//   npm i -D playwright && npx playwright install chromium
//
// Usage:
//   node scripts/screenshot.mjs http://localhost:3000            -> screenshots/home-375.png, -768, -1440
//   node scripts/screenshot.mjs http://localhost:3000/about about -> screenshots/about-*.png
//   WIDTHS=375,1440 node scripts/screenshot.mjs <url>             -> custom widths
//   CHROME_PATH="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome" node scripts/screenshot.mjs <url>
//   REDUCED_MOTION=1 node scripts/screenshot.mjs <url>            -> emulate prefers-reduced-motion

import { chromium } from "playwright";
import { mkdir } from "node:fs/promises";
import path from "node:path";

const url = process.argv[2];
if (!url) {
  console.error("Usage: node scripts/screenshot.mjs <url> [name]");
  process.exit(1);
}

const name =
  process.argv[3] ||
  (new URL(url).pathname.replace(/^\/|\/$/g, "").replace(/[^a-z0-9]+/gi, "-") || "home");

const widths = (process.env.WIDTHS || "375,768,1440")
  .split(",")
  .map((w) => parseInt(w.trim(), 10))
  .filter(Boolean);

const heights = { 375: 812, 768: 1024, 1440: 900 };
const outDir = path.resolve("screenshots");
await mkdir(outDir, { recursive: true });

// CHROME_PATH=/path/to/chrome uses an installed Chrome instead of Playwright's download.
const browser = await chromium.launch(
  process.env.CHROME_PATH ? { executablePath: process.env.CHROME_PATH } : {}
);
const problems = [];

try {
  for (const width of widths) {
    const context = await browser.newContext({
      viewport: { width, height: heights[width] || 900 },
      deviceScaleFactor: width <= 768 ? 2 : 1,
      reducedMotion: process.env.REDUCED_MOTION ? "reduce" : "no-preference",
    });
    const page = await context.newPage();
    page.on("console", (msg) => {
      if (msg.type() === "error") problems.push(`[${width}px console] ${msg.text()}`);
    });
    page.on("pageerror", (err) => problems.push(`[${width}px page error] ${err.message}`));

    await page.goto(url, { waitUntil: "networkidle" });
    // Let the page-load reveal finish, and trigger lazy images by scrolling through.
    await page.evaluate(async () => {
      for (let y = 0; y < document.body.scrollHeight; y += window.innerHeight) {
        window.scrollTo(0, y);
        await new Promise((r) => setTimeout(r, 120));
      }
      window.scrollTo(0, 0);
    });
    await page.waitForTimeout(800);

    // Flag horizontal overflow, a common mobile flaw.
    const overflow = await page.evaluate(() => {
      const docW = document.documentElement.clientWidth;
      const wide = [];
      for (const el of document.querySelectorAll("body *")) {
        const r = el.getBoundingClientRect();
        if (r.right > docW + 1 && r.width > 0) {
          const id = el.id ? `#${el.id}` : "";
          const cls = typeof el.className === "string" && el.className.trim()
            ? "." + el.className.trim().split(/\s+/).slice(0, 2).join(".")
            : "";
          wide.push(`${el.tagName.toLowerCase()}${id}${cls} (right edge ${Math.round(r.right)}px)`);
          if (wide.length >= 5) break;
        }
      }
      return wide;
    });
    if (overflow.length) problems.push(`[${width}px overflow] ${overflow.join("; ")}`);

    const file = path.join(outDir, `${name}-${width}.png`);
    await page.screenshot({ path: file, fullPage: true });
    console.log(`saved ${path.relative(process.cwd(), file)}`);
    await context.close();
  }
} finally {
  await browser.close();
}

if (problems.length) {
  console.log("\nIssues found while rendering:");
  for (const p of problems) console.log("  - " + p);
} else {
  console.log("\nNo console errors or horizontal overflow detected. Now look at the PNGs.");
}
