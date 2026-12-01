#!/bin/sh
# FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
# Board "syborg32": Syborg with 32MB of RAM. Not a target: it measures how much of the 215's 64MB minigui leaves
# free (if eshell still boots in 32MB, at least half of the 64MB is free for what comes after minigui).
set -eu
RAM_MB=32 sh "$(dirname "$0")/../syborg64/prepare.sh" "$@"
