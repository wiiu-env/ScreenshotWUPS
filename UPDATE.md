# Screenshot Plugin upgrade and checks

Back up the existing plugin outside the plugins directory with the console off. Replace only `sd:/wiiu/environments/aroma/plugins/screenshot.wps`. Keep your own config.ini and seed.bin. Skip Configure-SD on upgrades. To roll back, restore the previous plugin.

## Settings

Open **L + D-pad Down + Minus → Screenshot Plugin**. Existing screenshot and community settings carry over. Check the upload destination before testing. Sharing requires both a valid private configuration and the Aroma switch.

* **SD warmup** has Use config.ini, On and Off. If sd_warmup is missing, the plugin enables the delayed 4 KiB temporary write for configured uploads in eligible games. An explicit false is respected in file mode. Off cancels a pending warmup immediately.
* **Warmup delay** has Use config.ini, 15, 30, 45, 60 and 90 seconds. File mode accepts sd_warmup_delay from 10 through 300 seconds and otherwise uses 30. Restart the game after changes. No warmup runs on the Wii U Menu.
* **Performance logging** follows keep_logs by default. On and Off override it. Fresh installs leave logging off. Turning it off retains previous logs.
* Logs include game name, title ID and captured width and height. The request_ms field is a monotonic millisecond timestamp within the console boot. Treat logs as private gameplay history. The added fields stay local.

## Compatibility checks on console

1. Keep today's existing folder. Set logging On and select a 30-second warmup. Start Axiom Verge from a full shutdown, play for a minute, then capture three pairs. Confirm a single warmup row, the correct game and actual dimensions on both screens.
2. Switch games and try a new dated directory. Check TV-first posts, PNG files and the ability to hold gameplay buttons during capture. Compare frame timing while driving in Mario Kart 8. Check a high-resolution title separately.
3. Take a screenshot before the configured delay on a new launch. It should cancel the pending warmup. A write already running may delay a capture or exit until it finishes.
4. Turn warmup and logging Off and restart. Verify no new log entries and successful uploads. Disable uploads and confirm local-only saving. Test exiting and reopening a game while work is queued.
5. Check that existing preferences survive a reboot. Return only the relevant diagnostic rows with private details removed.

Nano Assault Neo and The Cave skip warmup. With logging enabled, exit normally before retrieving sd:/wiiu/nano071.log or sd:/wiiu/cave071.log using Get-Nano-Log.cmd or Get-Cave-Log.cmd from the source tree. See [hardware results](UPSTREAM.md).

## What the worker does

The warmup runs once per eligible game launch with the plugin and configured uploads enabled. It skips system titles and requires a title type of 00050000 or 00050002. An early capture, disabling the plugin or sharing, or an exit request cancels a pending test. The render hook only checks a timer and sends a nonblocking queue message. The same SD worker handles the trial and saves. No extra thread is started. A third SD queue slot holds the trial message alongside both capture messages.

The worker exclusively creates a temporary warmup-XXXXXXXX.tmp file in wiiu/screenshot-discord, writes 4096 zero bytes, flushes, closes and removes that file. It never posts this file. Avoid removing power while the SD card is active. Interrupted writes or removal failures can leave a temporary file. If a write has started it must complete, so a simultaneous screenshot or game exit can wait for the SD worker.

With logging enabled, look for event=sd_warmup and build=071 in debug-v04.log. The row is appended after cleanup. ok=1 means the 4096-byte operation and cleanup succeeded. Check error and cleanup_errno on failure. Compare open_ms, write_ms, flush_ms, close_ms and unlink_ms. The measured total excludes appending the log itself. start_ms is relative to the first observed swap. The baseline uses the prior two seconds. swaps, peak_ms and over25 describe submission intervals observed during the probe. last_swap_age_ms helps flag gaps still in progress. A short test may have zero samples. A missing row can mean cancellation, disabled logging, an ineligible title or a logging error.

## Reading first-save timings

Look for build=071. Compare sd_done_ms on both screens separately from total_ms. Compare the first TV line with the later TV lines.

* open_first_ms and open_retry_ms split the initial file open from the retry after directory creation. A missing path can produce a nonzero open_errno even on a successful save. Confirm sd_ok=1.
* dir_ms includes all directory work. day_mkdir_ms is the first dated folder attempt. title_mkdir_ms, screenshots_mkdir_ms and wiiu_mkdir_ms only appear when needed. Each level has an errno, an optional parent_stat_ms for ambiguous errors and optional retry_ms and retry_errno after a missing parent is created.
* seed_start_ms measures the offset from capture. seed_open_ms, seed_read_ms, seed_prepare_ms, seed_seek_ms, seed_write_ms, seed_flush_ms and seed_close_ms split the network worker's seed access. No seed bytes are logged. Reused connections skip this work.
* These are elapsed times including time waiting to run. Overlapping waits cannot be added together or used alone to prove the cause of a stall.

## Existing upload behavior

With sharing and PNG enabled, the filesystem worker prepares an in-memory quality-80 JPEG and queues it before opening the PNG. When its matching screen is already available, the worker tries to prepare both before writing either screenshot. It releases each mapped capture after conversion. If a second image allocation fails, it retries sequentially after releasing the first image. The uploader still sends TV first for a matched pair.

A green notice means the service accepted that image. The SD save has its own notification. A picture can be posted even if its local save subsequently fails. Wait for both before exiting. If you need a successful local save before sending, add early_upload = false under the existing [server] section in config.ini and restart the game. This switches back to save-first operation. To revert the entire plugin, restore the previous screenshot.wps.

PNG writes remain at 64 KiB maximum. If the RAM JPEG fails or exceeds 1 MiB the uploader falls back to the successfully saved PNG. Setting jpeg_uploads = false also preserves the file-based route. A rejected early queue submission gets one retry after a successful save. A request sent to the server is never automatically retried. Secure connection setup still accesses seed.bin on the SD card. Slow SD access can delay networking.

## Interpreting build=071

* early=1 indicates the RAM image was queued before the PNG save. sd_ok reports local save success independently from HTTP status. Log rows can be delayed until both results are available. Match rows by pair and screen.
* upload_start_ms, body_start_ms, sd_start_ms and sd_done_ms are offsets from the button press. total_ms ends at the network result. both_done_ms ends at the later result.
* overlap_ms measures how long the network job and the local file operation overlapped for that screen, including connection setup. body_overlap_ms counts only the image write loop overlapping that save. A zero can also mean the upload already finished before saving began. accepted_before_save=1 identifies successful acceptance before PNG close.
* seed_ms helps identify contention during connection setup. Frame intervals are measured through both operations. Logging happens on the upload worker and may finish in a different order from HTTP responses.

The project keeps full-resolution RGB PNGs using lossless level 1 compression and a fixed Sub filter. File sizes can increase. The filesystem worker uses priority 31 for PNG and briefly sleeps between row groups when a time slice expires. It sends PNG output in blocks of up to 64 KiB. JPEG uploads at quality 80 still use RAM with original PNG fallback. No JPEG copy is written in PNG mode.

## Reading the log

* base_n, base_peak_ms and base_over25 summarize the two seconds before each press. Compare over25 / swaps with base_over25 / base_n. Use the GamePad row for the full pair, since the two screens share much of the same measurement window. A zero sample count is inconclusive.
* peak_ms and peak_at_ms are the largest interval between GX2SwapScanBuffers submissions and its end relative to the press. This measures submission gaps, not physical display frames. The ring retains 2048 submissions. The GamePad row is sampled after both operations have completed, at least 350 ms after successful acceptance in a normal paired run.
* dir_ms, open_ms, buffer_ms, flush_ms and close_ms separate setup and finalization. png_start_ms and png_end_ms bracket streaming relative to capture. png_bytes is the saved image size. bytes is the upload size.
* write_count, write_ms, max_write_ms and max_write_at_ms describe calls to fwrite and the start of the slowest call relative to capture. These timings include operating system waits. They cannot measure physical flash operations directly.
* png_work_ms estimates elapsed streaming work after subtracting measured writes, flush and deliberate rests. It includes scheduling delays. rests and rest_ms cover PNG pacing. Pixel conversion pacing is included in pixels_ms.
* io_n, io_peak_ms and io_over25 describe submission intervals within PNG streaming that overlap a measured write. other_n, other_peak_ms and other_over25 cover the remaining intervals fully inside streaming before flush. Intervals use millisecond precision. For more than 100 writes the overlap comparison is skipped. Correlation alone cannot identify the cause.
* A failed capture or skipped upload may have no log row. Report red notifications separately.

* block_bytes is the maximum PNG chunk size. slow_write_index is the one-based position of the slowest call. w1_ms through w8_ms give the duration of the first eight calls. Ignore entries beyond write_count. A measured zero can mean less than 1 ms.
* convert_start_ms is relative to the press. convert_ms covers only the pixel conversion loop, including its pacing sleeps. convert_n, convert_peak_ms, convert_peak_at_ms and convert_over25 count intervals fully inside that loop. The peak timestamp is relative to the press. A zero count means insufficient samples.

## Host checks

Run sh tests/build-host.sh with a C++20 compiler, Python 3, OpenSSL and libpng development headers on Linux. The PNG tests intentionally trigger write failures using /dev/full. The expected error messages verify that the writer rejects failed saves.
