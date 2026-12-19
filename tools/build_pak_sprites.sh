#!/bin/bash
# Backwards-compatible entry point for the single macOS build.
exec "$(dirname "$0")/build.sh" "$@"
