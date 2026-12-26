#!/usr/bin/env bash
# Test of scripts/ci/version_check.sh, run by CI (job "repo-checks"):
# a throwaway repository per case, tags looked up locally (TAG_REMOTE=.).
# Run from anywhere: bash scripts/ci/test_version_check.sh
set -euo pipefail

check=$(cd "$(dirname "$0")" && pwd)/version_check.sh
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

export GIT_AUTHOR_NAME=test GIT_AUTHOR_EMAIL=test@example.invalid
export GIT_COMMITTER_NAME=test GIT_COMMITTER_EMAIL=test@example.invalid
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null
export TAG_REMOTE=.

failed=0
cases=0

set_version() {
  printf '#ifndef VERSION_H\n#define VERSION_H\n#define FIRMWARE_VERSION "%s"\n#endif\n' "$1" > src/version.h
}

# A repository whose branch "main" is at version $1; "released" tags it v$1.
new_repo() {
  repo="$tmp/case$cases"
  mkdir -p "$repo" && cd "$repo"
  git init -q -b main .
  mkdir -p src include docs website
  set_version "$1"
  echo 'int main() { return 0; }' > src/main.cpp
  echo '[env:esp32s3]' > platformio.ini
  echo 'docs' > docs/index.md
  printf '# Changelog\n\n## [%s] - 2026-01-01\n\n- First.\n' "$1" > CHANGELOG.md
  git add -A && git commit -q -m base
  if [ "${2:-}" = "released" ]; then git tag "v$1"; fi
  git checkout -q -b change
}

# Puts a new entry for version $1 above the others.
new_entry() {
  { printf '# Changelog\n\n## [%s] - 2026-01-02\n\n- New.\n\n' "$1"; tail -n +3 CHANGELOG.md; } > CHANGELOG.new
  mv CHANGELOG.new CHANGELOG.md
}

# expect <pass|fail> <name> [<text the output must contain>]
expect() {
  git add -A && git commit -q --allow-empty -m change
  local out status=0
  out=$(bash "$check" main HEAD 2>&1) || status=$?
  local got=pass
  if [ $status -ne 0 ]; then got=fail; fi
  if [ "$got" != "$1" ]; then
    echo "FAIL  $2: expected $1, got $got (exit $status)"; echo "$out" | sed 's/^/      /'
    failed=1
  elif [ -n "${3:-}" ] && ! grep -qF -- "$3" <<< "$out"; then
    echo "FAIL  $2: output does not contain \"$3\""; echo "$out" | sed 's/^/      /'
    failed=1
  else
    echo "ok    $2"
  fi
  cases=$((cases + 1))
}

new_repo 1.0.0 released
echo 'more' >> docs/index.md; echo 'site' > website/index.html
expect pass "docs and site only: nothing needed" "no firmware file changed"

new_repo 1.0.0 released
echo '// change' >> src/main.cpp
expect fail "firmware changed, nothing else" "but not CHANGELOG.md"

new_repo 1.0.0 released
echo '-D X=1' >> platformio.ini
expect fail "platformio.ini counts as firmware" "but not CHANGELOG.md"

new_repo 1.0.0 released
echo '#define X 1' > include/lv_conf.h
expect fail "include/ counts as firmware" "but not CHANGELOG.md"

new_repo 1.0.0 released
echo '// change' >> src/main.cpp; echo '- Added to the released entry.' >> CHANGELOG.md
expect fail "changelog line added to a released version" "already released"

new_repo 1.0.0 released
echo '// change' >> src/main.cpp; set_version 1.0.1
expect fail "version raised, no changelog entry" "but not CHANGELOG.md"

new_repo 1.0.0 released
echo '// change' >> src/main.cpp; set_version 1.0.1; new_entry 1.0.1
expect pass "version raised with its entry" "1.0.0 -> 1.0.1"

new_repo 1.9.0 released
echo '// change' >> src/main.cpp; set_version 1.10.0; new_entry 1.10.0
expect pass "1.10.0 is higher than 1.9.0" "1.9.0 -> 1.10.0"

new_repo 1.1.0
echo '// change' >> src/main.cpp; echo '- Second change of 1.1.0.' >> CHANGELOG.md
expect pass "version not released yet: entry added to it" "not released yet"

new_repo 1.1.0
echo '// change' >> src/main.cpp
expect fail "version not released yet, but no changelog line" "but not CHANGELOG.md"

new_repo 1.1.0 released
echo '// change' >> src/main.cpp; set_version 1.0.5; new_entry 1.0.5
expect fail "version lowered" "lower than 1.1.0"

new_repo 1.0.0 released
echo '// change' >> src/main.cpp; new_entry Unreleased
expect pass "top entry [Unreleased]" "Version check skipped"

# The base moved on after the branch was made: only the branch's own changes count.
new_repo 1.0.0 released
echo 'more' >> docs/index.md
git add -A && git commit -q -m "docs on the branch"
git checkout -q main
echo '// on main' >> src/main.cpp; set_version 1.0.1; new_entry 1.0.1
git add -A && git commit -q -m "firmware on main"
git checkout -q change
expect pass "firmware changed on the base only" "no firmware file changed"

# A branch made before the base raised its version: the merge has the base's version.
new_repo 1.0.0 released
echo '// change' >> src/main.cpp
git add -A && git commit -q -m "firmware on the branch"
git checkout -q main
set_version 1.1.0; new_entry 1.1.0
git add -A && git commit -q -m "1.1.0 on main, not released"
git checkout -q change
expect fail "behind the base: only the changelog line is missing" "but not CHANGELOG.md"
if bash "$check" main HEAD 2>&1 | grep -qE "lower than|already released"; then
  echo "FAIL  behind the base: the version was judged from the branch's old file"; failed=1
fi

new_repo 1.0.0 released
out=$(bash "$check" no-such-branch HEAD 2>&1) && status=0 || status=$?
if [ $status -ne 0 ] && grep -qF "cannot compare" <<< "$out"; then
  echo "ok    unknown base fails with a clear message"
else
  echo "FAIL  unknown base: exit $status"; echo "$out" | sed 's/^/      /'; failed=1
fi
cases=$((cases + 1))

echo
if [ $failed -eq 0 ]; then echo "version_check.sh: all $cases cases passed"; else echo "version_check.sh: FAILED"; fi
exit $failed
