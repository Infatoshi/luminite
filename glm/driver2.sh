#!/usr/bin/env bash
# driver.sh LANE: run a GLM Claude Code lane on Anvil in a loop. Each round
# gives the agent RULES.md + its TASK.md + PROGRESS.md and asks for the next
# step; the agent appends to PROGRESS.md and commits on its branch. Stops on
# a DONE line in PROGRESS.md, a STOP file, or 40 rounds.
set -u
L=$1
G=$HOME/luminite-anvil/glm
W=$HOME/dev/luminite-lanes/glm-$L
cd "$W" || exit 1
for round in $(seq 1 40); do
	[ -f "$G/$L/STOP" ] && { echo "stop file"; break; }
	grep -qx 'LANE-DONE' "$G/$L/PROGRESS.md" 2>/dev/null && { echo "done"; break; }
	echo "=== round $round $(date '+%F %T')" >> "$G/$L/rounds.log"
	prompt="$(cat "$G/RULES.md")

# Your task
$(cat "$G/$L/TASK.md")

# Progress so far (from $G/$L/PROGRESS.md)
$(tail -c 12000 "$G/$L/PROGRESS.md" 2>/dev/null)

Do the next concrete step now. Work for up to about 40 minutes, then stop at a clean point: commit on your branch, append a dated entry to $G/$L/PROGRESS.md saying what you did, the evidence (commands and results), and the next step. If the whole task is finished, append a line containing exactly LANE-DONE."
	env -u ANTHROPIC_BASE_URL -u CLAUDE_CODE_OAUTH_TOKEN -u SWEEP_CLAUDE_OAUTH_TOKEN \
		CLAUDE_CONFIG_DIR=$HOME/luminite-anvil/glm-claude CLAUDE_CODE_MAX_CONTEXT_TOKENS=200000 \
		timeout 3000 claude -p --dangerously-skip-permissions "$prompt" < /dev/null >> "$G/$L/rounds.log" 2>&1
	echo "=== round $round exit $? $(date '+%F %T')" >> "$G/$L/rounds.log"
	sleep 5
done
