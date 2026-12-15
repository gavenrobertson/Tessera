// Interactions for the Tessera page. Every piece of output shown comes from
// demo/data.js, which capture.py records from the real binary.
(() => {
  "use strict";

  const DATA = window.TESSERA_DEMO;
  const reduced = window.matchMedia("(prefers-reduced-motion: reduce)").matches;
  const $ = (sel, root = document) => root.querySelector(sel);
  const $$ = (sel, root = document) => Array.from(root.querySelectorAll(sel));
  const sleep = (ms) => new Promise((r) => setTimeout(r, reduced ? 0 : ms));
  const esc = (s) => s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");

  // Runs `fn` once, the first time `el` is mostly on screen.
  function onFirstView(el, fn, threshold = 0.35) {
    if (!el) return;
    if (!("IntersectionObserver" in window)) return fn();
    const io = new IntersectionObserver((entries) => {
      if (entries.some((e) => e.isIntersecting)) { io.disconnect(); fn(); }
    }, { threshold });
    io.observe(el);
  }

  // ---------- Frame morph: rectangle (accepted) <-> diamond (rejected) ----------
  const RECT = [[8, 22], [92, 22], [92, 78], [8, 78]];
  const DIAMOND = [[50, 6], [94, 50], [50, 94], [6, 50]];
  const ease = (t) => 1 - Math.pow(1 - t, 3);
  const toPoints = (pts) => pts.map((p) => p.map((v) => v.toFixed(2)).join(",")).join(" ");
  function readPoints(poly) {
    return poly.getAttribute("points").trim().split(/\s+/).map((p) => p.split(",").map(Number));
  }
  function morph(poly, target, ms = 520) {
    const from = readPoints(poly);
    if (reduced) { poly.setAttribute("points", toPoints(target)); return Promise.resolve(); }
    return new Promise((resolve) => {
      const t0 = performance.now();
      const step = (now) => {
        const t = Math.min(1, (now - t0) / ms);
        const k = ease(t);
        poly.setAttribute("points", toPoints(from.map((p, i) => [p[0] + (target[i][0] - p[0]) * k, p[1] + (target[i][1] - p[1]) * k])));
        if (t < 1) requestAnimationFrame(step); else resolve();
      };
      requestAnimationFrame(step);
    });
  }

  // Types `text` into `el` a character at a time. Stops early if `alive()` turns false.
  async function type(el, text, alive, msPerChar = 14) {
    if (reduced) { el.textContent += text; return; }
    for (const ch of text) {
      if (!alive()) return;
      el.textContent += ch;
      await sleep(msPerChar);
    }
  }

  // ---------- Break the tablet ----------
  function setupBreaker() {
    const box = $(".breaker");
    if (!box || !DATA) return;
    const group = $(".tampers", box);
    const code = $(".xml code", box);
    const panel = $(".verdict-panel", box);
    const poly = $(".vf-shape", panel);
    const verdict = $(".verdict", panel);
    const output = $(".output", panel);
    const status = $('[role="status"]', panel);
    const pause = $(".pause", box);
    let run = 0;
    let userTookOver = false;
    let paused = false;
    let visible = false;
    const cycling = () => !userTookOver && !paused && visible;

    // Split the base message around one tamper: [{text, kind: "same"|"del"|"ins"}]
    function segments(t) {
      const base = DATA.base;
      if (!t.find) return [{ text: base, kind: "same" }];
      const at = base.indexOf(t.find);
      let p = 0;
      while (p < t.find.length && p < t.replace.length && t.find[p] === t.replace[p]) p++;
      let s = 0;
      while (s < t.find.length - p && s < t.replace.length - p &&
             t.find[t.find.length - 1 - s] === t.replace[t.replace.length - 1 - s]) s++;
      return [
        { text: base.slice(0, at + p), kind: "same" },
        { text: t.find.slice(p, t.find.length - s), kind: "del" },
        { text: t.replace.slice(p, t.replace.length - s), kind: "ins" },
        { text: base.slice(at + t.find.length - s), kind: "same" },
      ].filter((g) => g.text.length > 0);
    }

    // Renders segments as lines; returns the <ins> elements to type into.
    function render(segs) {
      const lines = [[]];
      for (const g of segs) {
        g.text.split("\n").forEach((part, i) => {
          if (i > 0) lines.push([]);
          if (part.length) lines[lines.length - 1].push({ text: part, kind: g.kind });
        });
      }
      const ins = [];
      code.textContent = "";
      for (const line of lines) {
        const ln = document.createElement("span");
        ln.className = "ln";
        if (line.some((g) => g.kind !== "same")) ln.classList.add("changed");
        for (const g of line) {
          if (g.kind === "same") {
            const span = document.createElement("span");
            span.innerHTML = esc(g.text).replace(/&lt;(\/?)([\w_:.-]+)/g, '&lt;$1<span class="tag">$2</span>');
            ln.append(span);
          } else if (g.kind === "del") {
            const del = document.createElement("del");
            del.textContent = g.text;
            ln.append(del);
          } else {
            const el = document.createElement("ins");
            el.dataset.text = g.text;
            ln.append(el);
            ins.push(el);
          }
        }
        ln.append("\n");
        code.append(ln);
      }
      return ins;
    }

    async function show(t) {
      const me = ++run;
      const alive = () => me === run;
      $$(".tamper", group).forEach((b) => {
        const on = b.dataset.id === t.id;
        b.setAttribute("aria-checked", String(on));
        b.tabIndex = on ? 0 : -1;
      });

      // Neutral while checking, so the last verdict doesn't sit over new output.
      panel.classList.remove("rejected");
      panel.classList.add("checking");
      verdict.textContent = "Checking…";
      status.textContent = "";
      morph(poly, RECT, 300);

      const ins = render(segments(t));
      output.textContent = "";
      output.classList.add("caret");
      for (const el of ins) await type(el, el.dataset.text, alive, 22);
      if (!alive()) return;

      const prompt = document.createElement("span");
      prompt.className = "prompt";
      output.append(prompt);
      await type(prompt, "$ tessera validate position.xml", alive, 12);
      await sleep(260);
      for (const line of t.output) {
        if (!alive()) return;
        const span = document.createElement("span");
        if (line.startsWith("error")) span.className = "err";
        output.append("\n", span);
        await type(span, line, alive, 6);
      }
      if (!alive()) return;
      output.classList.remove("caret");

      const bad = t.exit !== 0;
      panel.classList.remove("checking");
      panel.classList.toggle("rejected", bad);
      verdict.textContent = bad ? "Rejected" : "Accepted";
      // One announcement per result, after the typing is done.
      status.textContent = bad ? `Rejected. ${t.output[0]}` : "Accepted.";
      await morph(poly, bad ? DIAMOND : RECT);

      // Until someone picks one or presses Pause, step through them on their own.
      await sleep(2600);
      if (alive() && cycling()) {
        const i = DATA.tampers.indexOf(t);
        show(DATA.tampers[(i + 1) % DATA.tampers.length]);
      }
    }

    for (const t of DATA.tampers) {
      const b = document.createElement("button");
      b.type = "button";
      b.className = "tamper";
      b.setAttribute("role", "radio");
      b.dataset.id = t.id;
      b.textContent = t.label;
      b.addEventListener("click", () => {
        userTookOver = true;
        pause.hidden = true;
        show(t);
      });
      group.append(b);
    }
    // Arrow keys move between options, as in any radio group.
    group.addEventListener("keydown", (e) => {
      const keys = { ArrowRight: 1, ArrowDown: 1, ArrowLeft: -1, ArrowUp: -1 };
      if (!(e.key in keys)) return;
      e.preventDefault();
      const buttons = $$(".tamper", group);
      const i = buttons.indexOf(document.activeElement);
      const next = buttons[(i + keys[e.key] + buttons.length) % buttons.length];
      next.focus();
      next.click();
    });

    pause.addEventListener("click", () => {
      paused = !paused;
      pause.setAttribute("aria-pressed", String(paused));
      pause.textContent = paused ? "Play" : "Pause";
      if (!paused) {
        const i = DATA.tampers.findIndex((t) => $(`.tamper[data-id="${t.id}"]`, group).getAttribute("aria-checked") === "true");
        show(DATA.tampers[(i + 1) % DATA.tampers.length]);
      }
    });

    show(DATA.tampers[0]);
    if (reduced) { userTookOver = true; return; }
    pause.hidden = false;
    if ("IntersectionObserver" in window) {
      new IntersectionObserver((entries) => {
        const was = visible;
        visible = entries[0].isIntersecting;
        if (visible && !was && cycling()) {
          const current = DATA.tampers.find((t) => $(`.tamper[data-id="${t.id}"]`, group).getAttribute("aria-checked") === "true");
          const i = DATA.tampers.indexOf(current);
          show(DATA.tampers[(i + 1) % DATA.tampers.length]);
        }
      }, { threshold: 0.4 }).observe(box);
    }
  }

  // ---------- Crosshair over the hero map ----------
  function setupCrosshair() {
    const hero = $(".hero");
    const ch = $(".crosshair");
    if (!hero || !ch || !window.matchMedia("(pointer: fine)").matches) return;
    const x = $(".ch-x", ch), y = $(".ch-y", ch), read = $(".ch-read", ch);
    const pad = (n) => String(((n % 10000) + 10000) % 10000).padStart(4, "0");
    let frame = 0;
    hero.addEventListener("pointermove", (e) => {
      if (e.pointerType !== "mouse") return;
      cancelAnimationFrame(frame);
      frame = requestAnimationFrame(() => {
        const r = hero.getBoundingClientRect();
        const lx = e.clientX - r.left, ly = e.clientY - r.top;
        x.style.transform = `translateY(${ly}px)`;
        y.style.transform = `translateX(${lx}px)`;
        read.style.transform = `translate(${lx + 12}px, ${ly + 10}px)`;
        // One grid square is 1 km, so a pixel is about 10 m: MGRS at 10 m precision.
        const east = 400 + Math.round((e.pageX / 96) * 100);
        const north = 1600 + Math.round(((2000 - e.pageY) / 96) * 100);
        read.textContent = `16S EB ${pad(east)} ${pad(north)}`;
        ch.classList.add("on");
      });
    });
    hero.addEventListener("pointerleave", () => ch.classList.remove("on"));
  }

  // ---------- On the wire ----------
  function lineClass(line) {
    if (line.startsWith("tessera:") || line.startsWith("error")) return "err";
    if (line.startsWith("sent ")) return "ok";
    if (line.startsWith("listening on")) return "dim";
    return "";
  }
  function appendLine(term, text, cls) {
    const span = document.createElement("span");
    if (cls) span.className = cls;
    span.textContent = text;
    term.append(span, "\n");
    return span;
  }
  async function typeCommand(term, cmd, alive) {
    const span = document.createElement("span");
    span.className = "prompt";
    term.append(span);
    await type(span, "$ " + cmd, alive, 14);
    term.append("\n");
  }

  function setupWire() {
    const wire = $(".wire");
    if (!wire || !DATA) return;
    const send = $('[data-term="send"]', wire);
    const listen = $('[data-term="listen"]', wire);
    const tls = $('[data-term="tls"]', wire);
    const packet = $(".packet", wire);
    const link = $(".link", wire);
    // The page ships with the full transcripts for readers without JS; clear
    // them so the replay can type them out.
    [send, listen, tls].forEach((t) => { t.textContent = ""; });
    let run = 0;

    // Moves the packet from sender to listener: across on wide screens,
    // down on narrow ones where the terminals stack.
    function sendPacket() {
      if (reduced || !packet.animate) return;
      const across = window.matchMedia("(min-width: 768px)").matches;
      const dist = (across ? link.clientWidth - packet.offsetWidth : link.clientHeight - packet.offsetHeight) + "px";
      const move = (d) => (across ? `translateX(${d})` : `translateY(${d})`);
      packet.animate(
        [{ opacity: 1, transform: move("0px") }, { opacity: 1, transform: move(dist), offset: 0.9 }, { opacity: 0, transform: move(dist) }],
        { duration: 700, easing: "cubic-bezier(0.2, 0.7, 0.2, 1)" }
      );
    }

    async function playMulticast() {
      const me = ++run, alive = () => me === run;
      const m = DATA.multicast;
      send.textContent = "";
      listen.textContent = "";
      await typeCommand(listen, m.listen_cmd, alive);
      if (!alive()) return;
      appendLine(listen, m.listen_header, "dim");
      for (let i = 0; i < m.sends.length; i++) {
        await sleep(500);
        if (!alive()) return;
        await typeCommand(send, m.sends[i].cmd, alive);
        if (!alive()) return;
        m.sends[i].out.forEach((l) => appendLine(send, l, lineClass(l)));
        sendPacket();
        await sleep(700);
        if (!alive()) return;
        if (m.received[i]) appendLine(listen, m.received[i], "");
      }
    }

    async function playTls() {
      const me = ++run, alive = () => me === run;
      tls.textContent = "";
      for (const step of DATA.tls.steps) {
        await typeCommand(tls, step.cmd, alive);
        for (const l of step.out) {
          await sleep(450);
          if (!alive()) return;
          appendLine(tls, l, lineClass(l));
        }
        await sleep(700);
      }
    }

    const players = { "panel-mcast": playMulticast, "panel-tls": playTls };
    const play = () => {
      const open = $$(".wire-panel", wire).find((p) => !p.hidden);
      if (open) players[open.id]();
    };
    wire.addEventListener("tabchange", play);
    $(".replay", wire).addEventListener("click", play);
    onFirstView(wire, play, 0.3);
  }

  // ---------- Review: diamonds become rectangles ----------
  function setupReview() {
    const list = $(".review");
    const num = $(".count-num");
    if (!list || !num) return;
    const items = $$("li", list);
    items.forEach((li) => {
      li.classList.add("open");
      $("polygon", li).setAttribute("points", toPoints(DIAMOND));
    });
    num.textContent = "0";
    onFirstView(list, async () => {
      for (let i = 0; i < items.length; i++) {
        await sleep(i === 0 ? 0 : 200);
        items[i].classList.remove("open");
        morph($("polygon", items[i]), RECT, 480);
        num.textContent = String(i + 1);
      }
    }, 0.2);
  }

  // ---------- Story: the tablets come back ----------
  function setupTablets() {
    const list = $(".tablets");
    if (!list) return;
    onFirstView(list, async () => {
      for (const li of $$("li", list)) {
        await sleep(170);
        li.classList.add("back");
      }
    }, 0.5);
  }

  // ---------- Tabs ----------
  function setupTabs() {
    for (const bar of $$(".tabbar")) {
      const tabs = $$('[role="tab"]', bar);
      const select = (tab, focus) => {
        for (const t of tabs) {
          const on = t === tab;
          t.setAttribute("aria-selected", String(on));
          t.tabIndex = on ? 0 : -1;
          document.getElementById(t.getAttribute("aria-controls")).hidden = !on;
        }
        if (focus) tab.focus();
        bar.parentElement.dispatchEvent(new CustomEvent("tabchange"));
      };
      tabs.forEach((t, i) => {
        t.addEventListener("click", () => select(t, false));
        t.addEventListener("keydown", (e) => {
          const d = e.key === "ArrowRight" ? 1 : e.key === "ArrowLeft" ? -1 : 0;
          if (d) { e.preventDefault(); select(tabs[(i + d + tabs.length) % tabs.length], true); }
        });
      });
    }

    const copy = $(".copy");
    if (copy) {
      copy.addEventListener("click", async () => {
        const open = $$(".code-body").find((p) => !p.hidden);
        try {
          await navigator.clipboard.writeText(open.textContent);
          copy.textContent = "Copied";
        } catch {
          copy.textContent = "Select and copy";
        }
        setTimeout(() => { copy.textContent = "Copy"; }, 1600);
      });
    }
  }

  setupTabs();
  setupBreaker();
  setupCrosshair();
  setupWire();
  setupReview();
  setupTablets();
})();
