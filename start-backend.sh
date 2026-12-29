#!/usr/bin/env bash
set -e
cd "$(dirname "$0")/backend"
export JAVA_HOME="${JAVA_HOME:-/usr/lib/jvm/java-21-openjdk-amd64}"
export PATH="$JAVA_HOME/bin:$PATH"
exec ./mvnw spring-boot:run
