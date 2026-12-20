#!/usr/bin/env python3
"""Capture real output from the tessera binary for the project page.

Writes site/demo/data.js. Every validator result and terminal line on the page
comes from here, so the page never shows output the program didn't print.

Usage: python3 site/demo/capture.py [path/to/tessera]   (default: build/tessera)
Needs: a built tessera, openssl on PATH (for the TLS session), multicast on lo.
"""
import json, os, pathlib, re, shutil, subprocess, sys, tempfile, time

ROOT = pathlib.Path(__file__).resolve().parents[2]
TESSERA = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / "build" / "tessera").resolve()

BASE = """<?xml version="1.0" encoding="UTF-8"?>
<event version="2.0"
       uid="ANDROID-589520ccfcd20f01"
       type="a-f-G-U-C" how="h-e"
       time="2026-12-15T18:30:00.000Z"
       start="2026-12-15T18:30:00.000Z"
       stale="2026-12-15T18:36:00.000Z">
  <point lat="34.7304" lon="-86.5861" hae="190.4" ce="9.9" le="9999999.0"/>
  <detail>
    <contact callsign="RAVEN-2" endpoint="192.168.1.24:4242:tcp"/>
    <__group name="Cyan" role="Team Lead"/>
    <track course="271.5" speed="1.2"/>
  </detail>
</event>"""

# id, label, text to find, replacement. "Find" must occur exactly once.
TAMPERS = [
    ("none", "Leave it alone", None, None),
    ("uid", "Empty the uid", 'uid="ANDROID-589520ccfcd20f01"', 'uid=""'),
    ("lat", "Move it to latitude 95", 'lat="34.7304"', 'lat="95"'),
    ("stale", "Make it stale before it starts", 'stale="2026-12-15T18:36:00.000Z"', 'stale="2026-12-15T18:24:00.000Z"'),
    ("dup", "Give it two uids", 'uid="ANDROID-589520ccfcd20f01"', 'uid="ANDROID-589520ccfcd20f01" uid="ANDROID-0000"'),
    ("esc", "Hide a terminal escape in the remarks", '<track course="271.5" speed="1.2"/>',
     '<track course="271.5" speed="1.2"/>\n    <remarks>&#27;]0;owned&#7;</remarks>'),
    ("two", "Add a second event after it", "</event>", '</event>\n<event uid="evil"/>'),
]


def run(args, **kw):
    return subprocess.run(args, capture_output=True, text=True, timeout=30, **kw)


def stop(*procs):
    """Kill and reap any of procs still running, so an error never leaves one behind."""
    for p in procs:
        if p is not None and p.poll() is None:
            p.kill()
            p.wait()


def capture_tampers(tmp):
    out = []
    for tid, label, find, repl in TAMPERS:
        xml = BASE
        if find is not None:
            assert BASE.count(find) == 1, find
            xml = BASE.replace(find, repl)
        path = tmp / "position.xml"
        path.write_text(xml)
        r = subprocess.run([str(TESSERA), "validate", "position.xml"], cwd=tmp,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=30)
        out.append({"id": tid, "label": label, "find": find, "replace": repl,
                    "output": r.stdout.rstrip("\n").split("\n"), "exit": r.returncode})
    return out


def capture_multicast(tmp):
    listen = subprocess.Popen([str(TESSERA), "listen", "--count", "3"], stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, text=True)
    try:
        time.sleep(0.6)
        marker = tmp / "hostile_marker.xml"
        shutil.copy(ROOT / "examples" / "hostile_marker.xml", marker)
        sends = [
            ["send", "--lat", "34.7304", "--lon", "-86.5861", "--callsign", "RAVEN-2", "--remarks", "on the ridge"],
            ["send", "--lat", "34.7311", "--lon", "-86.5874", "--callsign", "RAVEN-2", "--remarks", "moving west"],
            ["send", "--file", "hostile_marker.xml"],
        ]
        steps = []
        for args in sends:
            r = subprocess.run([str(TESSERA), *args], cwd=tmp, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                               text=True, timeout=30)
            steps.append({"cmd": "tessera " + " ".join(quote(a) for a in args),
                          "out": r.stdout.rstrip("\n").split("\n")})
            time.sleep(0.5)
        lines = listen.communicate(timeout=10)[0].rstrip("\n").split("\n")
    finally:
        stop(listen)
    return {"listen_cmd": "tessera listen --count 3", "listen_header": lines[0], "received": lines[1:], "sends": steps}


def capture_tls(tmp):
    pki = tmp / "pki"
    pki.mkdir()
    sh = lambda *a: run(list(a), cwd=pki).check_returncode()
    sh("openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", "ca.key", "-out", "ca.pem", "-days", "2", "-subj", "/CN=Demo TAK CA")
    sh("openssl", "req", "-newkey", "rsa:2048", "-nodes", "-keyout", "server.key", "-out", "server.csr", "-subj", "/CN=tak.local")
    (pki / "san.ext").write_text("subjectAltName=DNS:localhost\n")
    sh("openssl", "x509", "-req", "-in", "server.csr", "-CA", "ca.pem", "-CAkey", "ca.key", "-CAcreateserial", "-out", "server.pem", "-days", "2", "-extfile", "san.ext")
    sh("openssl", "req", "-newkey", "rsa:2048", "-keyout", "user.key", "-passout", "pass:atakatak", "-out", "user.csr", "-subj", "/CN=RAVEN-2")
    sh("openssl", "x509", "-req", "-in", "user.csr", "-CA", "ca.pem", "-CAkey", "ca.key", "-CAcreateserial", "-out", "user.pem", "-days", "2")

    port = "18089"
    marker = (ROOT / "examples" / "hostile_marker.xml").read_text()
    server = subprocess.Popen(["openssl", "s_server", "-accept", port, "-cert", "server.pem", "-key", "server.key",
                               "-CAfile", "ca.pem", "-Verify", "1", "-verify_return_error", "-quiet"],
                              cwd=pki, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    client = None
    try:
        time.sleep(0.6)
        args = ["listen", "--from", f"tls://localhost:{port}", "--cert", "user.pem", "--key", "user.key",
                "--key-password", "atakatak", "--ca", "ca.pem", "--count", "1"]
        client = subprocess.Popen([str(TESSERA), *args], cwd=pki, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  text=True)
        time.sleep(0.8)
        server.stdin.write(marker)
        server.stdin.flush()
        ok = client.communicate(timeout=10)[0].rstrip("\n").split("\n")
    finally:
        stop(client, server)

    # The same server, but the client has no certificate.
    server = subprocess.Popen(["openssl", "s_server", "-accept", port, "-cert", "server.pem", "-key", "server.key",
                               "-CAfile", "ca.pem", "-Verify", "1", "-verify_return_error", "-quiet"],
                              cwd=pki, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, text=True)
    try:
        time.sleep(0.6)
        nocert_args = ["listen", "--from", f"tls://localhost:{port}", "--ca", "ca.pem"]
        r = run([str(TESSERA), *nocert_args], cwd=pki)
    finally:
        stop(server)
    nocert = (r.stdout + r.stderr).rstrip("\n").split("\n")

    return {
        "steps": [
            {"cmd": "tessera " + " ".join(quote(a) for a in args), "out": ok, "server_push": True},
            {"cmd": "tessera " + " ".join(quote(a) for a in nocert_args), "out": nocert, "server_push": False},
        ]
    }


def capture_ctest():
    build = ROOT / "build"
    r = subprocess.run(["ctest", "--test-dir", str(build)], capture_output=True, text=True, timeout=600)
    lines = [l for l in r.stdout.split("\n") if l.strip()]
    # Keep the first few test lines and the summary; drop the build path header.
    tests = [l.strip() for l in lines if re.match(r"\s*\d+/\d+ Test", l)]
    summary = [l.strip() for l in lines if "tests passed" in l or "Total Test time" in l]
    return {"cmd": "ctest --test-dir build", "tests": tests, "summary": summary}


def html(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def write_fallbacks(data):
    """Writes the no-JS content into index.html between <!-- demo:NAME --> markers."""
    page = ROOT / "site" / "index.html"
    text = page.read_text()
    m = data["multicast"]
    blocks = {
        "xml": html(data["base"]),
        "tampers": "\n".join(
            f'<li><span class="label">{html(t["label"])}</span><pre>{html(chr(10).join(t["output"]))}</pre></li>'
            for t in data["tampers"]),
        "send": html("\n".join(f"$ {s['cmd']}\n" + "\n".join(s["out"]) for s in m["sends"])),
        "listen": html(f"$ {m['listen_cmd']}\n{m['listen_header']}\n" + "\n".join(m["received"])),
        "tls": html("\n".join(f"$ {s['cmd']}\n" + "\n".join(s["out"]) for s in data["tls"]["steps"])),
        "ctest": html(f"$ {data['ctest']['cmd']}\n" + "\n".join(data["ctest"]["tests"][:6]) + "\n...\n"
                      + "\n".join(data["ctest"]["tests"][-2:]) + "\n\n" + "\n".join(data["ctest"]["summary"])),
    }
    for name, body in blocks.items():
        pat = re.compile(rf"(<!-- demo:{name} -->).*?(<!-- /demo:{name} -->)", re.S)
        if not pat.search(text):
            sys.exit(f"index.html has no demo:{name} markers")
        text = pat.sub(lambda mt: mt.group(1) + body + mt.group(2), text)
    page.write_text(text)


def quote(a):
    return f'"{a}"' if re.search(r"\s", a) else a


def main():
    if not TESSERA.exists():
        sys.exit(f"build tessera first: {TESSERA} not found")
    with tempfile.TemporaryDirectory() as d:
        tmp = pathlib.Path(d)
        data = {
            "captured": time.strftime("%Y-%m-%d"),
            "base": BASE,
            "tampers": capture_tampers(tmp),
            "multicast": capture_multicast(tmp),
            "tls": capture_tls(tmp),
            "ctest": capture_ctest(),
        }
    target = pathlib.Path(__file__).with_name("data.js")
    target.write_text("// Generated by capture.py from the real tessera binary. Don't edit by hand.\n"
                      "window.TESSERA_DEMO = " + json.dumps(data, indent=1) + ";\n")
    write_fallbacks(data)
    print(f"wrote {target} and the no-JS fallbacks in site/index.html")


if __name__ == "__main__":
    main()
