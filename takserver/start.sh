#!/bin/bash
# Starts TAK Server's three services from WORKDIR/run: config, messaging, then API,
# then gives the admin certificate the admin role (make-admin.sh).
# Usage: takserver/start.sh [WORKDIR]      (default: build-takserver)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="$(realpath -m "${1:-build-takserver}")"
cd "$WORK/run"
export JAVA_HOME=${JAVA_HOME:-/usr/lib/jvm/java-17-openjdk-amd64}
export PATH="$JAVA_HOME/bin:$PATH"
export IGNITE_HOME="$PWD/ignite"
# From TAK Server's README (Java 17 needs these --add-opens).
export JDK_JAVA_OPTIONS="-Dloader.path=WEB-INF/lib-provided,WEB-INF/lib,WEB-INF/classes,file:lib/ -Djava.net.preferIPv4Stack=true -Djava.security.egd=file:/dev/./urandom -DIGNITE_UPDATE_NOTIFIER=false -DIGNITE_QUIET=true -Dio.netty.tmpdir=$PWD -Djava.io.tmpdir=$PWD -Dio.netty.native.workdir=$PWD -Djdk.tls.client.protocols=TLSv1.2  --add-opens=java.base/sun.security.pkcs=ALL-UNNAMED --add-opens=java.base/sun.security.pkcs10=ALL-UNNAMED --add-opens=java.base/sun.security.util=ALL-UNNAMED --add-opens=java.base/sun.security.x509=ALL-UNNAMED --add-opens=java.base/sun.security.tools.keytool=ALL-UNNAMED --add-opens=java.base/jdk.internal.misc=ALL-UNNAMED --add-opens=java.base/sun.nio.ch=ALL-UNNAMED --add-opens=java.management/com.sun.jmx.mbeanserver=ALL-UNNAMED --add-opens=jdk.internal.jvmstat/sun.jvmstat.monitor=ALL-UNNAMED --add-opens=java.base/sun.reflect.generics.reflectiveObjects=ALL-UNNAMED --add-opens=jdk.management/com.sun.management.internal=ALL-UNNAMED --add-opens=java.base/java.io=ALL-UNNAMED --add-opens=java.base/java.nio=ALL-UNNAMED --add-opens=java.base/java.util=ALL-UNNAMED --add-opens=java.base/java.util.concurrent=ALL-UNNAMED --add-opens=java.base/java.util.concurrent.locks=ALL-UNNAMED --add-opens=java.base/java.util.concurrent.atomic=ALL-UNNAMED --add-opens=java.base/java.lang=ALL-UNNAMED --add-opens=java.base/java.lang.invoke=ALL-UNNAMED --add-opens=java.base/java.math=ALL-UNNAMED --add-opens=java.sql/java.sql=ALL-UNNAMED --add-opens=java.base/javax.net.ssl=ALL-UNNAMED --add-opens=java.base/java.net=ALL-UNNAMED --add-opens=jdk.unsupported/sun.misc=ALL-UNNAMED --add-opens=java.base/java.lang.ref=ALL-UNNAMED --add-opens=java.base/java.lang.reflect=ALL-UNNAMED --add-opens=java.base/java.security=ALL-UNNAMED --add-opens=java.base/java.security.ssl=ALL-UNNAMED --add-opens=java.base/java.security.cert=ALL-UNNAMED --add-opens=java.base/sun.security.rsa=ALL-UNNAMED --add-opens=java.base/sun.security.ssl=ALL-UNNAMED --add-opens=java.base/sun.security.x500=ALL-UNNAMED --add-opens=java.base/sun.security.pkcs12=ALL-UNNAMED --add-opens=java.base/sun.security.provider=ALL-UNNAMED --add-opens=java.base/javax.security.auth.x500=ALL-UNNAMED"
WAR=$(ls "$WORK"/src/src/takserver-core/build/libs/takserver-core-*.war | head -1)
JVM="-server -XX:+UseG1GC -XX:+DisableExplicitGC -Xmx2g"
java $JVM -Dspring.profiles.active=config,duplicatelogs -jar "$WAR" > logs-config.txt 2>&1 &
echo $! > pid-config
sleep 25
java $JVM -Dspring.profiles.active=messaging,duplicatelogs -jar "$WAR" > logs-messaging.txt 2>&1 &
echo $! > pid-messaging
sleep 20
java $JVM -Dspring.profiles.active=api,duplicatelogs -Dkeystore.pkcs12.legacy -jar "$WAR" > logs-api.txt 2>&1 &
echo $! > pid-api
echo "Started. TLS streaming on 8089. Logs in $PWD."
# The admin certificate gets its role only once the API service is up.
if "$HERE/make-admin.sh" "$WORK"; then
  echo "Admin UI on https://localhost:8443: import $PWD/certs/files/admin.p12 (password atakatak) into the browser."
else
  echo "Admin UI not ready: once the server is up, run takserver/make-admin.sh $WORK" >&2
fi
