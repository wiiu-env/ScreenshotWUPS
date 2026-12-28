# Screenshot Plugin for Wii U Aroma

**Upgrading an existing installation?** Keep your SD setup. See [UPDATE.md](UPDATE.md).

Choose a ScreenUploader destination ID for forwarding or a Discord webhook URL for direct posting. Both modes run on Wii U without a laptop after setup.

## Use your existing Switch destination

1. Find the value after **default =** under **[destinations]** in your Switch file **sd:/config/sys-screenuploader/config.ini**. Use the 36-character destination ID alone. Check that it points at the intended Discord channel. For a community, preferably create a separate destination on [ScreenUploader](https://screenuploader.bakatrouble.me/) for the same channel.
2. On a Wii U already configured, keep its private **seed.bin**. In **sd:/wiiu/screenshot-discord/config.ini**, replace the value after **default =** with the ID. Fresh installations can enter the ID in Configure-SD.cmd. Do not send the seed, Discord webhook or your personal config to members.
3. Install the new build, restart the game and enable **Auto-upload screenshots** in Aroma. Choose JPEG or PNG up to 1920×1080. BMP only works with direct Discord. A successful ScreenUploader notification means the third-party server accepted the image. Check the actual channel to confirm forwarding.
4. Give members the compiled plugin and the setup files (Configure-SD.cmd, Configure-SD.ps1 and the sd folder with the blank template). Give the community ID separately to trusted members. Each console needs its own seed. Publish neither a configured SD folder nor the ID in a public release.

Everyone with a shared ID can submit images through that destination. A shared ID does not identify individual members or support revoking just one member. Check with the service operator before a large rollout. The service receives and stores images for processing, converts stills to JPEG and queues forwarding. Captions label TV or GamePad. No private Discord webhook is required on the members' consoles in forwarding mode.

## Build on Windows

For an existing devkitPro installation, extract the source package to a fresh directory and run Build-Native.cmd. See [NATIVE-WINDOWS.md](NATIVE-WINDOWS.md) for initial setup.

With Docker Desktop running Linux containers, open PowerShell in this folder and run `.\Build.cmd`. The build uses the upstream devkitPPC container and writes **screenshot.wps** beside the script. Switch toolchains alone cannot build Wii U plugins.


## Set up once

1. For forwarding, use the destination ID above. For direct mode only, create a Discord text channel webhook under Server Settings → Integrations → Webhooks and copy the URL.
2. With Wii U powered off, mount the Aroma SD on Windows. Run **Configure-SD.cmd**, enter the drive letter, then paste the destination ID or webhook at the hidden prompt. This writes only **sd:/wiiu/screenshot-discord/config.ini** and **seed.bin**. The helper will not overwrite an existing setup. Keep both files private. The URL is stored in plain text and grants posting access. Revoke it in Discord if exposed.
3. Back up the original screenshot.wps outside the plugins folder. Put the compiled **screenshot.wps** at **sd:/wiiu/environments/aroma/plugins/screenshot.wps**. Keep only one copy of the screenshot plugin loaded. The original Aroma dependencies in README.md still apply.
4. Boot with working Wi-Fi and a correct console date and time. Open **L + D-pad Down + Minus → Screenshot Plugin**. Choose **TV only** for a first test and turn on **Auto-upload screenshots**. The default is off. Take a screenshot with **TV button + D-pad Left** or your configured shortcut.
5. Check both notifications and your channel. Green confirms acceptance. Blue tracks the local save. These can finish in either order. TV + GamePad sends two attachments as separate posts. Everything visible on each selected screen can be shared. Turn the toggle off before capturing private material. A transfer already in progress can finish.

## Manual setup if scripts are unavailable

Create the screenshot-discord directory under wiiu. Copy **sd/wiiu/screenshot-discord/config.example.ini** there as **config.ini** and replace the placeholder after **default =** with the ScreenUploader ID or complete standard HTTPS webhook URL. Save as UTF-8. Use an ordinary text channel without thread or query parameters. Restart the game after editing the file.

The plugin also needs a private, writable 64-byte **seed.bin** for Mbed TLS. The Windows helper creates it automatically. For manual setup open PowerShell in the **new SD configuration directory** and run the following once. Never use an example, copied or zero-filled seed.

```powershell
if (Test-Path .\seed.bin) { throw 'Seed already exists' }
$bytes = New-Object byte[] 64
$rng = [Security.Cryptography.RandomNumberGenerator]::Create()
try { $rng.GetBytes($bytes) } finally { $rng.Dispose() }
[IO.File]::WriteAllBytes((Join-Path (Get-Location).Path 'seed.bin'), $bytes)
```

Seed state advances on SD before each connection. Generate a fresh seed after restoring an SD backup or moving to a different console. Never send the seed or webhook with a bug report.

## Troubleshooting

In Aroma, **Performance logging** controls debug-v04.log. The default **Use config.ini** follows keep_logs. **On** and **Off** override that setting. See [UPDATE.md](UPDATE.md) for diagnostics. Leave **upload_screenshots = true** to enable the uploader in addition to the Aroma toggle. The Switch service's movie, caption and per-title settings are not implemented.

| Result | Meaning |
| --- | --- |
| 200–299 | The selected server accepted the request |
| 401 / 403 / 404 | Check the destination ID or webhook and channel permissions |
| 413 / 429 | File too large or rate limited. Try lower JPEG quality or pause captures |
| -1 / -2 | File or size error / missing, invalid or unwritable seed |
| -3 / -4 / -5 | Root certificate loading / DNS / TCP connection error |
| -6 | TLS handshake or certificate error. Check the clock and trust roots |
| -7 / -8 / -9 | Transfer / response / configuration or cancellation |
| No upload | Check menu toggle, SD paths, config and network, then restart the game |

Only new JPEG, PNG and BMP files up to 10 MiB are eligible. One background worker streams files in 8 KiB chunks. Four additional paths can wait. No automatic retries, redirects or backfill. Local saves and uploads can succeed or fail independently. Set early_upload = false under [server] to require a successful save first. Set jpeg_uploads = false to send original PNGs. Exiting cancels pending work. The system DNS lookup may delay shutdown until it returns.

## Development and verification

- Based on [Maschell's ScreenshotWUPS v0.1.6](https://github.com/wiiu-env/ScreenshotWUPS/tree/d6b2fc846ba09dae10611495122fa5e99adf3970). GPL-3.0, see LICENSE. The INI layout was inspired by [sys-screenuploader](https://github.com/bakatrouble/sys-screenuploader). The webhook uses Discord's [Execute Webhook](https://docs.discord.com/developers/resources/webhook#execute-webhook) API with wait=true.
- The client selects screenuploader.bakatrouble.me for destination IDs and discord.com for webhooks. Both require verified TLS. The forwarding client uses the [published upload protocol](https://github.com/bakatrouble/sys-screenuploader-web/blob/master/app/views.py), a synthetic filename with UTC upload time, and raw image bytes. It sends no real title ID or SD path.
- Bundled [Mbed TLS 3.6.8](https://github.com/Mbed-TLS/mbedtls/releases/tag/mbedtls-3.6.8) includes library, headers, third-party sources and LICENSE. Its library Makefile uses already generated sources and skips the upstream test seed. Configuration is in src/tls_settings.h. The Mozilla root subset in src/roots.h may need updating if Discord changes its certificate chain.
- On Linux with GCC, OpenSSL, GNU Make, libpng development headers and Python 3, run **sh tests/build-host.sh** in a separate clean checkout. This compiles Mbed TLS and the client and uses only synthetic images, temporary certificates and a loopback HTTPS server. Run **make -C vendor/mbedtls/library clean** before switching architectures.
- Host checks do not validate the PowerPC binary, Aroma lifecycle, console networking, current Discord certificate chain or live delivery. Restore your backed-up plugin to uninstall.

See [UPDATE.md](UPDATE.md) for the SD warmup menu and performance logging. The warmup defaults to 30 seconds when sharing is configured and enabled.
