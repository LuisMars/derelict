#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Puts main's files as one new commit on the public repository: tools/publish.sh "What changed"
# The public repository has its own history (branch public): this one's holds old pictures that must stay out of it.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ $# == 1 ]] || { echo "usage: $0 MESSAGE" >&2; exit 2; }
export GIT_AUTHOR_NAME=LuisMars GIT_AUTHOR_EMAIL=4600305+LuisMars@users.noreply.github.com
export GIT_COMMITTER_NAME=$GIT_AUTHOR_NAME GIT_COMMITTER_EMAIL=$GIT_AUTHOR_EMAIL
GIT_INDEX_FILE=$(mktemp -u); export GIT_INDEX_FILE
trap 'rm -f "$GIT_INDEX_FILE"' EXIT
git read-tree main
git rm -rq --cached --ignore-unmatch docs/research docs/DESIGN.md docs/DESIGN2.md      # notes, not documentation
tree=$(git write-tree)
parent=()
if git rev-parse -q --verify refs/heads/public >/dev/null; then parent=(-p public); fi
git update-ref refs/heads/public "$(git commit-tree "$tree" "${parent[@]}" -m "$1")"
git log -1 --format='%h %an <%ae> %s' public
if git remote get-url origin >/dev/null 2>&1; then git push origin public:main; fi
