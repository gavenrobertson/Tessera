# Copy: Tessera

Pages pull their copy from here.

## Voice
- **Sounds like:** an engineer's design notes. It says what was done, what was measured and what was left out.
- **Doesn't sound like:** a defense contractor brochure or a SaaS landing page.
- Specific nouns and numbers: "55 test cases", "239.2.3.1:6969", "10 bugs, 10 fixed".
- Short sentences. Contractions are fine. Name what's missing as plainly as what's there.
- Every headline follows the one idea: messages get checked before anyone trusts them.

## Banned phrases
elevate · seamless · unleash · supercharge · journey · empower · boost · transform your · cutting-edge · world-class · next-level · mission-critical · battle-tested · robust · blazing · "we're passionate about" · any line a competitor could use unchanged

## Facts (source of truth)
| Item | Value | Source / confirmed by |
|---|---|---|
| Name | Tessera | repo |
| What | C++20 library to parse, validate and write CoT XML, plus `tessera` CLI | README |
| Transports | UDP multicast (239.2.3.1:6969), TAK Server TCP (8087), TLS with client certs (8089) | `src/net.cpp` |
| Dependencies | pugixml; OpenSSL optional; Catch2 for tests | `CMakeLists.txt` |
| Tests | 56 tests: 55 test cases with 301 assertions, plus a CLI script | `ctest`, Dec 2026 |
| CI | GCC `-Werror`; Clang ASan + UBSan; libFuzzer 120 s | `.github/workflows/ci.yml` |
| Review | Independent review found 10 issues; all fixed | README "Review fixes" |
| Platforms | Linux and macOS (built and tested on Linux) | README |
| Not included | TAK Protocol v1 (protobuf), GeoChat, shapes and routes, emergency messages, IPv6 multicast, Windows | README |
| License | MIT | `LICENSE` |
| Repo | https://github.com/gavenrobertson/Tessera | git remote |
| Polybius | *Histories* 6.34: watchword passed on a wooden tablet; every tablet returned to the tribune before dark; the marks showed which unit failed | Polybius, trans. Paton (Loeb) |

## Page copy

### Home
- **Kicker:** `[ Polybius, Histories 6.34 ]`
- **Headline:** Check every tablet.
- **Subhead:** Tessera is a C++20 library for Cursor on Target, the XML that ATAK, WinTAK and TAK Server use for every position, marker and alert. It parses, validates and writes CoT, and its CLI sends and receives it over multicast or a TAK Server.
- **Primary action label:** Open the code on GitHub
- **Secondary action label:** Read the README

#### The tablet (story)
- **Heading:** A Roman camp checked its watchword every night.
- **Body:** Each evening the tribune wrote the watchword on a wooden tablet, a *tessera*, and it went from unit to unit around the camp. Every tablet had to come back to him before dark. If one didn't, the marks on the others showed which unit had failed. Tessera does the same for CoT. A message off the mesh or out of a TAK Server is a stranger until it has been parsed and checked, and every problem comes back with the field it's about.

#### Break the tablet (signature, inside the hero)
- **Label:** `[ Break the tablet ]`
- **Intro:** A position report from an ATAK phone. Tamper with it and see what `tessera validate` says. Every output was captured from the real binary.
- **Tamper options:**
  1. Leave it alone
  2. Empty the uid
  3. Move it to latitude 95
  4. Make it stale before it starts
  5. Give it two uids
  6. Hide a terminal escape in the remarks
  7. Add a second event after it
- **Verdict labels:** Accepted / Rejected
- **Eighth option:** Write your own. It turns the message into an editor and checks every edit in the browser.
- **Write-your-own note:** This one runs in your browser: the same C++ parser, compiled to WebAssembly (121 KB gzipped).
- **Loading state:** Loading the parser…
- **Load failure:** Not loaded / Couldn't load the WebAssembly parser. The other options still show captured output.
- **Editor label:** Your message
- Option labels and outputs live in `site/demo/capture.py`, which writes `site/demo/data.js`.

#### On the wire
- **Heading:** Send it, hear it back.
- **Intro:** `tessera send` and `tessera listen` use the ATAK multicast mesh by default. Point them at `tcp://` or `tls://` to talk to a TAK Server.
- **Tabs:** Multicast mesh / TAK Server over TLS
- **TLS caption:** client · mutual TLS · openssl s_server standing in for TAK Server
- **Caption:** Captured on Linux with the real binary by `site/demo/capture.py`.
- **Story rail:** seven tablets labelled 1st–7th cohort, filling in as they come back.

#### Live picture
- **Label:** `[ Live picture ]`
- **Heading:** Sixteen reports through a real TAK Server.
- **Intro:** Two phones and a tablet connected over mutual TLS to TAK Server 5.7, the official server from the TAK Product Center, built from its public source. RAVEN-2 and RAVEN-3 report their positions as they walk. RAVEN-3 marks a civilian truck. RAVEN-2 reports movement in a treeline, then reports it again as hostile. The tablet runs `tessera listen`, which checks every message the server relays.
- **Controls:** Pause / Play / Replay
- **Panel titles:** Map: `TABLET · 16 of 16 relayed`. Log: `tessera listen`.
- **Detail line:** Sent by DEVICE at +Ts, relayed back in N ms.
- **Caption:** Recorded on Linux by `site/demo/capture_tak.py`: TAK Server 5.7-RELEASE-14, three client certificates made by its own scripts, 16 messages, none rejected. The server stamps a `_flow-tags_` element into every report it relays, and each phone stays connected, as ATAK does.
- **Server side label:** Server side
- **Server side line:** TAK Server's own admin console during a live run of the same setup. Every client in it is Tessera: two phones that report every 2 seconds, and the tablet listening.
- **Client Dashboard caption:** Client Dashboard, trimmed to five columns: three Tessera clients connected over TLS. The tablet only listens and never reports, so TAK lists its last report as 1970-01-01, the zero date.
- **Version card caption:** Metrics Dashboard, version card: the release this page's recording ran through.

#### The review
- **Heading:** Ten bugs a reviewer found, and the fixes.
- **Intro:** After the first version passed its own tests, a separate reviewer read the code looking for ways to break it. They confirmed 10 problems. All 10 are fixed, and the regression tests run in CI.
- **Items:** (short form of README "Review fixes")
  1. A quiet TLS 1.3 server could hang `receive` forever. → Non-blocking sockets with deadlines.
  2. A TLS peer that hung up killed the process with SIGPIPE. → Signal blocked around OpenSSL writes.
  3. `listen` printed escape sequences from the network to the terminal. → Control characters rejected at parse time and replaced on print.
  4. Relaying dropped unknown attributes on contact, group, track and remarks. → Kept and written back.
  5. A second root element or a repeated attribute was accepted. → Both rejected.
  6. A `</event>` inside CDATA split a TCP stream. → The framer skips CDATA and comments.
  7. `--count nan` went through an undefined cast. → Whole numbers, range-checked.
  8. No connect or handshake timeout. → 10 s each.
  9. IPv6 endpoints didn't parse. → `[::1]:8089` works.
  10. The framer recursed once per oversized event. → It loops.

#### Use it
- **Tabs:** C++ / Build / CLI / Tests (the real `ctest` run, captured by `capture.py`)
- **Heading:** Two headers, one dependency.
- **Intro:** `cot.hpp` for the model, `net.hpp` for the wire. pugixml is fetched if it isn't installed, and TLS turns on when OpenSSL is found.

#### Footer
- **Not included:** Not included yet: TAK Protocol v1 (protobuf), GeoChat, shapes, routes, emergency messages, IPv6 multicast and Windows.
- **License line:** MIT licensed. A portfolio project, not affiliated with the TAK Product Center.

## Microcopy
- Demo without JS: the untampered message and its output are shown; the other options are listed with their outputs below.
- 404: not needed (single page).
