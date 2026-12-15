#!/bin/bash
# Builds the official TAK Server (TAK Product Center, GPLv3) from source and
# prepares a local run folder: database, certificates and CoreConfig.
#
# Usage: takserver/setup.sh [WORKDIR]      (default: build-takserver)
# Needs: git, Java 17, PostgreSQL 16 with PostGIS (postgresql-16-postgis-3),
#        and sudo/root for the database role.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="$(realpath -m "${1:-build-takserver}")"
TAG=5.7-RELEASE-14
export JAVA_HOME=${JAVA_HOME:-/usr/lib/jvm/java-17-openjdk-amd64}
# The source has UTF-8 characters; javac fails on them under an ASCII locale.
export LC_ALL=C.UTF-8 LANG=C.UTF-8
export JAVA_TOOL_OPTIONS="${JAVA_TOOL_OPTIONS:-} -Dfile.encoding=UTF-8"
# The admin UI pins old react-scripts, but npm pulls a newer eslint plugin that its lint
# config rejects. Skip lint at build time; the UI is still built.
export DISABLE_ESLINT_PLUGIN=true
mkdir -p "$WORK"

# 1. Source. The build reads its version from `git describe`, which needs an
#    annotated tag; the published release tag is lightweight, so re-tag locally.
if [ ! -d "$WORK/src/.git" ]; then
  git clone --depth 1 --branch "$TAG" https://github.com/TAK-Product-Center/Server.git "$WORK/src"
fi
git -C "$WORK/src" -c user.name=local -c user.email=local@localhost tag -f -a "$TAG" -m "$TAG" HEAD >/dev/null

# 2. Build. Maven Central can rate-limit (HTTP 429); the init script uses Google's mirror of it.
(cd "$WORK/src/src" && ./gradlew --no-daemon --max-workers=2 -I "$HERE/maven-mirror.gradle" \
  clean bootWar bootJar shadowJar -x test)

# 3. Database: the role and database TAK Server expects, then its schema.
sudo -u postgres psql -q -c "DO \$\$ BEGIN CREATE ROLE martiuser LOGIN SUPERUSER INHERIT CREATEDB NOCREATEROLE; EXCEPTION WHEN duplicate_object THEN NULL; END \$\$;"
sudo -u postgres psql -q -c "ALTER ROLE martiuser PASSWORD 'tessera-demo';"
sudo -u postgres createdb --owner=martiuser cot 2>/dev/null || true

# 4. Run folder: config, and certificates from TAK Server's own scripts.
RUN="$WORK/run"
mkdir -p "$RUN"
cp "$HERE/CoreConfig.xml" "$RUN/CoreConfig.xml"
if [ ! -f "$RUN/certs/files/ca.pem" ]; then
  cp -r "$WORK/src/src/takserver-core/scripts/certs" "$RUN/"
  (cd "$RUN/certs" && export STATE=AL CITY=Huntsville ORGANIZATIONAL_UNIT=Demo \
    && ./makeRootCa.sh --ca-name "Tessera Demo Root CA" \
    && ./makeCert.sh server localhost \
    && for c in RAVEN-2 RAVEN-3 TABLET admin; do ./makeCert.sh client "$c"; done)
fi
(cd "$RUN" && java -jar "$(ls "$WORK"/src/src/takserver-schemamanager/build/libs/schemamanager-*-uber.jar | head -1)" upgrade)
echo "Ready. Start it with: takserver/start.sh $WORK"
