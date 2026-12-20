<img src="site/brand/logo.svg" alt="Tessera" height="56">

# Tessera

A small C++20 library for **Cursor on Target (CoT)** messages, the XML format that ATAK, WinTAK and TAK Server use to share positions, markers and alerts. It comes with a command-line tool that sends and receives CoT over UDP multicast or a TAK Server.

- **Parse** CoT XML into typed structs. Malformed input never throws: every problem comes back as an issue with a field name.
- **Validate** against the CoT 2.0 base rules: required attributes, type grammar (`a-f-G-U-C`), ISO 8601 times, `stale` after `start`, and lat/lon and error ranges.
- **Write** compact wire XML or indented XML. Attributes and elements the library doesn't model are kept and written back, so relaying a message keeps every element and attribute. The one exception is markup nested inside a modelled element (such as tags inside `<remarks>`), which is dropped with a warning.
- **Send and receive** over the ATAK multicast mesh (`239.2.3.1:6969`), TAK Server over TCP (`8087`), or TLS with client certificates (`8089`).

It's tested against real ATAK messages and the official TAK Server 5.7, fuzzed, and was fixed after an independent review found 10 bugs.

**Project page:** <https://tessera.gaven-robertson.workers.dev>

---

## Contents

- [Quick start](#quick-start)
- [CoT in two minutes](#cot-in-two-minutes)
- [Build](#build)
  - [Requirements](#requirements)
  - [CMake options](#cmake-options)
  - [What gets built](#what-gets-built)
  - [Using Tessera in your own project](#using-tessera-in-your-own-project)
- [The library](#the-library)
  - [The event model](#the-event-model)
  - [Parsing](#parsing)
  - [Validation rules](#validation-rules)
  - [Times](#times)
  - [Writing](#writing)
  - [Networking](#networking)
- [The `tessera` tool](#the-tessera-tool)
  - [`validate`](#validate)
  - [`send`](#send)
  - [`listen`](#listen)
  - [Endpoints and connection options](#endpoints-and-connection-options)
  - [Exit codes and output streams](#exit-codes-and-output-streams)
- [With a TAK Server](#with-a-tak-server)
  - [Connecting](#connecting)
  - [How TAK Server behaves](#how-tak-server-behaves)
  - [Running the official TAK Server locally](#running-the-official-tak-server-locally)
- [Project page](#project-page)
- [How it's tested](#how-its-tested)
- [Security notes](#security-notes)
- [Review fixes](#review-fixes)
- [Repository layout](#repository-layout)
- [Troubleshooting](#troubleshooting)
- [Not included](#not-included)
- [How this repo was made](#how-this-repo-was-made)
- [License](#license)

---

## Quick start

```bash
git clone https://github.com/gavenrobertson/Tessera.git && cd Tessera
```

```bash
cmake -S . -B build && cmake --build build
```

```bash
ctest --test-dir build --output-on-failure
```

Check a message:

```bash
build/tessera validate examples/broken.xml
```
```
error    uid: uid is empty
error    type: type 'a--G' is not a dash-separated CoT type such as a-f-G-U-C
error    lat: lat 95 is outside -90..90
error    ce: ce -1 must be zero or more
error    stale: stale 2026-12-15T18:29:00.000Z is not after start 2026-12-15T18:30:00.000Z
examples/broken.xml: invalid
```

Watch the mesh in one terminal:

```bash
build/tessera listen
```

Send a position report from another:

```bash
build/tessera send --lat 34.7304 --lon -86.5861 --callsign RAVEN-2 --count 10
```

The first terminal prints a line per report:

```
listening on mcast://239.2.3.1:6969 (Ctrl+C to stop)
18:32:44Z  a-f-G-U-C  RAVEN-2  34.73040,-86.58610  tessera-163e4819
```

Any ATAK device on the same network segment sees RAVEN-2 on its map.

---

## CoT in two minutes

A CoT message is one `<event>`: who or what, where, and for how long that's true.

```xml
<event version="2.0" uid="ANDROID-589520ccfcd20f01" type="a-f-G-U-C" how="h-e"
       time="2026-12-15T18:30:00.000Z" start="2026-12-15T18:30:00.000Z" stale="2026-12-15T18:36:00.000Z">
  <point lat="34.7304" lon="-86.5861" hae="190.4" ce="9.9" le="9999999.0"/>
  <detail>
    <contact callsign="RAVEN-2" endpoint="192.168.1.24:4242:tcp"/>
    <__group name="Cyan" role="Team Lead"/>
    <track course="271.5" speed="1.2"/>
  </detail>
</event>
```

| Part | Meaning |
|---|---|
| `uid` | A stable id for the thing described. A later event with the same `uid` updates it. |
| `type` | What it is, as dash-separated codes. `a-f-G-U-C` reads *atom, friendly, Ground, Unit, Combat*. |
| `how` | How the position was made: `m-g` is machine GPS, `h-e` is a human estimate. |
| `time` | When the message was made. |
| `start` / `stale` | The window in which it's true. After `stale`, clients grey it out or drop it. |
| `point` | WGS 84 `lat`/`lon` in degrees, `hae` (height above the ellipsoid), and `ce`/`le` (horizontal and vertical error), in metres. `9999999` means unknown. |
| `detail` | Everything else: callsign, team, course and speed, remarks, and app-specific elements such as ATAK's `takv` and `status`. |

The second letter of an `a-` type is the **affiliation**: `f` friend, `h` hostile, `n` neutral, `u` unknown, `a` assumed friend, `s` suspect, `p` pending, `j` joker, `k` faker, `o` none specified, `x` other. The third is the **battle dimension**: `G` ground, `A` air, `S` sea surface, `U` subsurface, `P` space, `F` special operations, `X` other. These map onto MIL-STD-2525 symbols: a friendly unit is a blue rectangle, a hostile one a red diamond.

The three files in [`examples/`](examples/) are a real ATAK position report, a hostile marker placed by hand, and a message with five errors.

---

## Build

### Requirements

| | Version | Notes |
|---|---|---|
| CMake | 3.20+ | |
| Compiler | GCC 13+, or Clang with libstdc++ 13+ or libc++ 17+ | C++20 with `std::format` |
| OpenSSL | 1.1.1+ | Optional. Without it, `tls://` endpoints are refused. |
| pugixml | 1.11+ | Used if installed, otherwise v1.14 is fetched |
| Catch2 | 3.x | Tests only. Used if installed, otherwise v3.7.1 is fetched |
| OS | Linux or macOS | POSIX sockets. Windows isn't supported. |

On Ubuntu 24.04:

```bash
sudo apt-get install -y cmake g++ libssl-dev ninja-build
```

The default build type is `RelWithDebInfo`.

### CMake options

| Option | Default | Effect |
|---|---|---|
| `TESSERA_TLS` | `ON` | Link OpenSSL for `tls://`. If OpenSSL isn't found, CMake warns and builds without TLS. |
| `TESSERA_BUILD_TOOLS` | `ON` at top level | Build the `tessera` tool and the `position_report` example |
| `TESSERA_BUILD_TESTS` | `ON` at top level | Build the Catch2 tests |
| `TESSERA_WERROR` | `OFF` | Treat warnings as errors. CI turns it on. |
| `TESSERA_SANITIZE` | `OFF` | Build with AddressSanitizer and UBSan |
| `TESSERA_FUZZ` | `OFF` | Build the libFuzzer target `fuzz_parse` (Clang only) |

"At top level" means when Tessera is the project being built. When another project pulls it in, tools and tests are off unless that project turns them on.

Warnings are strict on purpose: `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion`.

### What gets built

| Path | What |
|---|---|
| `build/libtessera.a` | The library (static unless you set `BUILD_SHARED_LIBS`) |
| `build/tessera` | The command-line tool |
| `build/position_report` | [`examples/position_report.cpp`](examples/position_report.cpp): build a report, write it, read it back |
| `build/tests/tessera_tests` | The test binary that `ctest` runs |
| `build/fuzz_parse` | The fuzzer, with `-DTESSERA_FUZZ=ON` |

`cmake --install build --prefix <dir>` installs `lib/libtessera.a`, `include/tessera/*.hpp` and `bin/tessera`. If pugixml was fetched rather than found, its library and headers are installed too.

### Using Tessera in your own project

Use `FetchContent` or `add_subdirectory` and link `tessera::tessera`. The install step doesn't write a CMake package file yet, so `find_package(tessera)` won't find it.

```cmake
include(FetchContent)
FetchContent_Declare(tessera
  GIT_REPOSITORY https://github.com/gavenrobertson/Tessera.git
  GIT_TAG main)
FetchContent_MakeAvailable(tessera)

target_link_libraries(your_app PRIVATE tessera::tessera)
```

The public API is two headers: [`tessera/cot.hpp`](include/tessera/cot.hpp) for the model and [`tessera/net.hpp`](include/tessera/net.hpp) for networking. pugixml and OpenSSL are private dependencies and don't appear in either header.

---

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

The model is in `namespace tessera::cot` and networking in `tessera::net`.

### The event model

```
Event
├── version            "2.0"
├── uid, type, how     strings
├── time, start, stale TimePoint (std::chrono::sys_time<milliseconds>, UTC)
├── point: Point       lat, lon, hae, ce, le, other   (hae/ce/le default to cot::unknown = 9999999)
├── detail: Detail
│   ├── contact  optional<Contact>   callsign (optional), endpoint (optional), other
│   ├── group    optional<Group>     name, role, other       ← <__group>
│   ├── track    optional<Track>     course (° true, optional), speed (m/s, optional), other
│   ├── remarks  optional<Remarks>   text, other              ← assignable from a string
│   ├── extra    vector<string>      any other <detail> child, as raw XML
│   └── other    vector<Attribute>   attributes on <detail> itself
├── other              vector<Attribute>  access, qos, opex and any other <event> attribute
└── extra              vector<string>     any other <event> child, such as a second <detail>, as raw XML
```

- **`other`** holds attributes the library doesn't model on `event`, `point`, `detail` and the four modelled detail elements, such as `access` on `event`, `phone` on `contact` or ATAK's `source`, `time` and `to` on `remarks`. They're written back on output.
- **`extra`** on `Detail` holds every other child of `<detail>` (`takv`, `status`, `link`, TAK Server's `_flow-tags_`, …) as it came in. **`extra`** on `Event` does the same for children of `<event>` other than the first `<point>` and the first `<detail>`.
- Optional values that were absent on input (`callsign`, `course`, `speed`, `endpoint`) stay absent on output, so relaying never adds an attribute.
- Markup nested *inside* a modelled element, such as tags inside `<remarks>`, is not kept. `parse` warns when it drops some.
- Every struct has a defaulted `operator==`, so a round trip can be checked with `==`.

### Parsing

```cpp
cot::ParseResult parse(std::string_view xml);
```

- It never throws on bad input. Every problem is an `Issue { severity, field, message }`, where `field` names the attribute or element (`uid`, `lat`, `stale`, `xml`, …).
- `result.event` is set whenever the document had an `<event>` root, **even if it has errors**, so a tool can show what it could read.
- `result.ok()` is true when there's an event and no issue is an error. Warnings don't fail it.
- Parsing also runs `validate`, skipping fields the parser already reported, so each field is reported once.

### Validation rules

```cpp
std::vector<cot::Issue> validate(const cot::Event&);
```

`validate` checks an event you built in code. `parse` runs the same checks, plus the document checks at the top of the first table.

**Errors** (the message is invalid):

| Field | Rule |
|---|---|
| `xml` | Malformed XML (`malformed XML at byte N: …`) |
| `xml` | More than one root element, or text outside the root |
| `xml` | A repeated attribute (`a repeated 'uid' attribute on <event>`) |
| `xml` | A control character XML 1.0 forbids, in text or an attribute |
| `xml` | The root element isn't `<event>` |
| `uid` `type` `how` `time` `start` `stale` | Missing |
| `time` `start` `stale` | Not an ISO 8601 time (see [Times](#times)) |
| `point` | No `<point>` element |
| `lat` `lon` | Missing, or not a number |
| `uid` | Empty |
| `type` | Not dash-separated codes of letters, digits, `_` and `.` (`a--G` fails) |
| `how` | Same grammar as `type` |
| `lat` / `lon` | Outside -90..90 / -180..180 |
| `hae` | Not a finite number |
| `ce` / `le` | Negative |
| `time` `start` `stale` | Outside the years 0000..9999 (an offset such as `9999-12-31T23:59:59-01:00` can push a time there) |
| `stale` | Not after `start` |
| `uid` `version` `callsign` `endpoint` `group` `remarks`, and any `other` attribute | Contains a control character XML 1.0 forbids |
| `extra` | A raw fragment in `Detail::extra` or `Event::extra` isn't well-formed XML, or has a repeated attribute or forbidden control character. `to_xml` leaves such a fragment out |

**Warnings** (the message is still ok):

| Field | Rule |
|---|---|
| `version` | Missing (2.0 is assumed), or not `2.0` |
| `hae` `ce` `le` | Missing; `9999999` is used |
| `type` | An `a-` type with an unknown affiliation (not one of `pufanshjkox`) or battle dimension (not one of `PAGSUXF`) |
| `start` | Before `time` |
| `callsign` | `<contact>` with no callsign or an empty one |
| `course` `speed` | Missing from `<track>` (left unset, not written back) |
| `contact` `__group` `track` `remarks` `point` | Has child elements, which aren't kept |
| `course` | Outside 0..360 |
| `speed` | Negative |

Numbers are read strictly: `nan`, `inf`, trailing text such as `34.7abc` and a second sign such as `+-5` are errors. A single leading `+` is allowed.

### Times

```cpp
std::optional<cot::TimePoint> parse_time(std::string_view);
std::string format_time(cot::TimePoint);
cot::TimePoint now();
```

The accepted form is `YYYY-MM-DDThh:mm:ss`, then an optional fraction, then `Z` or an offset `±hh:mm`. For example `2026-12-15T18:30:00Z`, `2026-12-15T18:30:00.123456Z` or `2026-12-15T12:30:00-06:00`.

- A zone is required. A time with no `Z` or offset is rejected.
- Fractions of any length are accepted and kept to the millisecond.
- Lower-case `t` and `z` are accepted. Surrounding whitespace is trimmed.
- Invalid dates (`2026-02-30`) are rejected. A leap second (`:60`) is read as `:59`.
- A time that falls outside the years 0000..9999 once converted to UTC is rejected, since it couldn't be written back as a four-digit year.
- `format_time` always writes UTC with milliseconds: `2026-12-15T18:30:00.000Z`.

### Writing

```cpp
std::string to_xml(const cot::Event&, bool pretty = false);
cot::Event make_position_report(std::string uid, std::string callsign, double lat, double lon,
                                std::chrono::seconds stale_after = 60s, cot::TimePoint at = now());
bool is_valid_type(std::string_view);
```

- Compact output (the default) is what goes on the wire. `pretty = true` indents with two spaces.
- Every message starts with `<?xml version="1.0" encoding="UTF-8" standalone="yes"?>`.
- Values are escaped, so a callsign can't add markup.
- The output says the same thing as the input but isn't byte-identical. Typed `<detail>` children come first (`contact`, `__group`, `track`, `remarks`), then the extras in their original order. Other `<event>` children, such as a second `<detail>`, come after `<detail>`. Numbers are written in their shortest exact form, so `9999999.0` becomes `9999999`.
- `make_position_report` builds what ATAK sends every few seconds per device: type `a-f-G-U-C`, how `m-g`, `time` = `start` = `at`, `stale` = `at + stale_after`, unknown height and errors, and a `<contact>` with the callsign.

Output of [`examples/position_report.cpp`](examples/position_report.cpp):

```xml
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<event version="2.0" uid="ANDROID-0001" type="a-f-G-U-C" how="m-g" time="2026-12-16T16:59:15.312Z" start="2026-12-16T16:59:15.312Z" stale="2026-12-16T17:00:15.312Z">
  <point lat="34.7304" lon="-86.5861" hae="9999999" ce="9999999" le="9999999" />
  <detail>
    <contact callsign="RAVEN-2" />
    <remarks>on the ridge</remarks>
  </detail>
</event>
callsign: RAVEN-2
```

### Networking

```cpp
#include <tessera/cot.hpp>
#include <tessera/net.hpp>
using namespace tessera;
using namespace std::chrono_literals;

auto conn = net::connect(*net::parse_endpoint("mcast"));
conn->send(cot::to_xml(cot::make_position_report("ANDROID-0001", "RAVEN-2", 34.7304, -86.5861)));

while (auto msg = conn->receive(500ms)) {
    const auto parsed = cot::parse(*msg);
    if (!parsed.ok()) continue;
    std::cout << parsed.event->uid << ' ' << parsed.event->type << '\n';
}
```

| API | Behavior |
|---|---|
| `parse_endpoint(text)` | Reads an endpoint string (see the table [below](#endpoints-and-connection-options)). Returns `nullopt` if it can't. |
| `connect(endpoint, options)` | Opens the connection. Throws `std::runtime_error` if it can't, including when TLS isn't compiled in. Connecting and the TLS handshake time out after 10 s. |
| `Connection::send(xml)` | Sends one message. Throws if the connection has failed. |
| `Connection::receive(timeout)` | Returns the next complete message, or `nullopt` when the timeout passes. Throws when a stream is closed or fails. |
| `tls_available()` | Whether this build has TLS |
| `StreamFramer` | Splits a TCP byte stream into `<event>` documents, for code that brings its own sockets |

`Options` holds `interface_ip` (multicast only: which local IPv4 address to send and join on) and `tls`: `cert_file`, `key_file`, `key_password`, `ca_file` (all PEM) and `verify_hostname` (default `true`).

**Multicast** carries one event per UDP datagram. Sends use TTL 1, so they stay on the local network segment. Loopback is on, so a listener on the same machine hears its own sends. The socket sets `SO_REUSEADDR` and `SO_REUSEPORT`, so several listeners can share a port on one machine.

**TCP and TLS** carry back-to-back `<event>` documents with no length prefix, as TAK Server sends them. The end tag is the frame boundary. The framer ignores an `</event>` inside CDATA or a comment, handles a self-closing `<event/>`, keeps an XML declaration that comes right before an event, and drops any message over 1 MiB.

---

## The `tessera` tool

```
tessera <command> [options]
```

`tessera --help` prints a summary. Each command is described below.

### `validate`

```
tessera validate [FILE|-] [--pretty]
```

Checks one CoT document from a file, or from stdin if `FILE` is `-` or left out. It lists every issue, then prints `FILE: ok` or `FILE: invalid`. With `--pretty`, a valid message is printed back normalised and indented instead of `ok`.

```bash
tessera validate examples/atak_position.xml
```
```
examples/atak_position.xml: ok
```

```bash
sed 's/uid="ANDROID-589520ccfcd20f01"/uid="A" uid="B"/' examples/atak_position.xml | tessera validate
```
```
error    xml: the document has a repeated 'uid' attribute on <event>
-: invalid
```

### `send`

Builds a position report and sends it:

```bash
tessera send --lat 34.7304 --lon -86.5861 --callsign RAVEN-2 --count 10
```

| Option | Default | |
|---|---|---|
| `--lat DEG` `--lon DEG` | required | Must be finite numbers |
| `--callsign NAME` | `TESSERA` | |
| `--uid ID` | `tessera-XXXXXXXX` | A random id, made once per run |
| `--type TYPE` | `a-f-G-U-C` | |
| `--remarks TEXT` | — | |
| `--stale SECONDS` | `60` | 1 s to 1 year |
| `--count N` | `1` | Up to 1,000,000 |
| `--interval SECONDS` | `5` | 0 to 86400; fractions allowed |

Every send of a built report gets fresh `time`, `start` and `stale` values. The message is validated before the connection opens, so a bad value fails fast without sending anything:

```bash
tessera send --lat 95 --lon 0
```
```
error    lat: lat 95 is outside -90..90
tessera: the message would be invalid; not sending it
```

**Send a file** with `--file PATH` (or `-` for stdin). It's validated and re-written compactly first. `--count` and `--interval` still apply. The file's own `time`, `start` and `stale` are sent unchanged on every repeat, so a file whose `stale` has passed arrives stale, and ATAK greys out or drops it. `examples/hostile_marker.xml` went stale on 2026-12-16, so a listener marks it `[stale]`.

```bash
tessera send --file examples/hostile_marker.xml
```

**Stream** many events over one connection with `--stream`. Events are read from stdin as they arrive. Each one is checked, and an invalid one is skipped with its issues printed. Like `--file`, each event keeps its own times. This is how a simulated device should talk to a TAK Server (see [How TAK Server behaves](#how-tak-server-behaves)).

```bash
cat reports.xml | tessera send --stream --to tls://tak.example.org --cert user.pem --key user.key --key-password-file key-password.txt --ca ca.pem
```

In stream mode over TCP or TLS, `send` reads and throws away whatever the server relays back, so the server never stalls, and it notices a server that hangs up straight away. It exits 1 if any event was skipped, including an unfinished one at the end of the input.

### `listen`

```
tessera listen [--from ENDPOINT] [--count N] [--raw]
```

Prints one line per incoming message until Ctrl+C (or SIGTERM), or until `--count` messages have arrived:

```
listening on mcast://239.2.3.1:6969 (Ctrl+C to stop)
16:59:24Z  a-f-G-U-C  RAVEN-2  34.73040,-86.58610  ANDROID-RAVEN-2
18:31:12Z  a-h-G-E-V  Vehicle 1  34.74110,-86.60120  marker-7f3a  [stale]  "Two vehicles, heading west on the access road."
```

The columns are the event's own `time` (not when it arrived), `type`, the callsign (`-` if none), lat/lon to five decimals, and the `uid`. After those come `[stale]` if `stale` has passed, the remarks in quotes, and `[invalid]` if the message failed validation. A message that isn't an event at all prints `unreadable message (N bytes)`, followed by its issues.

`--raw` prints each message's XML instead.

Control characters from the network are replaced with `?` in both modes, so a message can't move the cursor, retitle the terminal or fake extra lines. `--raw` keeps newlines and tabs.

### Endpoints and connection options

`--to` (send) and `--from` (listen) take:

| Endpoint | Means | Default port |
|---|---|---|
| `mcast` or `multicast` | The ATAK SA mesh, `239.2.3.1:6969` (the default) | — |
| `mcast://GROUP[:PORT]` or `udp://…` | Another multicast group | `6969` |
| `tcp://HOST[:PORT]` | TAK Server, plain TCP | `8087` |
| `tls://HOST[:PORT]` or `ssl://…` | TAK Server, TLS | `8089` |

IPv6 addresses go in brackets when there's a port: `tcp://[::1]:8087`.

| Option | For | |
|---|---|---|
| `--iface IP` | multicast | Local IPv4 address to send and join on, when the machine has more than one network |
| `--cert PEM` `--key PEM` | tls | Client certificate and private key |
| `--key-password-file PATH` | tls | Password for an encrypted key, read from the first line of `PATH`. The `TESSERA_KEY_PASSWORD` environment variable works too. |
| `--key-password PW` | tls | The same password on the command line, where other users can see it with `ps` and it lands in shell history. Prefer the file or the variable. |
| `--ca PEM` | tls | CA to trust for the server's certificate |
| `--no-verify-hostname` | tls | Check the certificate chain but not the server's name |

### Exit codes and output streams

| Code | When |
|---|---|
| `0` | Valid, sent, or listened without error |
| `1` | An invalid message, a network or file error, or `send --stream` skipped an event |
| `2` | A usage error: no command, an unknown command, an unknown option or one the command doesn't take, a missing or bad option value, or an unreadable endpoint |

Results go to **stdout**: `validate`'s verdict and `--pretty` XML, and `listen`'s lines. Issues, progress (`sent 354 bytes to …`, `listening on …`) and errors go to **stderr**. So `tessera listen > log.txt` records only messages, and `tessera validate --pretty in.xml > clean.xml` writes only XML.

---

## With a TAK Server

### Connecting

Plain TCP:

```bash
tessera listen --from tcp://tak.example.org
```

TLS uses the client certificate from your TAK Server's data package. Convert the `.p12` files to PEM first. TAK's `.p12` files use old encryption that OpenSSL 3 refuses without `-legacy` (`unsupported ... RC2-40-CBC`). Leave `-legacy` out on OpenSSL 1.1.

```bash
openssl pkcs12 -legacy -in user.p12 -out user.pem -clcerts -nokeys
```

```bash
openssl pkcs12 -legacy -in user.p12 -out user.key -nocerts
```

```bash
openssl pkcs12 -legacy -in truststore-root.p12 -out ca.pem -nokeys
```

Each command first asks for the `.p12` password (TAK Server's default is `atakatak`). The key conversion then asks for a new PEM pass phrase and encrypts `user.key` with it. Give tessera that pass phrase, not the `.p12` password, unless you typed the same one. Put it in a file only you can read (this prompts for it, so it stays out of shell history):

```bash
(umask 077 && read -rsp 'PEM pass phrase: ' pw && printf '%s\n' "$pw" > key-password.txt)
```

```bash
tessera send --to tls://tak.example.org --cert user.pem --key user.key --key-password-file key-password.txt --ca ca.pem --lat 34.73 --lon -86.58 --callsign RAVEN-2
```

`TESSERA_KEY_PASSWORD` does the same from the environment. A wrong or missing pass phrase fails with `can't load private key 'user.key': ... bad decrypt`.

If the server's certificate doesn't name the host you connect to, add `--no-verify-hostname`. The certificate chain is still checked.

### How TAK Server behaves

- **The server hello.** Once TAK Server has set up a new client, it sends a protocol message of type `t-x-takp-v`. `tessera send` waits up to 1.5 s for it and prints the version it names (`connected to TAK Server 5.7-RELEASE-14-release`). Servers that don't send one (taky, `openssl s_server`) just cost the wait.
- **One-shot sends can be dropped.** A client that connects, sends and hangs up within a few milliseconds loses its report, because the server removes the subscription before it has finished setting it up. The wait above fixes single sends. For many reports, keep one connection open with `--stream`.
- **Send before you listen.** TAK Server usually starts forwarding other clients' traffic only after it has seen a message from you.
- **Flow tags.** Relayed reports come back with a `_flow-tags_` element in `<detail>`. Tessera keeps it as an unknown detail.

### Running the official TAK Server locally

The TAK Product Center publishes TAK Server's source under GPLv3. [`takserver/`](takserver/) builds release 5.7-RELEASE-14 from that source and runs it locally with mutual TLS on 8089, so `tessera` can be tested against the real server.

```bash
takserver/setup.sh
```

```bash
takserver/start.sh
```

You need git, Java 17, PostgreSQL 16 with PostGIS, and sudo for the database role. `setup.sh` clones and builds the server, creates its database, and makes a CA, a server certificate, and client certificates for RAVEN-2, RAVEN-3, TABLET and admin with TAK Server's own scripts. `start.sh` starts the config, messaging and API services, writes their logs to `build-takserver/run/`, and then gives the admin certificate the admin role with [`takserver/make-admin.sh`](takserver/make-admin.sh) (run it again by hand if `start.sh` says it timed out). To open the admin UI at `https://localhost:8443`, import `build-takserver/run/certs/files/admin.p12` into the browser with the password `atakatak`. The file uses legacy ciphers; [takserver/README.md](takserver/README.md) shows how to convert it if the browser refuses it.

The database role `martiuser` is not a superuser, and its password is random, made by `setup.sh` and kept only in `build-takserver/run/CoreConfig.xml`.

Certificates end up in `build-takserver/run/certs/files/`, which git ignores. The build problems hit on the way (Maven Central rate limits, release tagging, locale, admin UI lint, PostGIS) and their fixes are in [takserver/README.md](takserver/README.md).

---

## Project page

`site/` is a static one-page site for the project, live at <https://tessera.gaven-robertson.workers.dev>. It's plain HTML, CSS and JS with self-hosted fonts, no framework and no build step.

| Section | What it shows |
|---|---|
| **Check every tablet.** (hero) | Break the tablet: take a real ATAK message, leave it alone, tamper with it six ways (an empty uid, latitude 95, stale before start, two uids, a terminal escape in the remarks, a second event), or write your own, and see what `tessera validate` says |
| **A Roman camp checked its watchword every night.** | Where the name comes from |
| **Send it, hear it back.** | `send` and `listen` transcripts over multicast and TAK Server TLS |
| **Sixteen reports through a real TAK Server.** | The live picture: a replayed session through the official TAK Server 5.7, on a grid map, then screenshots of TAK Server's own admin console (Client Dashboard and version card) from a live run |
| **Ten bugs a reviewer found, and the fixes.** | The [review](#review-fixes) |
| **Two headers, one dependency.** | Code, build, CLI and test output |

Every output on the page comes from the real binary. None of it is typed in by hand.

**Serve it locally:**

```bash
python3 -m http.server -d site 8000
```

**Regenerate the demo output** after changing the library. This runs `build/tessera` on each tamper and writes `site/demo/data.js`. It needs `openssl` on the PATH and multicast on loopback:

```bash
python3 site/demo/capture.py
```

**Re-record the live picture.** Two simulated phones each hold one `tessera send --stream` connection and send 16 reports between them over mutual TLS, and a `tessera listen` tablet records what the server relays. The script writes `site/demo/picture.js`. With the official server running:

```bash
TAK_SERVER=localhost:8089 TAK_CERTS=build-takserver/run/certs/files python3 site/demo/capture_tak.py
```

Without `TAK_SERVER`, the script starts [taky](https://pypi.org/project/taky/), a small open-source TAK server, with a temporary PKI instead (`pip install taky "setuptools<81"`, or set `TAKY=/path/to/taky`).

**Rebuild the in-browser validator.** "Write your own" runs `src/cot.cpp` in the browser, compiled to WebAssembly, so it prints the same lines `tessera validate` does. Rebuild it with [Emscripten](https://emscripten.org) (`em++` on the PATH) after changing the parser:

```bash
sh wasm/build.sh
```

It writes `site/wasm/tessera.js` and `tessera.wasm` (about 250 KB). The page loads them only when a visitor picks "Write your own".

**Deploy** as a Cloudflare Worker. `build-worker.mjs` packs `site/` into one script at `build/worker/index.js`, with content types, cache headers (a year for fonts, 5 minutes for the rest) and `nosniff`:

```bash
node scripts/build-worker.mjs && npx wrangler deploy
```

Any static host works too. Serve `site/` as it is, with `.wasm` files as `application/wasm`.

---

## How it's tested

```bash
ctest --test-dir build --output-on-failure
```

56 tests: 55 Catch2 test cases with 301 assertions, in five files, plus a command-line script:

| File | Cases | Covers |
|---|---|---|
| [`test_time.cpp`](tests/test_time.cpp) | 5 | `Z` times with and without fractions, numeric offsets, times CoT doesn't allow, offsets that leave years 0000..9999, formatting and round trips |
| [`test_parse.cpp`](tests/test_parse.cpp) | 16 | A real ATAK report, unknown elements and attributes kept (including `event`, `point` and `<detail>` attributes, an empty first `<detail>` and a second one), a warning for dropped nested markup, malformed XML, non-events, missing attributes, `nan`/`inf`/`+-5`, DOCTYPE entities not expanded, second roots, repeated attributes, forbidden control characters |
| [`test_validate.cpp`](tests/test_validate.cpp) | 13 | A fresh report is valid, the broken fixture reports each problem, type grammar, affiliation and dimension warnings, ranges, time order, detail checks, absent callsign and course, forbidden control characters, out-of-range times, malformed extra fragments (including stray text), extra attributes and numbers that couldn't be written |
| [`test_write.cpp`](tests/test_write.cpp) | 9 | Fixtures survive parse → write → parse unchanged, compact single-line output, escaping, no empty `<detail>`, no invented attributes on `__group`, `track` or `contact`, malformed extra fragments left out whole, unwritable times and control characters caught before writing |
| [`test_net.cpp`](tests/test_net.cpp) | 12 | Endpoint parsing, stream framing (fed one byte at a time, `</event>` hidden in CDATA and comments, oversized and junk input, `<event` inside comments and CDATA, a dropped event that never closes), a TCP server that splits a message across reads, multicast loopback on a private group |
| [`cli_test.sh`](tests/cli_test.sh) | 1 | Unknown and incomplete options are usage errors, and `send` and `listen` exit promptly on Ctrl+C and SIGTERM |

**CI** ([`.github/workflows/ci.yml`](.github/workflows/ci.yml)) runs on every push and pull request:
- GCC with `-Werror`.
- Clang with AddressSanitizer and UBSan, in a Debug build.
- libFuzzer on [`tests/fuzz_parse.cpp`](tests/fuzz_parse.cpp) for 2 minutes, seeded with `tests/data/`. It checks that `parse` never crashes, and that anything it accepts survives a write and re-parse.

To run the sanitizer build locally:

```bash
CXX=clang++ cmake -S . -B build-asan -DTESSERA_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug && cmake --build build-asan && ctest --test-dir build-asan
```

To run the fuzzer locally:

```bash
CXX=clang++ cmake -S . -B build-fuzz -DTESSERA_FUZZ=ON -DTESSERA_BUILD_TESTS=OFF -DTESSERA_BUILD_TOOLS=OFF && cmake --build build-fuzz --target fuzz_parse
```

```bash
mkdir -p corpus && cp tests/data/*.xml corpus/ && build-fuzz/fuzz_parse -max_total_time=120 -max_len=4096 corpus
```

**Checked by hand:**
- TLS against `openssl s_server` with mutual TLS: an encrypted client key, a wrong host name, a missing client certificate, a server that stays silent, and a server that hangs up mid-send.
- A full session through the official TAK Server 5.7 (the live picture on the [project page](#project-page)).

An independent review of the first version found 10 issues, [listed below](#review-fixes). Each is fixed, with a regression test where one is practical.

---

## Security notes

- pugixml doesn't process DTDs, so `<!ENTITY>` tricks (XXE, billion laughs) do nothing. A test checks this.
- The stream framer caps a single message at 1 MiB, so a server that never closes `</event>` can't grow memory without limit.
- Values are escaped on write, so a callsign can't inject markup.
- A document with a second root element, a repeated attribute, or a control character that XML 1.0 forbids is rejected. Other parsers, TAK Server included, would read such a document differently.
- `tessera listen` replaces control characters before printing, so a message on the mesh can't send terminal escape sequences or forge extra lines.
- Sockets are non-blocking with deadlines. Connecting and the TLS handshake time out after 10 s, and a silent or half-open server can't hang `receive`. A peer that hangs up produces an error, not a SIGPIPE crash.
- `send` refuses to send a message that fails validation.
- Multicast uses TTL 1, so reports don't leave the local network segment.

Generated keys and certificates (`build-takserver/`, and anything else under `build*/`) are ignored by git and never committed.

---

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

---

## Repository layout

```
.
├── include/tessera/
│   ├── cot.hpp              Event model, parse, validate, to_xml, times
│   └── net.hpp              Endpoints, connections, StreamFramer
├── src/
│   ├── cot.cpp              Parser, validator and writer (pugixml)
│   └── net.cpp              Multicast, TCP and TLS (POSIX sockets, OpenSSL)
├── tools/tessera_cli.cpp    The tessera command-line tool
├── examples/                Real ATAK messages, a broken one, and position_report.cpp
├── tests/                   Catch2 tests, test data and the libFuzzer target
├── wasm/                    The browser build of the validator (Emscripten)
├── site/                    The project page: HTML, CSS, JS, fonts, brand, demo data
│   ├── demo/                Capture scripts and the recorded output they write
│   └── wasm/                The compiled validator
├── takserver/               Build and run the official TAK Server locally
├── scripts/
│   ├── build-worker.mjs     Packs site/ into a Cloudflare Worker
│   ├── screenshot.mjs       375 / 768 / 1440 px screenshots of the page
│   └── slop-scan.sh         Checks the page's code for design defaults
├── docs/                    Brief, design system, copy and plans for the site
├── machine-setup/           One-time setup for the site workflow
├── CMakeLists.txt
├── wrangler.jsonc           Cloudflare Worker config
└── .github/workflows/ci.yml
```

---

## Troubleshooting

**`listen` hears nothing over multicast**
- Check the firewall allows UDP to the port (6969 by default).
- On a machine with several networks (VPN, Docker, Wi-Fi and Ethernet), pick one with `--iface <your IPv4 address>`.
- Multicast uses TTL 1, so devices must be on the same network segment. Many Wi-Fi networks, especially guest and office ones, block multicast between clients.
- To test on one machine without other devices getting in the way, use a private group for both: `--from mcast://239.255.42.7:16969` and `--to mcast://239.255.42.7:16969`.

**`this build has no TLS support (configure with OpenSSL installed)`**
CMake didn't find OpenSSL, and warned about it during configure. Install it (`libssl-dev` on Ubuntu; on macOS, `brew install openssl` and pass `-DOPENSSL_ROOT_DIR=$(brew --prefix openssl)`), then configure again.

**TLS errors**

| Message | Cause |
|---|---|
| `TLS handshake with … failed: IP address mismatch` (or a host name mismatch) | The server's certificate doesn't name the host you used. Connect by the name on the certificate, or add `--no-verify-hostname`. |
| `TLS read failed: … certificate required` | The server wants a client certificate. Pass `--cert` and `--key`. |
| `can't load private key 'user.key': … bad decrypt` | Wrong or missing key password (`--key-password-file`, `TESSERA_KEY_PASSWORD` or `--key-password`) |
| `can't connect to …: Connection refused` | Nothing is listening on that host and port |
| `connection closed by server` | The server hung up. Check its log. TAK Server closes connections from certificates it doesn't trust. |

**Sends to TAK Server succeed, but nothing shows up**
See [How TAK Server behaves](#how-tak-server-behaves). Use `--stream` for repeated reports, and make sure the listening client has sent something first.

**Configure fails while fetching pugixml or Catch2**
CMake fetches them from GitHub when they aren't installed. Without network access, install pugixml and Catch2 3 from your package manager and CMake uses those instead. To skip the tests, and Catch2 with them, pass `-DTESSERA_BUILD_TESTS=OFF`.

**`fatal error: format: No such file or directory`**
The standard library is too old for `std::format`. Use GCC 13+, or Clang with libstdc++ 13+ or libc++ 17+.

**Windows**
Not supported, because the networking uses POSIX sockets. WSL works.

---

## Not included

TAK Protocol v1 (protobuf), GeoChat, shapes and routes, emergency messages, IPv6 multicast, and Windows. The code is structured so each can be added without changing the existing API.

---

## How this repo was made

The library was planned before it was written: see [`docs/plans/cot-library.md`](docs/plans/cot-library.md), [`site.md`](docs/plans/site.md) and [`live-picture.md`](docs/plans/live-picture.md).

The project page was built with a site starter kit for pages that don't look AI-generated. Its brief, design system and copy are in [`docs/brief.md`](docs/brief.md), [`docs/DESIGN.md`](docs/DESIGN.md) and [`docs/copy.md`](docs/copy.md). The kit itself (the workflow, the screenshot and design-check scripts, and machine setup) is described in [`docs/TEMPLATE.md`](docs/TEMPLATE.md). To check the page's code against the design rules:

```bash
sh scripts/slop-scan.sh site
```

---

## License

MIT. See [LICENSE](LICENSE).

TAK Server, which `takserver/` builds from source but doesn't include, is GPLv3. The fonts in `site/fonts/` are under the SIL Open Font License (see the `OFL-*.txt` files).
