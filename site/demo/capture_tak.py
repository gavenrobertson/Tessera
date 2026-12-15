#!/usr/bin/env python3
"""Record a session through a real TAK Server (taky) for the project page.

Starts taky with TLS and client certificates, has four simulated devices send
positions through it with the real `tessera send`, and records what a fifth
client, a `tessera listen` "tablet", receives. Writes site/demo/picture.js.
The page replays this recording; it never makes up a message.

Usage: python3 site/demo/capture_tak.py [path/to/tessera]   (default: build/tessera)
Needs: a built tessera with TLS, openssl on PATH, and taky:
       pip install taky "setuptools<81"     (or set TAKY=/path/to/taky)
"""
import html, json, math, os, pathlib, re, shutil, socket, subprocess, sys, tempfile, threading, time
import xml.etree.ElementTree as ET

ROOT = pathlib.Path(__file__).resolve().parents[2]
TESSERA = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / "build" / "tessera").resolve()
TAKY = os.environ.get("TAKY") or shutil.which("taky")
PORT = 18089

# Each step is a list of (device, uid, callsign, type, lat, lon, remarks).
# RAVEN-2 leads a patrol north-east and RAVEN-3 follows one leg behind. A
# civilian truck appears, and an unknown contact is reported in a treeline and
# then reported again, under the same uid, as hostile.
ROUTE = [(34.7262, -86.5958), (34.7281, -86.5931), (34.7297, -86.5899), (34.7318, -86.5874),
         (34.7339, -86.5851), (34.7357, -86.5822), (34.7372, -86.5797)]
STEPS = []
for i, (lat, lon) in enumerate(ROUTE):
    step = [("RAVEN-2", "ANDROID-RAVEN-2", "RAVEN-2", "a-f-G-U-C", lat, lon, None)]
    if i > 0:
        flat, flon = ROUTE[i - 1]
        step.append(("RAVEN-3", "ANDROID-RAVEN-3", "RAVEN-3", "a-f-G-U-C", flat - 0.0004, flon - 0.0003, None))
    if i == 1:
        step.append(("RAVEN-3", "MARKER-TRUCK-7", "TRUCK-7", "a-n-G", 34.7302, -86.5961, "white pickup, two occupants"))
    if i == 3:
        step.append(("RAVEN-2", "MARKER-TGT-01", "TGT-01", "a-u-G", 34.7398, -86.5779, "movement in the treeline"))
    if i == 5:
        step.append(("RAVEN-2", "MARKER-TGT-01", "TGT-01", "a-h-G", 34.7401, -86.5771, "confirmed hostile, two vehicles"))
    STEPS.append(step)
TOTAL = sum(len(s) for s in STEPS)


def sh(*args, cwd):
    subprocess.run(args, cwd=cwd, check=True, capture_output=True, timeout=60)


def make_pki(d, users):
    sh("openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", "ca.key", "-out", "ca.pem",
       "-days", "2", "-subj", "/CN=Demo TAK CA", cwd=d)
    sh("openssl", "req", "-newkey", "rsa:2048", "-nodes", "-keyout", "server.key", "-out", "server.csr",
       "-subj", "/CN=localhost", cwd=d)
    (d / "san.ext").write_text("subjectAltName=DNS:localhost,IP:127.0.0.1\n")
    sh("openssl", "x509", "-req", "-in", "server.csr", "-CA", "ca.pem", "-CAkey", "ca.key", "-CAcreateserial",
       "-out", "server.pem", "-days", "2", "-extfile", "san.ext", cwd=d)
    for u in users:
        sh("openssl", "req", "-newkey", "rsa:2048", "-nodes", "-keyout", f"{u}.key", "-out", f"{u}.csr",
           "-subj", f"/CN={u}", cwd=d)
        sh("openssl", "x509", "-req", "-in", f"{u}.csr", "-CA", "ca.pem", "-CAkey", "ca.key", "-CAcreateserial",
           "-out", f"{u}.pem", "-days", "2", cwd=d)


def start_taky(d):
    (d / "taky.conf").write_text(f"""[taky]
hostname = localhost
node_id = TESSERA-DEMO
bind_ip = 127.0.0.1
public_ip = 127.0.0.1
root_dir = {d}
[cot_server]
port = {PORT}
[ssl]
enabled = true
client_cert_required = true
ca = {d}/ca.pem
ca_key = {d}/ca.key
cert = {d}/server.pem
key = {d}/server.key
cert_db = {d}/cert-db.txt
""")
    (d / "cert-db.txt").touch()
    log = open(d / "taky.log", "w")
    proc = subprocess.Popen([TAKY, "-c", "taky.conf", "-l", "info"], cwd=d, stdout=log, stderr=subprocess.STDOUT)
    for _ in range(50):
        try:
            socket.create_connection(("127.0.0.1", PORT), timeout=0.2).close()
            return proc
        except OSError:
            time.sleep(0.1)
    proc.kill()
    sys.exit("taky didn't start; see its log:\n" + (d / "taky.log").read_text())


def tls_args(user):
    return ["--cert", f"{user}.pem", "--key", f"{user}.key", "--ca", "ca.pem"]


class Listener:
    """A `tessera listen` client whose output lines are timestamped as they arrive."""

    def __init__(self, d, user, raw, t0):
        self.cmd = ["tessera", "listen", "--from", f"tls://localhost:{PORT}", *tls_args(user), "--count", str(TOTAL)]
        if raw:
            self.cmd.append("--raw")
        self.lines = []
        self.connected = threading.Event()
        self.proc = subprocess.Popen([str(TESSERA), *self.cmd[1:]], cwd=d, stdout=subprocess.PIPE,
                                     stderr=subprocess.STDOUT, text=True)
        self.thread = threading.Thread(target=self._read, args=(t0,), daemon=True)
        self.thread.start()

    def _read(self, t0):
        for line in self.proc.stdout:
            if line.startswith("listening on"):  # printed once connect() has returned
                self.connected.set()
            self.lines.append((round(time.monotonic() - t0, 3), line.rstrip("\n")))

    def wait_connected(self):
        if not self.connected.wait(timeout=15):
            sys.exit("a listener didn't connect to taky:\n" + "\n".join(l for _, l in self.lines))
        time.sleep(0.3)  # the server registers the client just after the handshake

    def wait(self):
        try:
            self.proc.wait(timeout=30)
        except subprocess.TimeoutExpired:
            sys.exit(f"a listener got {len(self.lines)} lines and then nothing for 30 s")
        self.thread.join(timeout=5)

    def stop(self):
        if self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()


def events_from_raw(lines):
    """Splits the raw listener output into (arrival time, XML) per event."""
    out, buf = [], []
    for t, line in lines:
        if not buf and "<event" not in line and "<?xml" not in line:
            continue
        buf.append(line)
        if "</event>" in line or re.search(r"<event[^>]*/>", line):
            out.append((t, "\n".join(buf)))
            buf = []
    return out


def describe(xml):
    ev = ET.fromstring(xml.split("?>", 1)[-1] if xml.startswith("<?xml") else xml)
    pt = ev.find("point")
    contact = ev.find("detail/contact")
    remarks = ev.find("detail/remarks")
    return {"uid": ev.get("uid"), "type": ev.get("type"),
            "callsign": contact.get("callsign") if contact is not None else ev.get("uid"),
            "lat": float(pt.get("lat")), "lon": float(pt.get("lon")),
            "remarks": remarks.text if remarks is not None else None}


M_PER_DEG = 111_320.0


def project(messages):
    """Places every report on a square map sheet, in percent of its side.

    Adds x and y to each message and returns the sheet: its side in metres and
    the grid spacing, so the page draws the same map with or without JS."""
    lat0 = sum(m["lat"] for m in messages) / len(messages)
    kx = M_PER_DEG * math.cos(math.radians(lat0))
    xs = [m["lon"] * kx for m in messages]
    ys = [m["lat"] * M_PER_DEG for m in messages]
    side = max(max(xs) - min(xs), max(ys) - min(ys)) * 1.35
    cx, cy = (max(xs) + min(xs)) / 2, (max(ys) + min(ys)) / 2
    for m, x, y in zip(messages, xs, ys):
        m["x"] = round((x - cx) / side * 100 + 50, 2)
        m["y"] = round(50 - (y - cy) / side * 100, 2)
    return {"side_m": round(side), "grid_m": 250}


AFFILIATION = {"f": "friend", "h": "hostile", "n": "neutral", "u": "unknown"}


def affiliation(cot_type):
    return AFFILIATION.get(cot_type[2:3], "unknown") if cot_type.startswith("a-") else "unknown"


FRAMES = {  # the legend's MIL-STD-2525 frames, in a 100 x 100 box
    "friend": '<rect class="f-friend" x="8" y="22" width="84" height="56"/><path class="glyph" d="M8 22L92 78M92 22L8 78"/>',
    "hostile": '<polygon class="f-hostile" points="50,6 94,50 50,94 6,50"/>',
    "neutral": '<rect class="f-neutral" x="14" y="14" width="72" height="72"/>',
    "unknown": '<path class="f-unknown" d="M30 30A20 20 0 0 1 70 30A20 20 0 0 1 70 70A20 20 0 0 1 30 70A20 20 0 0 1 30 30Z"/>',
}


def write_fallbacks(data):
    """The final picture and the full log, for visitors without JS."""
    last, trails = {}, {}
    for m in data["messages"]:
        last[m["uid"]] = m
        trails.setdefault(m["uid"], []).append(f'{m["x"]},{m["y"]}')
    # Breadcrumbs for the friendly devices only, the second one dotted, as app.js draws them.
    friends = [uid for uid in trails if affiliation(last[uid]["type"]) == "friend"]
    trail_svg = "".join(
        f'<polyline class="trail t-friend{" alt" if i % 2 else ""}" points="{" ".join(trails[uid])}"/>'
        for i, uid in enumerate(friends) if len(trails[uid]) > 1)
    units = "".join(
        f'<span class="unit{" flip" if m["x"] > 70 else ""}" style="left:{m["x"]}%;top:{m["y"]}%">'
        f'<svg class="frame" viewBox="0 0 100 100" aria-hidden="true">{FRAMES[affiliation(m["type"])]}</svg>'
        f'<span class="unit-label">{html.escape(m["callsign"])}</span></span>'
        for m in last.values())
    log = "\n".join([f"$ {' '.join(data['listen_cmd'])}", data["listen_header"], *(m["line"] for m in data["messages"])])
    blocks = {
        "picture-map": f'<svg class="trails" viewBox="0 0 100 100" preserveAspectRatio="none" aria-hidden="true">{trail_svg}</svg>{units}',
        "picture-log": html.escape(log, quote=False),
    }
    page = ROOT / "site" / "index.html"
    text = page.read_text()
    cell = round(data["sheet"]["grid_m"] / data["sheet"]["side_m"] * 100, 3)
    text, n = re.subn(r'<div class="map"[^>]*>', '<div class="map" role="group" aria-label="Map of what the tablet '
                      f'received" style="--cell: {cell}%">', text)
    if n != 1:
        sys.exit("index.html has no map element")
    for name, body in blocks.items():
        pat = re.compile(rf"(<!-- demo:{name} -->).*?(<!-- /demo:{name} -->)", re.S)
        if not pat.search(text):
            sys.exit(f"index.html has no demo:{name} markers")
        text = pat.sub(lambda mt: mt.group(1) + body + mt.group(2), text)
    page.write_text(text)


def main():
    if not TESSERA.exists():
        sys.exit(f"build tessera first: {TESSERA} not found")
    if not TAKY:
        sys.exit('taky not found: pip install taky "setuptools<81", or set TAKY')
    version = subprocess.run([sys.executable, TAKY, "--version"] if TAKY.endswith(".py") else [TAKY, "--version"],
                             capture_output=True, text=True).stdout.strip().replace(" version", "") or "taky"
    devices = ["RAVEN-2", "RAVEN-3", "TABLET"]
    with tempfile.TemporaryDirectory() as tmp:
        d = pathlib.Path(tmp)
        make_pki(d, devices)
        taky = start_taky(d)
        listeners = []
        try:
            t0 = time.monotonic()
            summary = Listener(d, "TABLET", False, t0)
            raw = Listener(d, "TABLET", True, t0)
            listeners = [summary, raw]
            for listener in listeners:
                listener.wait_connected()
            sends = []
            for i, step in enumerate(STEPS):
                for device, uid, callsign, cot_type, lat, lon, remarks in step:
                    cmd = ["tessera", "send", "--to", f"tls://localhost:{PORT}", *tls_args(device),
                           "--uid", uid, "--callsign", callsign, "--type", cot_type,
                           "--lat", f"{lat:.4f}", "--lon", f"{lon:.4f}"]
                    if remarks:
                        cmd += ["--remarks", remarks]
                    sent_at = round(time.monotonic() - t0, 3)
                    r = subprocess.run([str(TESSERA), *cmd[1:]], cwd=d, capture_output=True, text=True, timeout=30)
                    if r.returncode != 0:
                        sys.exit(f"send failed: {r.stdout}{r.stderr}")
                    sends.append({"step": i, "device": device, "t": sent_at, "cmd": cmd,
                                  "out": (r.stdout + r.stderr).strip()})
                    time.sleep(0.3)
                time.sleep(0.7)
            summary.wait()
            raw.wait()
        finally:
            for listener in listeners:
                listener.stop()
            taky.terminate()
            try:
                taky.wait(timeout=10)
            except subprocess.TimeoutExpired:
                taky.kill()
                taky.wait()
        server_log = [l.replace(str(d), "<tmp>") for l in (d / "taky.log").read_text().splitlines()
                      if "COTServer" in l and "certificate" not in l]

    received = events_from_raw(raw.lines)
    lines = [l for l in summary.lines if not l[1].startswith("listening on")]
    if len(received) != TOTAL or len(lines) != TOTAL:
        sys.exit(f"expected {TOTAL} messages, got {len(received)} raw and {len(lines)} summary lines")
    messages = []
    for send, (t, xml), (_, line) in zip(sends, received, lines):
        info = describe(xml)
        if info["uid"] != send["cmd"][send["cmd"].index("--uid") + 1]:
            sys.exit("the relayed messages arrived out of order")
        messages.append({**info, "device": send["device"], "step": send["step"], "sent": send["t"],
                         "received": t, "cmd": send["cmd"], "sent_out": send["out"], "line": line, "xml": xml})

    sheet = project(messages)
    for m in messages:
        m["affiliation"] = affiliation(m["type"])
    data = {
        "captured": time.strftime("%Y-%m-%d"),
        "sheet": sheet,
        "server": version,
        "listen_cmd": summary.cmd,
        "listen_header": next(l for _, l in summary.lines if l.startswith("listening on")),
        "server_log": server_log[:12],
        "messages": messages,
    }
    target = pathlib.Path(__file__).with_name("picture.js")
    target.write_text("// Generated by capture_tak.py from a real taky session. Don't edit by hand.\n"
                      "window.TESSERA_PICTURE = " + json.dumps(data, indent=1) + ";\n")
    write_fallbacks(data)
    print(f"wrote {target} and the no-JS picture in site/index.html: {len(messages)} messages through {version}")


if __name__ == "__main__":
    main()
