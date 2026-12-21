#!/usr/bin/env bash
# Repository consistency checks, run by CI (.github/workflows/ci.yml).
# Run locally from the repository root: bash scripts/ci/repo_checks.sh
set -euo pipefail

fail=0

# 1. FIRMWARE_VERSION in src/version.h must match the top CHANGELOG.md entry
version=$(sed -n 's/^#define FIRMWARE_VERSION "\(.*\)"/\1/p' src/version.h)
top=$(sed -n 's/^## \[\([^]]*\)\].*/\1/p' CHANGELOG.md | head -n 1)
if [ -z "$version" ]; then
  echo "::error file=src/version.h::FIRMWARE_VERSION not found"
  fail=1
elif [ "$top" = "Unreleased" ]; then
  echo "Version check skipped: top CHANGELOG entry is [Unreleased] (version.h: $version)"
elif [ "$version" != "$top" ]; then
  echo "::error file=src/version.h::FIRMWARE_VERSION is $version but the top CHANGELOG.md entry is [$top]. Keep them in sync."
  fail=1
else
  echo "OK  version.h and CHANGELOG.md both at $version"
fi

# 2. Credentials files must never be committed
tracked=0
for f in src/secrets.h t5/src/secrets_t5.h; do
  if git ls-files --error-unmatch "$f" >/dev/null 2>&1; then
    echo "::error file=$f::$f is tracked by git - it holds credentials and must stay untracked"
    tracked=1
  fi
done
if [ $tracked -eq 0 ]; then echo "OK  no secrets file tracked"; else fail=1; fi

# 3. Home Assistant reference config must parse
python3 - <<'PY' || fail=1
import glob, sys, yaml
bad = 0
for path in sorted(glob.glob("docs/haconfig/*.yaml")):
    try:
        with open(path, encoding="utf-8") as fh:
            yaml.safe_load(fh)
        print("OK  " + path)
    except yaml.YAMLError as exc:
        print("::error file=%s::%s" % (path, str(exc).replace("\n", " ")))
        bad = 1
sys.exit(bad)
PY

# 4. The setup page's header must be the build of portal/web/
if python3 scripts/portal/build.py --check; then
  echo "OK  src/portal/portal_page.h is the build of portal/web/"
else
  echo "::error file=src/portal/portal_page.h::out of date - run python3 scripts/portal/build.py and commit it"
  fail=1
fi

exit $fail
