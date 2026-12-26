#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR=$(CDPATH='' cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source=lib/common.sh
source "$SCRIPT_DIR/lib/common.sh"
cd "$M5_REPO_ROOT"

mapfile -d '' shell_files < <(find scripts tests screen-link -type f -name '*.sh' -print0 | sort -z)
shellcheck -x "${shell_files[@]}"
shfmt -d -i 2 -ci -sr "${shell_files[@]}"
actionlint .github/workflows/*.yml
task --list-all > /dev/null

awk -F '\t' '
  /^#/ || NF == 0 { next }
  NF != 5 || $5 !~ /^[0-9]+$/ || seen[$1]++ { printf "config/boards.tsv:%d: 不正な行です\n", NR > "/dev/stderr"; exit 1 }
' config/boards.tsv

python3 scripts/check-markdown-links.py
python3 -m unittest discover -s tests
tests/test-common.sh
tests/test-setup-wizard.sh
tests/test-safety-gates.sh
scripts/audit-public-tree.sh
log "検査が完了しました。"
