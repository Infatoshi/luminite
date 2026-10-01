#!/bin/bash
# run.sh NAME [train.py args]: detached training run logging to runs/NAME/stdout.log
cd "$(dirname "$0")"; name=$1; shift; mkdir -p runs/$name
setsid nohup uv run -q --no-project --with numpy --with torch --index https://download.pytorch.org/whl/cu130 --index-strategy unsafe-best-match python train.py --run runs/$name "$@" > runs/$name/stdout.log 2>&1 < /dev/null &
echo "started $name pid $!"
