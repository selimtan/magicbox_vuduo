#!/bin/bash
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
cd "$root"
if test -e .git; then
    echo 'A Git checkout already exists; its files/index were left unchanged.'
    exit 1
fi
test -f handoff/git-history.bundle
git init
git config core.autocrlf false
git config core.filemode true
git bundle verify handoff/git-history.bundle
git fetch handoff/git-history.bundle refs/heads/main
git symbolic-ref HEAD refs/heads/main
git reset --mixed FETCH_HEAD
git remote add origin https://github.com/selimtan/magicbox_vuduo.git
echo 'Git history restored. Current source edits were preserved.'
git status --short
