#!/usr/bin/env bash
# Pull request check, run by CI (.github/workflows/ci.yml, job "version-changelog"):
# a pull request that changes the firmware must come with a version and a
# changelog entry.
#
#   bash scripts/ci/version_check.sh <base> [<head>]
#
# <base> is what the pull request is merged into, <head> the pull request
# (default HEAD). Locally, from the repository root:
#   git fetch origin main && bash scripts/ci/version_check.sh origin/main
#
# Rules, only when a file of FIRMWARE_PATHS changed between base and head:
#   1. CHANGELOG.md changed too.
#   2. FIRMWARE_VERSION (src/version.h) is not lower than on the base.
#   3. That version is not released yet (no tag v<version>): a released version
#      is never added to, the next change needs the next number.
# A top "## [Unreleased]" entry in CHANGELOG.md skips 2 and 3, as in
# repo_checks.sh. That FIRMWARE_VERSION equals the top changelog entry is
# checked there, not here.
#
# Tags are looked up in the local repository and on the remote TAG_REMOTE
# (default origin; "." = local tags only, used by test_version_check.sh).
# Test: bash scripts/ci/test_version_check.sh
set -euo pipefail

base=${1:?usage: version_check.sh <base> [<head>]}
head=${2:-HEAD}
remote=${TAG_REMOTE:-origin}

# What goes into the firmware binary.
FIRMWARE_PATHS='^(src/|include/|lib/|platformio\.ini$)'
RELEASES="https://github.com/vincentmakes/ComfoSense-Touch/releases"

if ! changed=$(git diff --name-only "$base...$head" 2>/dev/null); then
  echo "::error::version_check.sh: cannot compare $base and $head (commit missing, or no common history fetched)"
  exit 1
fi

firmware=$(grep -E "$FIRMWARE_PATHS" <<< "$changed" || true)
if [ -z "$firmware" ]; then
  echo "OK  no firmware file changed: no version or changelog entry needed"
  exit 0
fi
count=$(wc -l <<< "$firmware" | tr -d ' ')
first=$(head -n 1 <<< "$firmware")
echo "Firmware files changed: $count (first: $first)"

version_at() {
  git show "$1:src/version.h" 2>/dev/null \
    | sed -n 's/^#define FIRMWARE_VERSION "\(.*\)"/\1/p' | head -n 1
}
# A file the pull request did not touch is read from the base: locally the
# head can be behind the base, and the merge takes the base's file then. (In
# CI the head is the merge commit, where both are the same.)
side_of() {
  if grep -qxF "$1" <<< "$changed"; then echo "$head"; else echo "$base"; fi
}
base_version=$(version_at "$base")
head_version=$(version_at "$(side_of src/version.h)")
top=$(git show "$(side_of CHANGELOG.md):CHANGELOG.md" 2>/dev/null \
  | sed -n 's/^## \[\([^]]*\)\].*/\1/p' | head -n 1)

fail=0

# 1. A changelog entry
if grep -qx 'CHANGELOG.md' <<< "$changed"; then
  echo "OK  CHANGELOG.md changed"
else
  echo "::error file=CHANGELOG.md::This pull request changes the firmware ($count files, e.g. $first) but not CHANGELOG.md. Add what changes for the user to the top entry (see .github/pull_request_template.md)."
  fail=1
fi

if [ "$top" = "Unreleased" ]; then
  echo "Version check skipped: top CHANGELOG entry is [Unreleased] (version.h: $head_version)"
  exit $fail
fi
if [ -z "$head_version" ]; then
  echo "::error file=src/version.h::FIRMWARE_VERSION not found"
  exit 1
fi

# 2. Never a lower version than the base
if [ -n "$base_version" ] && [ "$head_version" != "$base_version" ] \
   && [ "$(printf '%s\n%s\n' "$base_version" "$head_version" | sort -V | tail -n 1)" != "$head_version" ]; then
  echo "::error file=src/version.h::FIRMWARE_VERSION is $head_version, lower than $base_version on the base branch."
  fail=1
fi

# 3. Not a released version
released=0
if git rev-parse -q --verify "refs/tags/v$head_version" >/dev/null; then
  released=1
elif ! tags=$(git ls-remote --tags "$remote" "refs/tags/v$head_version"); then
  echo "::error::version_check.sh: cannot read the tags of \"$remote\" to see whether $head_version is released. Run the check again."
  exit 1
elif [ -n "$tags" ]; then
  released=1
fi
if [ $released -eq 1 ]; then
  echo "::error file=src/version.h::FIRMWARE_VERSION is $head_version, which is already released ($RELEASES). This pull request changes the firmware, so it needs the next version: raise FIRMWARE_VERSION in src/version.h (last number for a fix, middle number for something new) and start a new \"## [x.y.z] - date\" entry with the same number at the top of CHANGELOG.md."
  fail=1
elif [ "$head_version" = "$base_version" ]; then
  echo "OK  version $head_version is not released yet: the change goes into its changelog entry"
else
  echo "OK  version $base_version -> $head_version, not released yet"
fi

exit $fail
