# Running the official TAK Server against Tessera

**Status: work in progress.** The source, certificates, database and config below are set up. The first build failed on rate limits from Maven Central and is running again through a mirror. The server hasn't been started against Tessera yet.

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

Generated certificates and keys stay in the work folder (`build-takserver/`, ignored by git) and are never committed.
