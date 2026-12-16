#!/bin/sh

DIR="./"

for script in "$DIR"/*.sh; do
    # if no scripts available
    [ -e "$script" ] || continue

    # avoid script to call itself
    [ "$(realpath "$script")" = "$(realpath "$0")" ] && continue

    echo "Executing: $script"
    sh "$script"
done