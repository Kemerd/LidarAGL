#!/usr/bin/env bash
# ======================================================================================================================
#  merge_lock.sh - serialises merges into the shared branches (dev, and the dev -> main promotion).
#
#  Interpreter: bash (Git Bash on Windows, bash 4+ on Linux).
#  Run: bash harness/swarm/merge_lock.sh take <agent> <branch> [wait_min=30]
#       bash harness/swarm/merge_lock.sh release <agent>
#       bash harness/swarm/merge_lock.sh status
#
#  The lock is the directory harness/swarm/MERGE_LOCK (mkdir is atomic). owner.txt inside records the agent id, the
#  branch being merged, the time and the pid of the shell that took it. Only the agent named in owner.txt may release
#  it. A lock whose pid is dead AND that is older than 60 minutes is stale: it is archived to
#  harness/swarm/archive/merge_lock_<time>/ (never just deleted) and taken over.
#  take exits 0 when the lock is held, 1 after wait_min minutes without it, 2 on bad arguments.
#
#  A take whose caller is gone gives up (exit 1) instead of taking the lock: it checks, before every attempt, that the
#  shell that asked for the lock ($PPID) still runs. A landing stopped from outside (the merge_to_dev.sh shell killed
#  while this script waits; on Windows a tree kill did not reach this process across Git Bash's fork + exec) used to
#  leave this loop polling on its own, and it took the lock the moment the holder let go, with nobody left to release
#  it: everyone else then waited the full 60 minutes. Skipped when the caller is not known ($PPID 1: started straight
#  from a non-bash parent, e.g. `bash -c "bash merge_lock.sh take ..."`, which execs into this script).
#
#  Why "owner pid dead" alone is NOT stale (the 60-minute age stays): a terminal agent may take the lock by hand from
#  a shell that ends at once (each command of an agent's terminal is its own shell; `bash -c` execs, so the recorded
#  pid is often the caller's 1 or a shell already gone) and hold it legitimately across later commands. A dead pid
#  says nothing about such a holder, so a shorter rule would archive live locks and let two merges run at once.
#  Release stays owner-only.
# ======================================================================================================================
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
LOCK="$HERE/MERGE_LOCK"
STALE_MIN=60

pid_alive() {
  local pid="$1"
  [ -z "$pid" ] && return 0
  if command -v tasklist.exe >/dev/null 2>&1; then
    tasklist.exe //FI "PID eq $pid" 2>/dev/null | grep -q " $pid " && return 0
  fi
  kill -0 "$pid" 2>/dev/null
}
# True when the shell that asked for the lock has exited ($PPID is fixed at start; 1 or less means not known).
caller_gone() {
  [ "${PPID:-0}" -gt 1 ] 2>/dev/null || return 1
  kill -0 "$PPID" 2>/dev/null && return 1
  # kill -0 also fails on a live parent owned by another user (EPERM): /proc still lists that one
  [ -d "/proc/$PPID" ] && return 1
  return 0
}
field() { grep -o "^$1=.*" "$LOCK/owner.txt" 2>/dev/null | head -1 | cut -d= -f2-; }

case "${1:-}" in
take)
  agent="${2:-}"; branch="${3:-}"; wait_min="${4:-30}"
  if [ -z "$agent" ] || [ -z "$branch" ]; then echo "usage: merge_lock.sh take <agent> <branch> [wait_min]" >&2; exit 2; fi
  case "$wait_min" in *[!0-9]*) echo "merge_lock.sh: wait_min must be a number" >&2; exit 2;; esac
  # the pid that owns the lock: the caller's shell (Windows pid when Git Bash can map it)
  opid="$PPID"; w="$(cat "/proc/$opid/winpid" 2>/dev/null || true)"; [ -n "$w" ] && opid="$w"
  deadline=$(( $(date +%s) + wait_min * 60 ))
  while true; do
    # ---- nobody would release a lock taken for a caller that is gone (a landing stopped while it waited)
    if caller_gone; then
      echo "merge_lock.sh: the caller (pid $PPID) is gone; not taking the lock for $agent" >&2
      exit 1
    fi
    if mkdir "$LOCK" 2>/dev/null; then
      printf 'agent=%s\nbranch=%s\ntaken=%s\npid=%s\n' "$agent" "$branch" "$(date '+%Y-%m-%d %H:%M:%S')" "$opid" > "$LOCK/owner.txt"
      echo "merge_lock.sh: MERGE_LOCK held by $agent for $branch"
      exit 0
    fi
    # ---- stale: owner pid dead and the lock older than STALE_MIN
    #      (the lock's age: GNU stat first, as before; the stat of macOS and the BSDs does not know -c and spells it
    #      -f %m. Without the second form the age there was always 0 and a stale lock was never archived: every later
    #      landing waited its whole wait_min behind an owner that no longer existed)
    age_min=$(( ( $(date +%s) - $(stat -c %Y "$LOCK" 2>/dev/null || stat -f %m "$LOCK" 2>/dev/null || date +%s) ) / 60 ))
    if [ "$age_min" -ge "$STALE_MIN" ] && ! pid_alive "$(field pid)"; then
      mkdir -p "$HERE/archive"
      mv "$LOCK" "$HERE/archive/merge_lock_$(date '+%Y%m%d_%H%M%S')" 2>/dev/null && echo "merge_lock.sh: archived a stale lock ($age_min min, owner gone)"
      continue
    fi
    if [ "$(date +%s)" -ge "$deadline" ]; then
      echo "merge_lock.sh: still held by $(field agent) for $(field branch) since $(field taken); gave up after $wait_min min" >&2
      exit 1
    fi
    sleep 15
  done
  ;;
release)
  agent="${2:-}"
  if [ -z "$agent" ]; then echo "usage: merge_lock.sh release <agent>" >&2; exit 2; fi
  if [ ! -d "$LOCK" ]; then echo "merge_lock.sh: not held"; exit 0; fi
  if [ "$(field agent)" != "$agent" ]; then echo "merge_lock.sh: held by $(field agent), not $agent: refusing" >&2; exit 1; fi
  rm -f "$LOCK/owner.txt" && rmdir "$LOCK" && echo "merge_lock.sh: released by $agent"
  ;;
status)
  if [ -d "$LOCK" ]; then echo "held: $(tr '\n' ' ' < "$LOCK/owner.txt" 2>/dev/null)"; else echo "free"; fi
  ;;
*)
  echo "usage: merge_lock.sh take <agent> <branch> [wait_min] | release <agent> | status" >&2; exit 2
  ;;
esac
