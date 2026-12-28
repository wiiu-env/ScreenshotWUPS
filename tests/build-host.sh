#!/bin/sh
set -eu
mkdir -p build
make -s -C vendor/mbedtls/library clean
make -s -j4 -C vendor/mbedtls/library static CFLAGS="-Os -I$PWD/src -include $PWD/src/tls_build.h"
g++ -std=c++20 -O2 -Wall -Wextra -Werror -Isrc -Ivendor/mbedtls/include -include src/tls_build.h -DLOCAL_TLS_TEST tests/client.cpp src/direct.cpp src/endpoint.cpp -Lvendor/mbedtls/library -lmbedtls -lmbedx509 -lmbedcrypto -o build/client
python3 tests/test_direct.py
g++ -std=c++20 -Wall -Wextra -Werror -Isrc tests/upload_order.cpp -o build/order-test
build/order-test
g++ -std=c++20 -Wall -Wextra -Werror -Isrc tests/tv_input.cpp -o build/tv-test
build/tv-test
g++ -std=c++20 -Wall -Wextra -Werror -Isrc tests/frame_trace.cpp -o build/frame-test
build/frame-test
g++ -std=c++20 -O2 -Wall -Wextra -Werror -Isrc ${PNG_CFLAGS:-} tests/stream_png.cpp ${PNG_LIBS:--lpng} -o build/png-test
build/png-test
python3 tests/pipeline.py
g++ -std=c++20 -Wall -Wextra -Werror -Isrc tests/runtime_options.cpp -o build/options-test
build/options-test
g++ -std=c++20 -Wall -Wextra -Werror -Isrc tests/sd_save.cpp -o build/sd-test
build/sd-test
g++ -std=c++20 -Wall -Wextra -Werror -Isrc tests/warmup.cpp src/endpoint.cpp -o build/warmup-test
build/warmup-test
g++ -std=c++20 -pthread -Wall -Wextra -Werror -Isrc tests/worker_gate.cpp -o build/gate-test
build/gate-test
sh tests/check-watch.sh
sh tests/check-dns.sh
