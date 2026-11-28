#!/usr/bin/env bash
# Publishes the web build to the gh-pages branch (served by GitHub Pages from its root).
# Usage: web/deploy.sh [build-dir]   (default build-web; run `make build-web` first)
set -euo pipefail

BUILD_DIR="${1:-build-web}"
REMOTE="${REMOTE:-origin}"
BRANCH="gh-pages"
FILES=(index.html index.js index.wasm index.data)

cd "$(git rev-parse --show-toplevel)"
for file in "${FILES[@]}"; do
    if [ ! -f "$BUILD_DIR/$file" ]; then
        echo "Missing $BUILD_DIR/$file; run 'make configure-web build-web' first" >&2
        exit 1
    fi
done

source_commit="$(git rev-parse --short HEAD)"
if ! git diff --quiet HEAD; then
    source_commit="$source_commit (with uncommitted changes)"
fi

worktree="$(mktemp -d)"
cleanup() { git worktree remove --force "$worktree" >/dev/null 2>&1 || rm -rf "$worktree"; }
trap cleanup EXIT

if git fetch --quiet "$REMOTE" "$BRANCH" 2>/dev/null; then
    git worktree add --quiet -B "$BRANCH" "$worktree" FETCH_HEAD
elif git show-ref --verify --quiet "refs/heads/$BRANCH"; then
    git worktree add --quiet "$worktree" "$BRANCH"
else
    git worktree add --quiet --detach "$worktree"
    git -C "$worktree" switch --quiet --orphan "$BRANCH"
fi

# The branch holds only the site: replace everything with the new build
find "$worktree" -mindepth 1 -maxdepth 1 ! -name .git -exec rm -rf {} +
for file in "${FILES[@]}"; do
    cp "$BUILD_DIR/$file" "$worktree/"
done
touch "$worktree/.nojekyll"

git -C "$worktree" add -A
if git -C "$worktree" diff --cached --quiet; then
    echo "gh-pages is already up to date"
else
    git -C "$worktree" commit --quiet -m "Deploy web build from $source_commit"
    echo "Committed web build from $source_commit to $BRANCH"
fi
git -C "$worktree" push "$REMOTE" "$BRANCH"
