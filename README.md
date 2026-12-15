# Tessera

A small C++20 library for **Cursor on Target (CoT)** messages, the XML format that ATAK, WinTAK and TAK Server use to share positions, markers and alerts. It comes with a command-line tool that sends and receives CoT over UDP multicast or a TAK Server.

- **Parse** CoT XML into typed structs. Malformed input never throws: every problem comes back as an issue with a field name.
- **Validate** against the CoT 2.0 base rules: required attributes, type grammar (`a-f-G-U-C`), ISO 8601 times, `stale` after `start`, and lat/lon and error ranges.
- **Write** compact wire XML or indented XML. `<detail>` children the library doesn't model are kept and written back unchanged, so relaying a message never loses data.
- **Send and receive** over the ATAK multicast mesh (`239.2.3.1:6969`), TAK Server over TCP (`8087`), or TLS with client certificates (`8089`).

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

These detail elements are typed: `contact`, `__group`, `track` and `remarks`. Anything else in `<detail>` is kept as raw XML in `Detail::extra`.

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

TAK Server usually starts forwarding other clients' traffic only after it has seen a message from you, so send a report first. If the server's certificate doesn't name its host, add `--no-verify-hostname`. The certificate chain is still checked.

## How it's tested

- 29 Catch2 test cases cover time parsing, real ATAK messages, every validation rule, round trips, escaping, stream framing (fed one byte at a time) and a TCP server that splits a message across reads.
- The multicast loopback test sends and receives on a private group.
- CI builds with `-Werror` on GCC, and runs the tests under AddressSanitizer and UBSan on Clang.
- A libFuzzer target ([`tests/fuzz_parse.cpp`](tests/fuzz_parse.cpp)) checks that `parse` never crashes, and that anything it accepts survives a write and re-parse.
- TLS was checked by hand against `openssl s_server` with mutual TLS: an encrypted client key, a wrong host name and a missing client certificate.

## Security notes

- pugixml doesn't process DTDs, so `<!ENTITY>` tricks (XXE, billion laughs) do nothing. A test checks this.
- The stream framer caps a single message at 1 MiB, so a server that never closes `</event>` can't grow memory without limit.
- Values are escaped on write, so a callsign can't inject markup.

## Not included

TAK Protocol v1 (protobuf), GeoChat, shapes and routes, emergency messages, IPv6 multicast, and Windows. The code is structured so each can be added without changing the existing API.

## License

MIT
