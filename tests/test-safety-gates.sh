#!/usr/bin/env bash
set -euo pipefail

# 許可フラグがない危険操作は、.env やポートを見る前に止まる。
REPO_ROOT=$(CDPATH='' cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
export M5_ENV_FILE=/nonexistent

expect_rejected() {
  if "$@" > /dev/null 2>&1; then
    printf '許可なしで成功しました: %s\n' "$*" >&2
    exit 1
  fi
}

expect_rejected "$REPO_ROOT/scripts/backup-flash.sh"
expect_rejected "$REPO_ROOT/scripts/monitor.sh"
expect_rejected "$REPO_ROOT/scripts/restore-flash.sh"
expect_rejected "$REPO_ROOT/scripts/flash-cardputer-firmware.sh" --allow-flash
expect_rejected python3 "$REPO_ROOT/scripts/app_slot.py" install --slot nemo32 app.bin
expect_rejected python3 "$REPO_ROOT/scripts/app_slot.py" restore --slot nemo32
expect_rejected task --dir "$REPO_ROOT" checker:install:run

printf 'safety gate tests: OK\n'
