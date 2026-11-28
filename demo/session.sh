#!/usr/bin/env bash
set -euo pipefail

db=$(mktemp /tmp/it-XXXX.db)
trap 'rm -f "${db}"*' EXIT

timeout --foreground 600 /usr/local/bin/storeforge_cli --db "$db"
