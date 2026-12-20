#!/usr/bin/env python3
"""Record a session through a TAK Server for the project page.

Two simulated phones send positions through the server with the real
`tessera send`, and a third client, a `tessera listen` "tablet", records what
the server relays. Writes site/demo/picture.js. The page replays this
recording; it never makes up a message.

Two servers are supported:
- The official TAK Server (see takserver/README.md), already running. Set
  TAK_SERVER=localhost:8089 and TAK_CERTS to its certs/files folder, which must
  hold RAVEN-2, RAVEN-3 and TABLET client certificates made by its makeCert.sh.
- taky, an open-source TAK Server, started here with a temporary PKI. This is
  the default: pip install taky "setuptools<81" (or set TAKY=/path/to/taky).

Usage: python3 site/demo/capture_tak.py [path/to/tessera]   (default: build/tessera)
Needs: a built tessera with TLS, and openssl on PATH for the taky mode.
"""
import html, json, math, os, pathlib, re, shutil, socket, subprocess, sys, tempfile, threading, time
import xml.etree.ElementTree as ET

ROOT = pathlib.Path(__file__).resolve().parents[2]
TESSERA = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / "build" / "tessera").resolve()
TAKY = os.environ.get("TAKY") or shutil.which("taky")
TAK_SERVER = os.environ.get("TAK_SERVER")  # host:port of a running official TAK Server
TAK_CERTS = os.environ.get("TAK_CERTS")
HOST, PORT = (TAK_SERVER.rsplit(":", 1)[0], int(TAK_SERVER.rsplit(":", 1)[1])) if TAK_SERVER else ("localhost", 18089)
KEY_PASSWORD = "atakatak"  # TAK Server's makeCert.sh default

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
    args = ["--cert", f"{user}.pem", "--key", f"{user}.key"]
    if TAK_SERVER:
        args += ["--key-password", KEY_PASSWORD]
    return args + ["--ca", "ca.pem"]


def is_control(cot_type):
    """TAK Server's own messages, such as t-x-takp-v (protocol support), aren't reports."""
    return cot_type.startswith("t-x-")


class Listener:
    """A `tessera listen` client whose output lines are timestamped as they arrive."""

    def __init__(self, d, user, raw, t0):
        self.cmd = ["tessera", "listen", "--from", f"tls://{HOST}:{PORT}", *tls_args(user)]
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
            sys.exit("a listener didn't connect to the server:\n" + "\n".join(l for _, l in self.lines))
        time.sleep(1.0)  # the server sets up the client's subscription just after the handshake

    def wait_for(self, done):
        """Waits until done(lines) is true, then stops the listener."""
        deadline = time.monotonic() + 30
        while not done(self.lines):
            if time.monotonic() > deadline:
                self.stop()
                sys.exit(f"a listener got {len(self.lines)} lines and then nothing for 30 s")
            time.sleep(0.1)
        self.stop()
        self.thread.join(timeout=5)

    def stop(self):
        if self.proc.poll() is None:
            self.proc.terminate()  # tessera stops cleanly on SIGTERM
            try:
                self.proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait()


class Device:
    """A phone that stays connected, as ATAK does: one `tessera send --stream`
    process for the whole session. Each report written to its stdin is checked
    by tessera, written out by its writer and sent over the same connection."""

    def __init__(self, d, name, t0):
        self.name = name
        self.cmd = ["tessera", "send", "--stream", "--to", f"tls://{HOST}:{PORT}", *tls_args(name)]
        self.sent = []  # (time, line) for every "sent N bytes" line
        self.other = []
        self.proc = subprocess.Popen([str(TESSERA), *self.cmd[1:]], cwd=d, stdin=subprocess.PIPE,
                                     stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        self.thread = threading.Thread(target=self._read, args=(t0,), daemon=True)
        self.thread.start()

    def _read(self, t0):
        for line in self.proc.stdout:
            entry = (round(time.monotonic() - t0, 3), line.rstrip("\n"))
            (self.sent if line.startswith("sent ") else self.other).append(entry)

    def send(self, xml):
        """Hands tessera one report and waits until it says it has sent it."""
        before = len(self.sent)
        self.proc.stdin.write(xml + "\n")
        self.proc.stdin.flush()
        deadline = time.monotonic() + 10
        while len(self.sent) == before:
            if self.proc.poll() is not None or time.monotonic() > deadline:
                sys.exit(f"{self.name} didn't send: " + "\n".join(l for _, l in self.other))
            time.sleep(0.01)
        return self.sent[-1]

    def stop(self):
        if self.proc.poll() is None:
            try:
                self.proc.stdin.close()  # end of input: tessera closes the connection and exits
                self.proc.wait(timeout=5)
            except (OSError, subprocess.TimeoutExpired):
                self.proc.kill()
                self.proc.wait()
        self.thread.join(timeout=5)


def iso(t):
    return time.strftime("%Y-%m-%dT%H:%M:%S", time.gmtime(t)) + f".{int(t * 1000) % 1000:03d}Z"


def report(uid, callsign, cot_type, lat, lon, remarks):
    """A position report shaped like the ones `tessera send --lat --lon` builds."""
    now = time.time()
    detail = f'<contact callsign="{html.escape(callsign)}"/>'
    if remarks:
        detail += f"<remarks>{html.escape(remarks, quote=False)}</remarks>"
    return (f'<event version="2.0" uid="{html.escape(uid)}" type="{cot_type}" how="m-g" time="{iso(now)}" '
            f'start="{iso(now)}" stale="{iso(now + 60)}"><point lat="{lat:.4f}" lon="{lon:.4f}" hae="9999999.0" '
            f'ce="9999999.0" le="9999999.0"/><detail>{detail}</detail></event>')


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
    # The same row markup app.js's logLine builds, so wrapped lines get the
    # hanging indent without JS too. Block rows, so no newlines between them.
    rows = [(f"$ {' '.join(data['listen_cmd'])}", "row prompt"), (data["listen_header"], "row dim"),
            *((m["line"], "row") for m in data["messages"])]
    log = "".join(f'<span class="{cls}">{html.escape(line, quote=False)}</span>' for line, cls in rows)
    blocks = {
        "picture-map": f'<svg class="trails" viewBox="0 0 100 100" preserveAspectRatio="none" aria-hidden="true">{trail_svg}</svg>{units}',
        "picture-log": log,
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


SUMMARY = re.compile(r"^\d\d:\d\d:\d\dZ  (\S+)  ")


def summary_reports(lines):
    """The report lines `tessera listen` printed, without its own notes
    (listening on, issues, unreadable messages) or the server's control messages."""
    return [l for l in lines if (m := SUMMARY.match(l[1])) and not is_control(m.group(1))]


def raw_reports(lines):
    return [e for e in events_from_raw(lines) if not is_control(describe(e[1])["type"])]


def main():
    if not TESSERA.exists():
        sys.exit(f"build tessera first: {TESSERA} not found")
    devices = ["RAVEN-2", "RAVEN-3", "TABLET"]
    if TAK_SERVER:
        if not TAK_CERTS:
            sys.exit("set TAK_CERTS to the TAK Server's certs/files folder")
        version = "TAK Server"
    else:
        if not TAKY:
            sys.exit('taky not found: pip install taky "setuptools<81", or set TAKY')
        version = subprocess.run([sys.executable, TAKY, "--version"] if TAKY.endswith(".py") else [TAKY, "--version"],
                                 capture_output=True, text=True).stdout.strip().replace(" version", "") or "taky"
    with tempfile.TemporaryDirectory() as tmp:
        d = pathlib.Path(tmp)
        if TAK_SERVER:
            for name in ["ca.pem", *(f"{u}.{ext}" for u in devices for ext in ("pem", "key"))]:
                shutil.copy(pathlib.Path(TAK_CERTS) / name, d / name)
            taky = None
        else:
            make_pki(d, devices)
            taky = start_taky(d)
        listeners, phones = [], {}
        try:
            t0 = time.monotonic()
            summary = Listener(d, "TABLET", False, t0)
            raw = Listener(d, "TABLET", True, t0)
            listeners = [summary, raw]
            for listener in listeners:
                listener.wait_connected()
            phones = {name: Device(d, name, t0) for name in ("RAVEN-2", "RAVEN-3")}
            time.sleep(2.5)  # both phones connected and set up by the server
            sends = []
            for i, step in enumerate(STEPS):
                for device, uid, callsign, cot_type, lat, lon, remarks in step:
                    sent_at, out = phones[device].send(report(uid, callsign, cot_type, lat, lon, remarks))
                    sends.append({"step": i, "device": device, "uid": uid, "t": sent_at, "out": out})
                    time.sleep(0.3)
                time.sleep(0.7)
            summary.wait_for(lambda lines: len(summary_reports(lines)) >= TOTAL)
            raw.wait_for(lambda lines: len(raw_reports(lines)) >= TOTAL)
        finally:
            for phone in phones.values():  # hang up only once the tablet has everything
                phone.stop()
            for listener in listeners:
                listener.stop()
            if taky:
                taky.terminate()
                try:
                    taky.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    taky.kill()
                    taky.wait()
        server_log = [] if TAK_SERVER else [
            l.replace(str(d), "<tmp>") for l in (d / "taky.log").read_text().splitlines()
            if "COTServer" in l and "certificate" not in l]

    # What the server said about itself, from its own messages to the tablet.
    hello = next((x for _, x in events_from_raw(raw.lines) if describe(x)["type"] == "t-x-takp-v"), None)
    if hello:
        m = re.search(r'serverVersion="([^"]+)"', hello)
        version = "TAK Server " + (m.group(1).removesuffix("-release") if m else "")
    received = raw_reports(raw.lines)
    lines = summary_reports(summary.lines)
    if len(received) != TOTAL or len(lines) != TOTAL:
        sys.exit(f"expected {TOTAL} messages, got {len(received)} raw and {len(lines)} summary lines")
    messages = []
    for send, (t, xml), (_, line) in zip(sends, received, lines):
        info = describe(xml)
        if info["uid"] != send["uid"]:
            sys.exit("the relayed messages arrived out of order")
        messages.append({**info, "device": send["device"], "step": send["step"], "sent": send["t"],
                         "received": t, "sent_out": send["out"], "line": line, "xml": xml})

    sheet = project(messages)
    for m in messages:
        m["affiliation"] = affiliation(m["type"])
    data = {
        "captured": time.strftime("%Y-%m-%d"),
        "sheet": sheet,
        "server": version,
        "server_hello": hello,
        "control_lines": [l for _, l in summary.lines if not l.startswith("listening on") and is_control(l.split()[1])],
        "listen_cmd": summary.cmd,
        "send_cmds": {name: phone.cmd for name, phone in phones.items()},
        "listen_header": next(l for _, l in summary.lines if l.startswith("listening on")),
        "server_log": server_log[:12],
        "messages": messages,
    }
    target = pathlib.Path(__file__).with_name("picture.js")
    target.write_text(f"// Generated by capture_tak.py from a real session through {version}. Don't edit by hand.\n"
                      "window.TESSERA_PICTURE = " + json.dumps(data, indent=1) + ";\n")
    write_fallbacks(data)
    print(f"wrote {target} and the no-JS picture in site/index.html: {len(messages)} messages through {version}")


if __name__ == "__main__":
    main()
