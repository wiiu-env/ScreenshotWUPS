#!/bin/sh
set -eu
g++ -std=c++20 -Wall -Wextra -Werror -Isrc -Ivendor/mbedtls/include -include src/tls_build.h \
    tests/nano_dns.cpp src/direct.cpp -Lvendor/mbedtls/library -lmbedtls -lmbedx509 -lmbedcrypto \
    -Wl,--wrap=getaddrinfo,--wrap=freeaddrinfo,--wrap=socket -o build/nano-dns
build/nano-dns
