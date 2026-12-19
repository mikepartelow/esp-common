#!/usr/bin/env bash
# Prints the release version all components agree on (e.g. 0.1.0), and checks
# that CHANGELOG.md has a section for it. Fails if anything disagrees.
set -euo pipefail

cd "$(dirname "$0")/.."
versions=$(sed -n 's/^version: *"\{0,1\}\([^"]*\)"\{0,1\} *$/\1/p' components/*/idf_component.yml | sort -u)
if [[ $(wc -l <<<"$versions") != 1 || -z $versions ]]; then
  echo "components disagree on version: $(tr '\n' ' ' <<<"$versions")" >&2
  exit 1
fi
if ! grep -q "^## v$versions\b" CHANGELOG.md; then
  echo "CHANGELOG.md has no '## v$versions' section" >&2
  exit 1
fi
echo "$versions"
