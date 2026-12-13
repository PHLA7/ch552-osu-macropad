#!/usr/bin/env bash
# Double-click launcher for macOS: runs flash.sh in Terminal.
cd "$(dirname "$0")" && ./flash.sh "$@"
echo
read -r -p "Press Enter to close this window."
