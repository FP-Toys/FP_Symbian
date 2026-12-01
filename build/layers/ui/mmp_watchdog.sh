#!/usr/bin/env bash
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# mmp_watchdog.sh -- the components step (emitter/build_mmp.py) with a watchdog, run by scripts/build-steps.sh in place
# of build_mmp.py itself (apply.sh makes the change).
#
# Why: on the Mac the build runs x86-64 under Rosetta, and build_mmp.py (a thread pool of compiler subprocesses) can
# hang for good: 0% CPU and no output, twice so far (2026-11-29: 33 minutes, the components step of a cold build).
# Here build_mmp.py runs unbuffered (python3 -u), so its log grows with every component; if the log does not grow for
# 10 minutes it is killed with its compilers and run again with the same components. Its object cache keeps every
# translation unit that finished, so a new run redoes little. Four tries at most.
#
# usage (build-steps.sh, stdout is the step's log file): bash toolchain/shims_ui/mmp_watchdog.sh <component>...
set -u
LOG=$(readlink "/proc/$$/fd/1")
IDLE_LIMIT=${MMP_IDLE_LIMIT:-600}
for try in 1 2 3 4; do
	python3 -u emitter/build_mmp.py "$@" &
	pid=$!
	last=-1; idle=0; hung=0
	while kill -0 "$pid" 2>/dev/null; do
		sleep 30
		size=$(stat -c %s "$LOG" 2>/dev/null || echo 0)
		if [ "$size" = "$last" ]; then idle=$((idle + 30)); else idle=0; last=$size; fi
		if [ "$idle" -ge "$IDLE_LIMIT" ]; then
			pkill -9 -P "$pid" 2>/dev/null; kill -9 "$pid" 2>/dev/null; wait "$pid" 2>/dev/null
			hung=1
			break
		fi
	done
	if [ "$hung" = 1 ]; then
		echo "=== mmp_watchdog: no output for $((IDLE_LIMIT / 60)) min, killed (try $try); running it again"
		continue
	fi
	wait "$pid"
	exit $?
done
echo "=== mmp_watchdog: hung 4 times, giving up"
exit 1
