# Plan: Tessera, a small C++ CoT library (portfolio project)

## Goal
A compact, readable C++20 library that parses, validates and builds Cursor on Target (CoT) XML, a CLI that sends and receives CoT, and a one-page site to show it in a portfolio. The code should be clean and well tested, but it doesn't try to cover every TAK feature.

## Approach

### Library (`libtessera`)
- C++20, CMake, pugixml via FetchContent. Namespace `tessera::cot`.
- `Event` model: `uid`, `type`, `how`, `time`/`start`/`stale` (`std::chrono::sys_time`), `Point` (lat, lon, hae, ce, le).
- Typed detail: `contact` (callsign), `__group` (team, role), `track` (course, speed), `remarks`. Other `<detail>` children are kept as raw XML and written back unchanged.
- `parse(std::string_view)` returns the event, or a list of `Issue`s with a message and attribute name.
- `validate(const Event&)` checks the required attributes, the type grammar (`a-f-G-U-C`), lat/lon ranges, and `time <= start <= stale`.
- `to_xml(const Event&)`, plus a helper: `make_position_report(uid, callsign, lat, lon, stale_after)`.

### CLI (`tessera`)
- `tessera validate <file|->` prints the issues or "ok".
- `tessera send --lat --lon --callsign [--to mcast|tcp://host:8087|tls://host:8089]`
- `tessera listen [--from ...]` prints each incoming event as a single summary line.
- UDP multicast defaults to 239.2.3.1:6969 (the ATAK SA mesh).
- TAK Server over plain TCP, plus TLS with client certificates when OpenSSL is found (CMake option `TESSERA_TLS`).
- POSIX sockets only (Linux and macOS). No Windows support, to keep it small.

### Tests
- Catch2: round-trip parse and write, validation cases, malformed input, plus a multicast loopback test.
- GitHub Actions: build and test on Ubuntu.

### Site (template workflow, shortened)
- One page: what it is, a code sample, the CLI in action, and a link to the repo.
- Brief and DESIGN.md done in a single short pass. No 5 directions or prototype round. Static site.

## Files touched
- `CMakeLists.txt`, `include/tessera/*.hpp`, `src/*.cpp`, `tools/tessera_cli.cpp`, `tests/*.cpp`, `.github/workflows/ci.yml`
- Later: `docs/brief.md`, `docs/DESIGN.md`, `site/`

## Out of scope
TAK Protocol (protobuf), chat, shapes/routes, emergency messages, Windows, XSD validation.

## Done when
- [ ] Library and CLI build cleanly with `-Wall -Wextra -Werror`; all tests pass
- [ ] `tessera send` → `tessera listen` works over multicast on one machine
- [ ] README with a usage example
- [ ] Site: screenshots at 375 / 768 / 1440 reviewed, slop-scan clean, contrast AA
