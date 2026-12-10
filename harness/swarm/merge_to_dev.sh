#!/usr/bin/env bash
# ======================================================================================================================
#  merge_to_dev.sh - lands a lane branch on dev. ALWAYS, even when the lane's gates are red: nothing is lost, and
#                    conflicts between lanes surface the same day instead of at the end. dev is promoted to main only by
#                    promote_dev.sh, and only when dev's CI is green with zero regressions.
#
#  Interpreter: bash (Git Bash on Windows, bash 4+ on Linux).
#  Run (inside the LANE'S OWN WORKTREE, never in the owner's main checkout):
#       bash <repo>/harness/swarm/merge_to_dev.sh <agent> [--gate-note "<one line: gate state, e.g. ci red: pcb_drc 3>"]
#
#  Two ways a project keeps its branches, told apart by whether the repository has a remote called origin:
#
#    with origin     the lane and dev live on the remote, as before: the lane is pushed, origin/dev is merged into it,
#                    and HEAD is pushed to origin/dev as a fast-forward.
#    without origin  a local repository (most new projects, and any project nobody pushes anywhere): the local dev is
#                    merged into the lane, and dev itself is moved here. A push into this same repository cannot do it
#                    when dev is checked out (git refuses to move a checked-out branch under its files), so:
#                      dev checked out somewhere (the owner's main checkout showing dev, the usual case): THAT checkout
#                        is fast-forwarded to the lane (`git -C <checkout> merge --ff-only <lane>`), so its files move
#                        with the branch; git keeps any uncommitted change there and refuses, moving nothing, when one
#                        sits in a file the landing changes;
#                      dev checked out nowhere: a compare-and-swap of the ref (`git update-ref <dev> <new> <old>`), which
#                        fails, moving nothing, when dev moved since it was read.
#
#  Steps:
#    1. refuse to run in the main checkout, on dev or main, or with uncommitted changes (commit first);
#    2. with origin: push the lane branch (never forced);
#    3. take MERGE_LOCK (merge_lock.sh);
#    4. bring dev into the lane: with origin, fetch and merge origin/dev; without, merge the local dev (a conflict
#       stops here: the lane resolves it in its worktree, the lock is released, exit 3);
#       (dev here and below is $HIL_INTEGRATION_BRANCH: dev by default, main for a main-only project)
#    5. move dev to the lane: with origin, push the lane branch again, then push HEAD:dev (a fast-forward, since dev is
#       now an ancestor), and fast-forward a local checkout of dev when one is clean enough to take it (best effort,
#       never fails the landing); without origin, as described above;
#    6. append one line to harness/swarm/dev_merges.log (time, agent, branch, sha, gate note);
#    7. release the lock (also on every failure path).
#  Commits use the machine's configured git identity; no attribution lines are added anywhere.
#
#  A lane may start from main (a fix to a release) or from dev (everything else, the default); it lands on dev either
#  way, and reaches main with the next promotion.
# ======================================================================================================================
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
# The branch lanes land on: dev (promoted to main later), or main for a project whose branch model is main-only.
INTEG="${HIL_INTEGRATION_BRANCH:-dev}"
case "$INTEG" in dev|main) ;; *) echo "merge_to_dev.sh: HIL_INTEGRATION_BRANCH must be dev or main" >&2; exit 2;; esac
agent="${1:-}"; shift || true
note="gate state not given"
while [ $# -gt 0 ]; do
  case "$1" in --gate-note) note="${2:-}"; shift 2;; *) echo "merge_to_dev.sh: unknown argument $1" >&2; exit 2;; esac
done
if [ -z "$agent" ]; then echo "usage: merge_to_dev.sh <agent> [--gate-note <text>]" >&2; exit 2; fi

# ---- 1. where are we
top="$(git rev-parse --show-toplevel 2>/dev/null)" || { echo "merge_to_dev.sh: not inside a git checkout" >&2; exit 2; }
# ---- both folders made absolute by the shell, not by rev-parse's own absolute option (git 2.31): 2.26 is enough here
abs_dir() { (cd "$1" 2>/dev/null && pwd -P); }
common="$(abs_dir "$(git rev-parse --git-common-dir)")"
gitdir="$(abs_dir "$(git rev-parse --git-dir)")"
if [ -z "$common" ] || [ -z "$gitdir" ]; then echo "merge_to_dev.sh: cannot read this checkout's git folders" >&2; exit 2; fi
if [ "$common" = "$gitdir" ]; then echo "merge_to_dev.sh: this is the main checkout; run it in your lane's worktree" >&2; exit 2; fi
branch="$(git branch --show-current)"
case "$branch" in ''|dev|main) echo "merge_to_dev.sh: refusing to run on '${branch:-detached HEAD}'" >&2; exit 2;; esac
if [ -n "$(git status --porcelain --untracked-files=no)" ]; then echo "merge_to_dev.sh: uncommitted changes; commit them first" >&2; exit 2; fi

# ---- the remote decides the way (see the header): origin when the repository has one, the local branches when not
if git remote get-url origin >/dev/null 2>&1; then remote=1; src="origin/$INTEG"; else remote=0; src="$INTEG"; fi

# ---- the worktree of this repository that has refs/heads/<branch> checked out, or nothing (paths may hold spaces)
checkout_of() {
  git worktree list --porcelain 2>/dev/null | awk -v want="branch refs/heads/$1" '
    /^worktree / { wt = substr($0, 10) }
    $0 == want   { print wt; exit }'
}

# ---- fast-forward the checkout at $1 to branch $2, in that checkout's own git context (a variable this shell was
#      handed, GIT_DIR or GIT_WORK_TREE, would point git at the lane instead). GIT_ASK_YESNO=false: Git for Windows
#      asks "try again?" when a file it must replace is held open, and nobody would ever answer; this answers no.
ff_checkout() {
  env -u GIT_DIR -u GIT_WORK_TREE -u GIT_INDEX_FILE GIT_ASK_YESNO=false GIT_TERMINAL_PROMPT=0 \
    git -C "$1" merge --ff-only -q "$2" 2>&1
}

# ---- 2. the lane branch is on the remote before anything else happens (a local project has nowhere to push it)
if [ "$remote" = 1 ]; then
  git push -q origin "HEAD:refs/heads/$branch" || { echo "merge_to_dev.sh: push of $branch failed" >&2; exit 1; }
fi

# ---- 3. the lock (released on every exit path below)
bash "$HERE/merge_lock.sh" take "$agent" "$branch" 30 || exit 1
release() { bash "$HERE/merge_lock.sh" release "$agent" >/dev/null; }
trap release EXIT

# ---- 4. bring dev into the lane (conflicts are resolved by the lane, in its own worktree). Merged by its name, so the
#      commit reads "Merge branch 'dev' into <lane>" (or origin/dev's remote-tracking form), which Atlas's history reads
if [ "$remote" = 1 ]; then
  git fetch -q origin || { echo "merge_to_dev.sh: fetch failed" >&2; exit 1; }
fi
if git rev-parse -q --verify "$src^{commit}" >/dev/null; then
  if ! git merge --no-edit -q "$src"; then
    git merge --abort 2>/dev/null
    echo "merge_to_dev.sh: CONFLICT merging $src into $branch; resolve in this worktree, commit, run again" >&2
    exit 3
  fi
fi
sha_full="$(git rev-parse HEAD)"

# ---- 5. move dev to the lane
if [ "$remote" = 1 ]; then
  # ---- publish: lane branch first, then dev as a fast-forward
  git push -q origin "HEAD:refs/heads/$branch" || { echo "merge_to_dev.sh: push of $branch failed" >&2; exit 1; }
  if ! git push -q origin "HEAD:refs/heads/$INTEG"; then
    echo "merge_to_dev.sh: $INTEG moved during the merge (non fast-forward); run again" >&2
    exit 1
  fi
  # ---- best effort: a checkout of this machine that shows dev takes the landing at once (git refuses, and nothing
  #      moves, when it has commits of its own or a change in a file the landing touches; Nihil's Update says why)
  where="$(checkout_of "$INTEG")"
  if [ -n "$where" ] && [ "$(git rev-parse -q --verify "refs/heads/$INTEG")" != "$sha_full" ]; then
    if ff_checkout "$where" "$branch" >/dev/null; then
      echo "merge_to_dev.sh: the checkout at $where shows $INTEG and was fast-forwarded to it"
    else
      echo "merge_to_dev.sh: the checkout at $where shows $INTEG and was left as it is (not a clean fast-forward); Update it from Nihil"
    fi
  fi
else
  # ---- dev as it is now, under the lock: it must still be inside what the lane merged, or someone moved it meanwhile
  old="$(git rev-parse -q --verify "refs/heads/$INTEG" || true)"
  if [ -n "$old" ] && ! git merge-base --is-ancestor "$old" "$sha_full"; then
    echo "merge_to_dev.sh: $INTEG moved during the merge (non fast-forward); run again" >&2
    exit 1
  fi
  where="$(checkout_of "$INTEG")"
  if [ -n "$where" ]; then
    # ---- dev is checked out: that checkout takes the landing itself, files and all, as a fast-forward to the lane
    #      branch (by its name, so the reflog reads "merge <lane>: Fast-forward", which Atlas attributes to the lane)
    #      A refusal moves nothing and loses nothing (git checks before it touches a file); its own words name the files
    if ! said="$(ff_checkout "$where" "$branch")"; then
      echo "merge_to_dev.sh: nothing moved: $INTEG is checked out at $where, which cannot take the landing as a fast-forward ($(printf '%s' "$said" | tr '\r\n\t' '   ' | tr -s ' ' | cut -c1-300)); commit or undo the change there, then run again" >&2
      exit 1
    fi
    if [ "$(git rev-parse -q --verify "refs/heads/$INTEG")" != "$sha_full" ]; then
      echo "merge_to_dev.sh: $INTEG at $where did not reach $sha_full; run again" >&2
      exit 1
    fi
  else
    # ---- dev is checked out nowhere: compare-and-swap the ref. The expected old value is the one read above (a ref
    #      that does not exist yet is expected as all zeros, the object id's own length, so this also creates dev)
    expect="${old:-$(printf '%s' "$sha_full" | tr '0-9a-f' '0')}"
    if ! git update-ref -m "merge $branch: Fast-forward" "refs/heads/$INTEG" "$sha_full" "$expect"; then
      echo "merge_to_dev.sh: $INTEG moved during the merge (the ref changed under the lock); run again" >&2
      exit 1
    fi
  fi
fi

# ---- 6. the merge log (live coordination, not tracked)
sha="$(git rev-parse --short HEAD)"
printf '%s\t%s\t%s\t%s\t%s\n' "$(date '+%Y-%m-%d %H:%M:%S')" "$agent" "$branch" "$sha" "$note" >> "$HERE/dev_merges.log"
echo "merge_to_dev.sh: $branch landed on $INTEG at $sha ($note)"
