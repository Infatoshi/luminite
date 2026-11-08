#!/bin/bash
for p in $(pgrep -f "claude -p"); do
  c=$(readlink /proc/$p/cwd 2>/dev/null)
  case "$c" in *glm-dust*) echo "kill $p $c"; kill $p;; esac
done
