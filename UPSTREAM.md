# Review guide for ScreenshotWUPS maintainers

Based on [wiiu-env/ScreenshotWUPS d6b2fc8](https://github.com/wiiu-env/ScreenshotWUPS/commit/d6b2fc846ba09dae10611495122fa5e99adf3970). See [issue 28](https://github.com/wiiu-env/ScreenshotWUPS/issues/28).

## Review the capture path first

1. Start with src/runtime_options.h and src/utils/utils.cpp. The six regional IDs select deferred readback. The Cave remains blocked if title identification disagrees. Other games retain the usual copy path.
2. Follow a request through src/function_patcher.cpp, src/screenshot_utils.cpp and src/nano_async.h. Each screen owns one pending destination. Swaps poll a later GX2 submission and its retirement for up to 500 ms or 32 checks. This is a heuristic. The worker checks for unwritten pixels and drops suspect copies. A timed-out allocation stays quarantined until retirement, potentially for the rest of the title. The Cave also expires requests for a missing display.
3. Inspect src/thread.cpp, src/upload_order.h and src/discord.cpp together. A paired request orders TV before GamePad, even if the GamePad buffer arrives first. The background uploader can send a RAM JPEG before the PNG finishes. Check SD and upload results independently. Busy presses in the two affected titles are rejected while work remains.
4. The Nano-only observer in src/nano_socket_hooks.cpp forwards the original calls. A completed socket_lib_finish lets the uploader check local socket creation. Recovery requires EBUSY, native error 43 and the same cleanup token. The code does not force an AC connection. The purpose is screenshot delivery. Nintendo rankings and FTPiiU availability are independent.
5. Sharing is optional. Review src/endpoint.cpp, src/direct.cpp and src/tls_build.h separately from vendor/mbedtls. Consider trust root updates, library maintenance, private seed provisioning, and consent to send images to a forwarding service. No real configuration, seed or hardware logs belong in this repository.

## Real Wii U testing by homebrewGT

| Build and scenario | Observation |
| --- | --- |
| Nano Assault Neo 28AH, cold boot | 40 images saved and 40 HTTP successes |
| The Cave, Cave02 | 12 images saved and accepted. homebrewGT confirmed Discord delivery |
| Combined RC5, Nano → The Cave → Nano, one boot | Six pairs, 12 SD saves, 12 HTTP 200 responses and zero outstanding jobs at each exit. Recovery ran in Nano only |

homebrewGT also tested repeated presses, level transitions, Game Over, local saves, actual Discord posts and operation after reboot. Earlier regression testing included Mario Kart 8, Super Smash Bros. for Wii U, Axiom Verge and Xenoblade Chronicles X. The Cave stuttered during the 70-second baseline before any capture. A hitch in a demanding area of XCX was inconclusive.

An earlier Nano development build (28AF) hung near Game Over while FTPiiU was also being accessed. Later runs completed, but the cause was never isolated. Rapid capture attempts also caused hitches during development. These observations cover US games on development builds. The final packaging and logging cleanup have not had a separate console run.

## Automated checks

Run `sh tests/build-host.sh` on Linux with GCC, Make, Python 3, OpenSSL and libpng development headers. The pipeline harness uses simulated GX2, filesystem and network calls for all six IDs. It cannot measure console frame timing or prove GPU completion. Keep the host build separate from devkitPPC or clean the library before cross-compiling.
