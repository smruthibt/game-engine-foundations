#!/bin/sh
# Publishes web/dist to GitHub Pages (the gh-pages branch). Run web/build.sh first.
set -e
cd "$(dirname "$0")/.."
test -f web/dist/index.html || { echo "Run web/build.sh first"; exit 1; }
touch web/dist/.nojekyll

git fetch -q origin
index=$(mktemp -d)/index
GIT_INDEX_FILE=$index git --work-tree=web/dist add -A -f .
tree=$(GIT_INDEX_FILE=$index git write-tree)
parent=$(git rev-parse -q --verify refs/remotes/origin/gh-pages || true)
commit=$(git commit-tree "$tree" ${parent:+-p "$parent"} -m "Publish games site")
git push origin "$commit:refs/heads/gh-pages"
