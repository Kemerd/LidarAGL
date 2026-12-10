#!/usr/bin/env bash
# ======================================================================================================================
#  promote_dev.sh - the integrator's dev -> main promotion: a fast-forward of main to a dev commit whose CI matrix is
#                   green with zero regressions against the last report taken on main.
#
#  Interpreter: bash (Git Bash on Windows, bash 4+ on Linux) + python 3 (stdlib, for the JSON reports; python3 or python,
#               the first that runs).
#  Run (in the integrator's worktree, checked out at the dev commit that was tested):
#       bash <repo>/harness/swarm/promote_dev.sh <agent> <dev ci_report.json>
#  where the report came from:
#       pwsh -File windows\ci.ps1 -Compare <main ci_report.json> -FailOn regressions
#  run on that same commit.
#
#  Refuses (exit 1) unless ALL of these hold:
#    - the report's git.head is this worktree's HEAD, and HEAD is the tip of origin/dev (nothing untested slips in),
#    - verdict == "green",
#    - compare is present, compare.regressions is empty, and compare.against_head is the current origin/main,
#    - origin/main is an ancestor of HEAD (the push is a fast-forward; main is never rewritten).
#  Then, under MERGE_LOCK, it pushes HEAD:main and records the promotion in harness/swarm/promotions.log.
#
#  A repository with no remote called origin (a local project) has no origin/dev or origin/main: the local dev and main
#  stand in for them in every check above, and main is moved here instead of pushed, the way merge_to_dev.sh moves dev:
#  a checkout that has main checked out is fast-forwarded (`git -C <checkout> merge --ff-only`, so its files move with
#  the branch; git refuses, moving nothing, over an uncommitted change in a file the promotion touches), and main
#  checked out nowhere is moved by a compare-and-swap of the ref (`git update-ref refs/heads/main <new> <old>`).
# ======================================================================================================================
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
agent="${1:-}"; report="${2:-}"
if [ -z "$agent" ] || [ -z "$report" ]; then echo "usage: promote_dev.sh <agent> <dev ci_report.json>" >&2; exit 2; fi
if [ ! -f "$report" ]; then echo "promote_dev.sh: report not found: $report" >&2; exit 2; fi
# ---- a python that runs: python3 first (a new Mac or Linux has no `python`), then python, each tried before it is
#      used. On a new Windows the first `python` on PATH can be the Store's app alias, which prints a line and exits
#      9009 without running anything, and the report would read as empty.
PY=""
for cand in python3 python; do
  p="$(command -v "$cand" 2>/dev/null)" || continue
  if "$p" -I -c "import json, sys" >/dev/null 2>&1; then PY="$p"; break; fi
done
if [ -z "$PY" ]; then echo "promote_dev.sh: no python3 or python that runs (on Windows the one on PATH may be the Store's app alias): install Python 3, or put one first on PATH" >&2; exit 2; fi

# ---- the remote decides the way (see the header): origin's copies of dev and main when the repository has a remote
#      called origin, the local branches themselves when it has none
if git remote get-url origin >/dev/null 2>&1; then
  remote=1; at="origin/"
  git fetch -q origin || { echo "promote_dev.sh: fetch failed" >&2; exit 1; }
else
  remote=0; at=""
fi
head="$(git rev-parse HEAD)"
dev="$(git rev-parse -q --verify "${at}dev^{commit}")" || { echo "promote_dev.sh: no ${at}dev" >&2; exit 1; }
main="$(git rev-parse -q --verify "${at}main^{commit}")" || { echo "promote_dev.sh: no ${at}main" >&2; exit 1; }

# ---- read the report (python, so the JSON is parsed, never grepped)
facts="$("$PY" -I -c '
import json, sys
try:
    r = json.load(open(sys.argv[1], encoding="utf-8-sig"))
except Exception as e:
    print("ERR " + str(e).replace(" ", "_")); sys.exit(0)
c = r.get("compare") or {}
regs = c.get("regressions") or []
print((r.get("git") or {}).get("head", ""), r.get("verdict", ""), "yes" if r.get("compare") else "no", len(regs), c.get("against_head") or "")
' "$report")"
read -r rhead verdict hascmp nreg against <<< "$facts"
case "$rhead" in ERR*) echo "promote_dev.sh: unreadable report: $rhead" >&2; exit 1;; esac

fail=0
[ "$rhead" = "$head" ]   || { echo "REFUSED: the report is for ${rhead:-?}, HEAD is $head"; fail=1; }
[ "$head" = "$dev" ]     || { echo "REFUSED: HEAD $head is not the tip of ${at}dev ($dev)"; fail=1; }
[ "$verdict" = "green" ] || { echo "REFUSED: verdict is '${verdict:-?}', not green"; fail=1; }
[ "$hascmp" = "yes" ]    || { echo "REFUSED: the report has no -Compare against a main report"; fail=1; }
[ "${nreg:-1}" = "0" ]   || { echo "REFUSED: $nreg regression(s) against main"; fail=1; }
[ "$against" = "$main" ] || { echo "REFUSED: compared against ${against:-nothing}, ${at}main is $main"; fail=1; }
git merge-base --is-ancestor "$main" "$head" || { echo "REFUSED: ${at}main is not an ancestor of HEAD (not a fast-forward)"; fail=1; }
[ "$fail" = 0 ] || exit 1

# ---- promote under the merge lock
bash "$HERE/merge_lock.sh" take "$agent" "dev->main" 30 || exit 1
trap 'bash "$HERE/merge_lock.sh" release "$agent" >/dev/null' EXIT
if [ "$remote" = 1 ]; then
  git push -q origin "$head:refs/heads/main" || { echo "promote_dev.sh: push to main failed" >&2; exit 1; }
else
  # ---- the checkout of this repository that has main checked out, if any (paths may hold spaces)
  where="$(git worktree list --porcelain 2>/dev/null | awk '/^worktree / { wt = substr($0, 10) } $0 == "branch refs/heads/main" { print wt; exit }')"
  if [ -n "$where" ]; then
    # ---- that checkout takes the promotion itself, files and all, in its own git context (GIT_ASK_YESNO=false: Git
    #      for Windows' "try again?" over a file held open is answered no instead of waiting for nobody). To the tested
    #      commit itself, never to whatever dev is by now: nothing untested reaches main
    if ! said="$(env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE GIT_ASK_YESNO=false GIT_TERMINAL_PROMPT=0 git -C "$where" merge --ff-only -q "$head" 2>&1)"; then
      echo "promote_dev.sh: nothing moved: main is checked out at $where, which cannot take the promotion as a fast-forward ($(printf '%s' "$said" | tr '\r\n\t' '   ' | tr -s ' ' | cut -c1-300)); commit or undo the change there, then run again" >&2
      exit 1
    fi
    if [ "$(git rev-parse -q --verify refs/heads/main)" != "$head" ]; then
      echo "promote_dev.sh: main at $where did not reach the tested commit $head; check it, then run again" >&2
      exit 1
    fi
  else
    # ---- main checked out nowhere: a compare-and-swap of the ref against the main the checks above read
    git update-ref -m "merge dev: Fast-forward" refs/heads/main "$head" "$main" || { echo "promote_dev.sh: main moved since it was read; run again" >&2; exit 1; }
  fi
fi
printf '%s\t%s\t%s -> %s\t%s\n' "$(date '+%Y-%m-%d %H:%M:%S')" "$agent" "${main:0:10}" "${head:0:10}" "$report" >> "$HERE/promotions.log"
echo "promote_dev.sh: main fast-forwarded ${main:0:10} -> ${head:0:10}"
