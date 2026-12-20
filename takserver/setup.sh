#!/bin/bash
# Builds the official TAK Server (TAK Product Center, GPLv3) from source and
# prepares a local run folder: database, certificates and CoreConfig.
#
# Usage: takserver/setup.sh [WORKDIR]      (default: build-takserver)
# Needs: git, Java 17, PostgreSQL 16 with PostGIS (postgresql-16-postgis-3),
#        openssl, and sudo/root for the database role.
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
#    martiuser is not a superuser. The schema needs the postgis and pgcrypto extensions,
#    and postgis can only be created by a superuser, so postgres creates both first.
#    The password is random, made here, and only written to the run folder's CoreConfig.xml.
DB_PASSWORD="$(openssl rand -hex 16)"
sudo -u postgres psql -q -c "DO \$\$ BEGIN CREATE ROLE martiuser LOGIN NOSUPERUSER INHERIT NOCREATEDB NOCREATEROLE; EXCEPTION WHEN duplicate_object THEN NULL; END \$\$;"
# Stdin, not -c, so the password doesn't show up in the process list.
printf "ALTER ROLE martiuser LOGIN NOSUPERUSER NOCREATEDB NOCREATEROLE PASSWORD '%s';\n" "$DB_PASSWORD" \
  | sudo -u postgres psql -q
sudo -u postgres createdb --owner=martiuser cot 2>/dev/null || true
sudo -u postgres psql -q -d cot -c "CREATE EXTENSION IF NOT EXISTS postgis; CREATE EXTENSION IF NOT EXISTS pgcrypto;"

# 4. Run folder: config, and certificates from TAK Server's own scripts.
RUN="$WORK/run"
mkdir -p "$RUN"
(umask 077 && sed "s/TESSERA_DB_PASSWORD/$DB_PASSWORD/" "$HERE/CoreConfig.xml" > "$RUN/CoreConfig.xml")
# umask only applies to a new file; an older run may have left these readable by everyone.
# TAK Server copies the config to CoreConfig.xml.backup, which holds the password too.
chmod 600 "$RUN/CoreConfig.xml"
[ ! -f "$RUN/CoreConfig.xml.backup" ] || chmod 600 "$RUN/CoreConfig.xml.backup"
# Every file the steps below make. If any is missing (say a run stopped partway), all of
# them are made again from a new CA, in a temporary folder that replaces certs/ only when
# every step has worked.
CERT_FILES="ca.pem truststore-root.jks localhost.jks"
for c in RAVEN-2 RAVEN-3 TABLET admin; do CERT_FILES="$CERT_FILES $c.pem $c.key $c.p12"; done
certs_complete() {
  for f in $CERT_FILES; do [ -f "$RUN/certs/files/$f" ] || return 1; done
}
if ! certs_complete; then
  rm -rf "$RUN/certs.new"
  cp -r "$WORK/src/src/takserver-core/scripts/certs" "$RUN/certs.new"
  (cd "$RUN/certs.new" && export STATE=AL CITY=Huntsville ORGANIZATIONAL_UNIT=Demo \
    && ./makeRootCa.sh --ca-name "Tessera Demo Root CA" \
    && ./makeCert.sh server localhost \
    && for c in RAVEN-2 RAVEN-3 TABLET admin; do ./makeCert.sh client "$c" || exit 1; done) \
    || { echo "setup.sh: a certificate script failed; certs/ is unchanged" >&2; exit 1; }
  for f in $CERT_FILES; do
    [ -f "$RUN/certs.new/files/$f" ] \
      || { echo "setup.sh: certificate scripts did not make $f; certs/ is unchanged" >&2; exit 1; }
  done
  rm -rf "$RUN/certs"
  mv "$RUN/certs.new" "$RUN/certs"
fi
(cd "$RUN" && java -jar "$(ls "$WORK"/src/src/takserver-schemamanager/build/libs/schemamanager-*-uber.jar | head -1)" upgrade)
echo "Ready. Start it with: takserver/start.sh $WORK"
