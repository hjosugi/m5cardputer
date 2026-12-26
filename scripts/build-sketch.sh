#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR=$(CDPATH='' cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source=lib/common.sh
source "$SCRIPT_DIR/lib/common.sh"

[[ $# == 1 && $1 =~ ^[A-Za-z]+$ && -d $M5_REPO_ROOT/firmware/$1 ]] || die "使用方法: $0 <firmware/ のスケッチ名>"
require_command arduino-cli
configure_arduino_env

arduino_cli compile \
  --fqbn m5stack:esp32:m5stack_cardputer:PartitionScheme=default_8MB \
  --build-path "$M5_REPO_ROOT/.local/build/$1" \
  "$M5_REPO_ROOT/firmware/$1"
log "ビルド完了: .local/build/$1（実機への書込みなし）"
