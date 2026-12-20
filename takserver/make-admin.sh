#!/bin/bash
# Gives the generated `admin` client certificate TAK Server's admin role, so admin.p12
# can open the admin UI on https://localhost:8443. TAK Server's UserManager does this,
# and it only works while the server is running. start.sh calls this once the services
# are up; run it by hand if that step timed out.
# Usage: takserver/make-admin.sh [WORKDIR]      (default: build-takserver)
set -euo pipefail
WORK="$(realpath -m "${1:-build-takserver}")"
TRIES=${TRIES:-12}
cd "$WORK/run"
export JAVA_HOME=${JAVA_HOME:-/usr/lib/jvm/java-17-openjdk-amd64}
export PATH="$JAVA_HOME/bin:$PATH"
JAR=$(ls "$WORK"/src/src/takserver-usermanager/build/libs/UserManager-*-all.jar | head -1)
# UserManager joins the running server's Ignite cluster and needs an Ignite config to do so.
# Keep it in its own folder so the server never picks it up.
mkdir -p usermanager
cp "$WORK/src/src/takserver-core/example/TAKIgniteConfig.example.xml" usermanager/TAKIgniteConfig.xml
export TAKCL_TAKIGNITECONFIG_PATH="$PWD/usermanager/TAKIgniteConfig.xml"
export TAKCL_CORECONFIG_PATH=CoreConfig.xml

# Done when UserAuthenticationFile.xml has this admin.pem (by fingerprint) as ROLE_ADMIN.
FP=$(openssl x509 -in certs/files/admin.pem -noout -fingerprint -sha256 | cut -d= -f2)
is_admin() {
  grep -q "fingerprint=\"$FP\"[^>]*role=\"ROLE_ADMIN\"" UserAuthenticationFile.xml 2>/dev/null
}
for i in $(seq 1 "$TRIES"); do
  java -jar "$JAR" certmod -A certs/files/admin.pem > usermanager/log.txt 2>&1 || true
  if is_admin; then
    echo "admin.pem has the admin role."
    exit 0
  fi
  [ "$i" -lt "$TRIES" ] && sleep 10
done
echo "make-admin.sh: could not give admin.pem the admin role. Is TAK Server running? See $PWD/usermanager/log.txt" >&2
exit 1
