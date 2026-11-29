#!/usr/bin/env bash
# Deletes compiler caches that are no longer useful.
#
#   prune_caches.sh newest <ref>   keep only the newest cache of each platform on <ref>
#   prune_caches.sh all <ref>      delete every cache of <ref>, for a deleted branch
#
# Needs GH_REPO, and a token allowed to write actions. DRY_RUN=1 only lists what would be deleted.
set -euo pipefail

mode="${1:?mode: newest or all}"
ref="${2:?ref, such as refs/heads/main}"

if [[ "$ref" != refs/heads/?* ]]; then
  echo "Not a branch ref: $ref" >&2
  exit 1
fi

case "$mode" in
  newest)
    # Cache keys end in the time they were saved. Group them by what comes before it.
    filter='group_by(.key | sub("-[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9:.]+Z$"; "")) | map(sort_by(.created_at) | .[:-1]) | add // []'
    ;;
  all)
    # New branches start from main's caches, never delete all of those.
    if [ "$ref" = "refs/heads/main" ]; then
      echo "Refusing to delete every cache of main." >&2
      exit 1
    fi
    filter='.'
    ;;
  *)
    echo "Unknown mode: $mode" >&2
    exit 1
    ;;
esac

caches="$(gh api --method GET --paginate "repos/${GH_REPO:?}/actions/caches" -f ref="$ref" -F per_page=100 --jq '.actions_caches[]')"
doomed="$(jq -rs "$filter | .[] | \"\(.id) \(.key)\"" <<< "$caches")"

if [ -z "$doomed" ]; then
  echo "Nothing to delete on $ref."
  exit 0
fi

while read -r id key; do
  if [ "${DRY_RUN:-0}" = "1" ]; then
    echo "Would delete $key"
  elif gh api --method DELETE "repos/$GH_REPO/actions/caches/$id" > /dev/null; then
    echo "Deleted $key"
  else
    # Another run may have removed it already. Leftovers expire on their own.
    echo "::warning::Could not delete $key"
  fi
done <<< "$doomed"
