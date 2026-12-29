#!/bin/sh
# Starts EOS Lite Manager. The first start downloads what it needs.
cd "$(dirname "$0")" || exit 1
for python in python3 python; do
    if command -v "$python" >/dev/null 2>&1; then
        "$python" eos_lite_manager.py "$@" && exit 0
        printf '\nPress Enter to close. '
        read -r _
        exit 1
    fi
done
echo "Python is not installed. Get version 3.9 or later from https://www.python.org/downloads/"
exit 1
