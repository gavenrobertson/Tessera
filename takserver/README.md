# Running the official TAK Server against Tessera

**Status: working.** Release 5.7-RELEASE-14 builds, starts its config, messaging and API services, and relays between Tessera clients over mutual TLS. The site's Live picture section was recorded through it.

The TAK Product Center publishes TAK Server's source under GPLv3 at <https://github.com/TAK-Product-Center/Server>. These scripts build release 5.7-RELEASE-14 and run it locally, so `tessera send` and `tessera listen` can talk to the real server over mutual TLS on port 8089.

```bash
takserver/setup.sh
```

```bash
takserver/start.sh
```

- `setup.sh` clones the release, builds it with Java 17, creates the `martiuser`/`cot` database, and makes a CA, a server certificate and client certificates (RAVEN-2, RAVEN-3, TABLET, admin) with TAK Server's own scripts. Client keys use TAK's default password, `atakatak`.
- `CoreConfig.xml` is the example config from the source with these changes:
  - It has only the TLS input on 8089 and the admin web UI on 8443.
  - It has no federation.
  - It uses the generated `localhost.jks`.
  - It uses a demo database password.
- `maven-mirror.gradle` points Maven Central at Google's mirror of it.

Things that went wrong on the way, and the fixes now in `setup.sh`:
- **Maven Central:** it answered with HTTP 429 (too many requests). The build now goes through Google's mirror of it.
- **Release tag:** the version comes from `git describe`, which ignores the lightweight release tag. `setup.sh` re-tags the release locally as an annotated tag.
- **Locale:** under an ASCII locale, `javac` rejects UTF-8 characters in the source. The build now runs with `C.UTF-8`.
- **Admin UI lint:** the UI's old `react-scripts` rejects the newer eslint plugin npm installs. The build sets `DISABLE_ESLINT_PLUGIN=true`.
- **PostGIS:** Ubuntu's PostGIS package needs the latest PostgreSQL 16 minor release. Run `apt-get install --only-upgrade postgresql-16` before setup, or `CREATE EXTENSION postgis` fails with an undefined symbol.

What Tessera had to change to work with it:
- **Server hello:** on connect, TAK Server sends a `t-x-takp-v` protocol message. `tessera listen` shows it, and the site's recording leaves it out.
- **Fast one-shot sends:** a client that connects, sends and hangs up within a few milliseconds loses its report, because the server removes the subscription before it has finished setting it up. `tessera send` now waits for the protocol message before sending, and `--stream` keeps one connection open for many reports.
- **Flow tags:** every relayed report comes back with a `_flow-tags_` element in its detail, which Tessera keeps as an unknown detail.

Generated certificates and keys stay in the work folder (`build-takserver/`, ignored by git) and are never committed.
