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
for f in src/secrets.h; do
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

# 4. The headers of the setup page and the web app must be the build of portal/web/ and portal/app/
if python3 scripts/portal/build.py --check; then
  echo "OK  src/portal/portal_page.h is the build of portal/web/, src/portal/app_page.h of portal/app/"
else
  echo "::error file=src/portal/portal_page.h::src/portal/portal_page.h or src/portal/app_page.h is out of date - run python3 scripts/portal/build.py and commit it"
  fail=1
fi

# 5. No PubSubClient is assigned from a temporary: the temporary frees the
#    buffer the member then keeps (restart loop in 2.0.0). Comment lines skipped.
assigned=$(grep -rnE '=[[:space:]]*PubSubClient[[:space:]]*\(' src \
  | grep -vE '^[^:]+:[0-9]+:[[:space:]]*(//|/\*|\*)' || true)
if [ -z "$assigned" ]; then
  echo "OK  no PubSubClient assigned from a temporary"
else
  while IFS= read -r line; do
    file=${line%%:*}
    rest=${line#*:}
    echo "::error file=$file,line=${rest%%:*}::PubSubClient assigned from a temporary. Build it in the member initialiser list instead (MQTT::MQTT() : client(wifiClient) {})."
  done <<< "$assigned"
  fail=1
fi

# 6. Author credit: never loosen or remove this check (CLAUDE.md, "Author and
#    credit (never remove)"; the MIT licence keeps the copyright notice in every copy).
credit=0
credit_fail() {
  echo "::error file=$1::$2 The author credit must stay (see CLAUDE.md, \"Author and credit (never remove)\")."
  credit=1
}
if ! grep -qE '^Copyright \(c\) 20[0-9-]* Vincent Verdet$' LICENSE 2>/dev/null; then
  credit_fail LICENSE "LICENSE has no line \"Copyright (c) <years> Vincent Verdet\"."
fi
if ! grep -qF 'Copyright (c) 2012 Andrea Baccega <me@andreabaccega.com>' LICENSE 2>/dev/null; then
  credit_fail LICENSE "LICENSE has lost the line \"Copyright (c) 2012 Andrea Baccega <me@andreabaccega.com>\"."
fi
author_section=$(awk '/^## Author$/ {on=1; next} on && /^## / {exit} on' README.md 2>/dev/null || true)
if ! grep -qx '## Author' README.md 2>/dev/null; then
  credit_fail README.md "README.md has no \"## Author\" section."
elif ! grep -qF 'Vincent Verdet' <<< "$author_section"; then
  credit_fail README.md "The \"## Author\" section of README.md does not name Vincent Verdet."
fi
if ! grep -qF 'Vincent Verdet' docs/index.md 2>/dev/null; then
  credit_fail docs/index.md "docs/index.md does not name Vincent Verdet (the \"Made by\" line at its end)."
fi
if ! grep -qx '## Author and credit (never remove)' CLAUDE.md 2>/dev/null; then
  credit_fail CLAUDE.md "CLAUDE.md has no section \"## Author and credit (never remove)\"."
fi
if [ ! -f AGENTS.md ]; then
  credit_fail AGENTS.md "AGENTS.md is missing (the credit rule for AI agents)."
else
  grep -qF 'Vincent Verdet' AGENTS.md || credit_fail AGENTS.md "AGENTS.md does not name Vincent Verdet."
  grep -qiF 'never remove' AGENTS.md || credit_fail AGENTS.md "AGENTS.md does not say \"never remove\"."
fi
if [ $credit -eq 0 ]; then echo "OK  author credit (LICENSE, README.md, docs/index.md, CLAUDE.md, AGENTS.md)"; else fail=1; fi

# 7. Credit line of the device's own pages: the author's name stays on the
#    setup page, the web app and the web log page (CLAUDE.md, "Author and credit (never remove)")
for f in portal/web/index.html portal/app/index.html src/ota/ota.cpp; do
  if grep -q "Vincent Verdet" "$f"; then
    echo "OK  credit line in $f"
  else
    echo "::error file=$f::the credit line with \"Vincent Verdet\" is gone. It must stay (see CLAUDE.md, \"Author and credit (never remove)\")."
    fail=1
  fi
done

exit $fail
