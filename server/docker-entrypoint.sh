#!/bin/sh
set -eu
cert_source="${TLS_CERT_FILE:-/run/certs/fullchain.pem}"
key_source="${TLS_KEY_FILE:-/run/certs/privkey.pem}"
cert_target="/tmp/local-team-certs/fullchain.pem"
key_target="/tmp/local-team-certs/privkey.pem"
mkdir -p /tmp/local-team-certs
cp "$cert_source" "$cert_target"
cp "$key_source" "$key_target"
chown node:node "$cert_target" "$key_target"
chmod 644 "$cert_target"
chmod 600 "$key_target"
export TLS_CERT_FILE="$cert_target"
export TLS_KEY_FILE="$key_target"
exec su-exec node node index.js
