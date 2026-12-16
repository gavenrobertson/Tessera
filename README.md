<img src="site/brand/logo.svg" alt="Tessera" height="56">

# Tessera

A small C++20 library for **Cursor on Target (CoT)** messages, the XML format that ATAK, WinTAK and TAK Server use to share positions, markers and alerts. It comes with a command-line tool that sends and receives CoT over UDP multicast or a TAK Server.

- **Parse** CoT XML into typed structs. Malformed input never throws: every problem comes back as an issue with a field name.
- **Validate** against the CoT 2.0 base rules: required attributes, type grammar (`a-f-G-U-C`), ISO 8601 times, `stale` after `start`, and lat/lon and error ranges.
- **Write** compact wire XML or indented XML. `<detail>` children the library doesn't model are kept and written back unchanged, so relaying a message never loses data.
- **Send and receive** over the ATAK multicast mesh (`239.2.3.1:6969`), TAK Server over TCP (`8087`), or TLS with client certificates (`8089`).

## Project page

`site/` is a static one-page site for the project. Open `site/index.html` through any static server, for example:

```bash
python3 -m http.server -d site 8000
```

Its demo output comes from the real binary. After changing the library, run this to regenerate it:

```bash
python3 site/demo/capture.py
```

The "Live picture" section replays a session recorded through the official TAK Server 5.7, built from the TAK Product Center's source (see [takserver/README.md](takserver/README.md)). Two simulated phones each hold one `tessera send --stream` connection and send 16 reports between them over mutual TLS, and a `tessera listen` tablet records what the server relays. To record it again with the server running:

```bash
TAK_SERVER=localhost:8089 TAK_CERTS=build-takserver/run/certs/files python3 site/demo/capture_tak.py
```

Under it, two screenshots of TAK Server's own admin console (Client Dashboard and Metrics Dashboard) show a live run from the server's side, in `site/img/`.

Without `TAK_SERVER`, the script starts [taky](https://pypi.org/project/taky/), a small open-source TAK server, instead (`pip install taky "setuptools<81"`).

"Write your own" in Break the tablet runs `src/cot.cpp` in the browser, compiled to WebAssembly. Rebuild it with [Emscripten](https://emscripten.org) after changing the parser:

```bash
sh wasm/build.sh
```

It is live at <https://tessera.gaven-robertson.workers.dev>. To deploy it as a Cloudflare Worker, pack `site/` into one script and deploy it:

```bash
node scripts/build-worker.mjs && npx wrangler deploy
```

## Build

You need CMake 3.20+, GCC 11+ or Clang 14+, and optionally OpenSSL for TLS. pugixml and Catch2 are fetched automatically if they aren't installed.

```bash
cmake -S . -B build
```

```bash
cmake --build build
```

```bash
ctest --test-dir build --output-on-failure
```

It runs on Linux and macOS.

## The library

```cpp
#include <tessera/cot.hpp>
using namespace tessera;

auto report = cot::make_position_report("ANDROID-0001", "RAVEN-2", 34.7304, -86.5861);
report.detail.remarks = "on the ridge";
std::string xml = cot::to_xml(report);

auto parsed = cot::parse(xml);
if (!parsed.ok()) {
    for (auto& issue : parsed.issues) std::cerr << issue.field << ": " << issue.message << '\n';
}
```

The full example is in [`examples/position_report.cpp`](examples/position_report.cpp). The public API is in two headers: [`cot.hpp`](include/tessera/cot.hpp) for the model and [`net.hpp`](include/tessera/net.hpp) for networking.

These detail elements are typed: `contact`, `__group`, `track` and `remarks`. Their other attributes (such as `phone`, or ATAK's `source` on remarks) are kept in `other`. Any other element in `<detail>` is kept as raw XML in `Detail::extra`.

## The tool

```bash
tessera validate examples/broken.xml
```
```
error    uid: uid is empty
error    type: type 'a--G' is not a dash-separated CoT type such as a-f-G-U-C
error    lat: lat 95 is outside -90..90
error    ce: ce -1 must be zero or more
error    stale: stale 2026-12-15T18:29:00.000Z is not after start 2026-12-15T18:30:00.000Z
examples/broken.xml: invalid
```

Send a position report every 5 seconds, and watch the mesh in another terminal:

```bash
tessera send --lat 34.7304 --lon -86.5861 --callsign RAVEN-2 --count 10
```

```bash
tessera listen
```
```
listening on mcast://239.2.3.1:6969 (Ctrl+C to stop)
18:32:44Z  a-f-G-U-C  RAVEN-2  34.73040,-86.58610  tessera-163e4819
18:31:12Z  a-h-G-E-V  Vehicle 1  34.74110,-86.60120  marker-7f3a  "Two vehicles, heading west on the access road."
```

### With a TAK Server

Plain TCP:

```bash
tessera listen --from tcp://tak.example.org
```

TLS uses the client certificate from your TAK Server's data package. Convert the `.p12` to PEM first:

```bash
openssl pkcs12 -in user.p12 -out user.pem -clcerts -nokeys
```

```bash
openssl pkcs12 -in user.p12 -out user.key -nocerts
```

```bash
openssl pkcs12 -in truststore-root.p12 -out ca.pem -nokeys
```

```bash
tessera send --to tls://tak.example.org --cert user.pem --key user.key --key-password atakatak --ca ca.pem --lat 34.73 --lon -86.58 --callsign RAVEN-2
```

To send many reports over one connection, as a device stays connected, pipe CoT into `--stream`. Each event is checked, and an invalid one is skipped:

```bash
cat reports.xml | tessera send --stream --to tls://tak.example.org --cert user.pem --key user.key --key-password atakatak --ca ca.pem
```

TAK Server drops a report from a client that connects, sends and hangs up before the server has set up its subscription. So `tessera send` first waits up to 1.5 s for the server's protocol message, and prints the version it names (`connected to TAK Server 5.7-RELEASE-14-release`). TAK Server usually starts forwarding other clients' traffic only after it has seen a message from you, so send a report first. If the server's certificate doesn't name its host, add `--no-verify-hostname`. The certificate chain is still checked.

## How it's tested

- 36 Catch2 test cases cover time parsing, real ATAK messages, every validation rule, round trips, escaping, stream framing (fed one byte at a time, with `</event>` hidden in CDATA and comments) and a TCP server that splits a message across reads.
- The multicast loopback test sends and receives on a private group.
- CI builds with `-Werror` on GCC, and runs the tests under AddressSanitizer and UBSan on Clang.
- A libFuzzer target ([`tests/fuzz_parse.cpp`](tests/fuzz_parse.cpp)) checks that `parse` never crashes, and that anything it accepts survives a write and re-parse.
- TLS was checked by hand against `openssl s_server` with mutual TLS. The cases: an encrypted client key, a wrong host name, a missing client certificate, a server that stays silent, and a server that hangs up mid-send.
- An independent review found 10 issues, listed below. Each is fixed and has a regression test where one is practical.

## Security notes

- pugixml doesn't process DTDs, so `<!ENTITY>` tricks (XXE, billion laughs) do nothing. A test checks this.
- The stream framer caps a single message at 1 MiB, so a server that never closes `</event>` can't grow memory without limit.
- Values are escaped on write, so a callsign can't inject markup.
- A document with a second root element, a repeated attribute, or a control character that XML 1.0 forbids is rejected. Other parsers, TAK Server included, would read such a document differently.
- `tessera listen` replaces control characters before printing, so a message on the mesh can't send terminal escape sequences or forge extra lines.
- Sockets are non-blocking with deadlines. Connecting and the TLS handshake time out after 10 s, and a silent or half-open server can't hang `receive`. A peer that hangs up produces an error, not a SIGPIPE crash.

## Review fixes

An independent review of the first version found these. All are fixed:

1. A quiet TLS 1.3 server could make `receive` block forever. The cause was session tickets read on a blocking socket.
2. A TLS peer that hung up killed the process with SIGPIPE.
3. `listen` printed control characters from the network straight to the terminal.
4. Relaying dropped unmodelled attributes on `contact`, `__group`, `track` and `remarks`.
5. `parse` accepted a second root element and repeated attributes.
6. The stream framer split events on a `</event>` inside CDATA or a comment, and mishandled `<event/>`.
7. CLI numbers like `nan` or `1e30` went through undefined float-to-int casts, and `send` sent messages that had failed validation.
8. There was no connect or handshake timeout.
9. IPv6 endpoints weren't parsed.
10. The framer recursed once per oversized event.

## Not included

TAK Protocol v1 (protobuf), GeoChat, shapes and routes, emergency messages, IPv6 multicast, and Windows. The code is structured so each can be added without changing the existing API.

## License

MIT
