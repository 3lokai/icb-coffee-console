#!/usr/bin/env bash
# Mirror upstream references into third_party/ (gitignored) at pinned commits.
# Re-run safely: existing clones are left alone and their commit is checked.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p third_party

# name  url  commit
refs=(
  "waveshare-4.3c https://github.com/waveshareteam/ESP32-S3-Touch-LCD-4.3C 44e412f08c1e68c0da826bc5f51436f156a02eea"
  "beanconqueror  https://github.com/graphefruit/Beanconqueror              8fd93502b85f943de4f06431f4c95d24ce22da61"
)

for r in "${refs[@]}"; do
  read -r name url commit <<<"$r"
  dir="third_party/$name"
  if [ ! -d "$dir/.git" ]; then
    git clone -q --filter=blob:none "$url" "$dir"
    git -C "$dir" checkout -q "$commit"
  fi
  have=$(git -C "$dir" rev-parse HEAD)
  [ "$have" = "$commit" ] || echo "WARN $name is at $have, expected $commit" >&2
  echo "$name $have"
done
