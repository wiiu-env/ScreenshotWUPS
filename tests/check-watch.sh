#!/bin/sh
set -eu
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
g++ -std=c++20 -Wall -Wextra -Wformat=2 -Werror -O1 -Isrc -no-pie -fsanitize=address,undefined tests/nano_watch.cpp -o "$work/watch"
(cd "$work" && ASAN_OPTIONS=detect_leaks=0 ./watch)
g++ -std=c++20 -pthread -Wall -Wextra -Wformat=2 -Werror -O1 -Isrc -no-pie -fsanitize=address,undefined tests/socket_lifecycle.cpp -o "$work/lifecycle"
(cd "$work" && ASAN_OPTIONS=detect_leaks=0 ./lifecycle)
