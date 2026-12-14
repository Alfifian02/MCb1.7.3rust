#!/usr/bin/env bash
# Restores the files that upstream tracks but that a fresh `git add -A` silently skips because they match
# .gitignore ([Dd]ebug/, [Ll]og/, *.png, headers/ ...). Run from the root of YOUR repo.
set -euo pipefail

UPSTREAM_URL="${UPSTREAM_URL:-https://github.com/JuanFunkin/ShipwrightAndroid.git}"
UPSTREAM_BRANCH="${UPSTREAM_BRANCH:-main}"
LIST="$(cd "$(dirname "$0")" && pwd)/tracked-but-ignored.txt"

git rev-parse --is-inside-work-tree >/dev/null
git remote get-url upstream >/dev/null 2>&1 || git remote add upstream "$UPSTREAM_URL"
git fetch --quiet --depth=1 upstream "$UPSTREAM_BRANCH"

# `git checkout <ref> -- <paths>` writes the files AND stages them, regardless of .gitignore.
xargs -a "$LIST" git checkout "upstream/$UPSTREAM_BRANCH" --

echo
echo "== Audit: files upstream has that this repo still lacks (should be empty; a few of YOUR own edits are fine) =="
missing="$(comm -23 <(git ls-tree -r --name-only "upstream/$UPSTREAM_BRANCH" | sort) <(git ls-files | sort))"
if [ -z "$missing" ]; then echo "(none)"; else echo "$missing"; fi
echo
echo "Staged $(git diff --cached --name-only | wc -l) file(s). Now run:  git commit -m 'Restore files dropped by .gitignore'"
