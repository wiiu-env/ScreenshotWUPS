# Screenshot Plugin

This is just a simple plugin that takes screenshots of the TV and GamePad screens. 
The screenshots will be saved on the SD card in the folder `sd:/wiiu/screenshots`

## Installation
(`[ENVIRONMENT]` is a placeholder for the actual environment name.)

1. Copy the file `screenshot.wps` into `sd:/wiiu/environments/[ENVIRONMENT]/plugins`.  
2. Requires the [WiiUPluginLoaderBackend](https://github.com/wiiu-env/WiiUPluginLoaderBackend) in `sd:/wiiu/environments/[ENVIRONMENT]/modules`.
3. Requires the [MemoryMappingModule](https://github.com/wiiu-env/MemoryMappingModule) in `sd:/wiiu/environments/[ENVIRONMENT]/modules`.
4. Requires the [NotificationModule](https://github.com/wiiu-env/NotificationModule) in `sd:/wiiu/environments/[ENVIRONMENT]/modules`.

## Usage
Press a button combo on the GamePad, Pro Controller, Wiimote or Classic Controller to take a screenshot.

Via the plugin config menu (press L, DPAD Down and Minus on the GamePad, Pro Controller or Classic Controller) you can configure the plugin. The available options are the following:
- **Settings**: 
  - Enabled: (Default is true)
    - Enables or disables the screenshot plugin.
  - Button combo: (Default is TV-Button + DPAD Left)
    - Changes the button combo for taking screenshots.
  - Screen: (Default is TV and GamePad)
    - Determines from which screen a screenshot should be taken. Possible options: TV & GamePad, TV only, GamePad only.
  - Output format: (Default is PNG)
    - Determines which file is used. Currently saving screens as .jpg, .png and .bmp is supported.
  - JPEG quality: (Default is 90)
      - Determines the quality when saving as JPEG. Lowest possible quality is 10, highest 100.
  - Check ReservedBit for taking screenshots: (Default is true)
      - Enables taking screenshots when the "ReservedBit" on the Pro Controller is set, regardless of the configured button combo. For example this allows to take screenshots with the screenshot button of Switch Pro Controller (when using a compatible [Bloopair](https://github.com/GaryOderNichts/Bloopair) version):

## Optional sharing

See [setup instructions](START-HERE.md), [upgrade notes](UPDATE.md) and the [review and hardware testing guide](UPSTREAM.md). Local capture requires no upload configuration.

| Option | Fresh install |
| --- | --- |
| Auto-upload screenshots | Off |
| Local originals | Lossless PNG. JPEG and BMP remain available |
| Shared images | In PNG mode, quality-80 JPEG prepared in memory with PNG fallback |
| Order | TV first for a matched pair, then GamePad |
| SD warmup | Enabled for configured uploads after 30 seconds in eligible games |
| Performance logging | Off |

A blue notice tracks saving, green confirms service acceptance and red reports a problem. An upload can succeed even if the local save later fails. Forwarding service acceptance does not guarantee Discord delivery. When an upload is already in progress, disabling sharing may not stop that transfer.

Do not publish a destination ID, webhook, configured SD folder or seed. For community installs share the clean package, then distribute access separately. Each console generates its own seed. If you use ScreenUploader, that third-party service receives your screenshots.

## Nano Assault Neo and The Cave

Both games use deferred capture and skip SD warmup. Wait for saving and sharing to finish before pressing again. The plugin can skip busy requests or discard an incomplete copy. Only Nano checks for socket library cleanup before uploading. This does not restore discontinued online rankings.

homebrewGT tested development builds extensively on a real Wii U, including cold boots, Game Over, repeated presses, game switches and Discord delivery. See [hardware results and known limitations](UPSTREAM.md).

## Building

The build compiles the bundled [Mbed TLS library](vendor/mbedtls/LICENSE). See [native Windows setup](NATIVE-WINDOWS.md) for devkitPro instructions.

For building you need: 
- [wups](https://github.com/wiiu-env/WiiUPluginSystem)
- [wut](https://github.com/decaf-emu/wut)
- [libmappedmemory](https://github.com/wiiu-env/libmappedmemory)
- [libnotifications](https://github.com/wiiu-env/libnotifications)
- PPC versions of zlib, libgd, libpng, libjpeg (install via `pacman -Syu ppc-zlib ppc-libgd ppc-libpng ppc-libjpeg-turbo`)

## Building using the Dockerfile

It's possible to use a docker image for building. This way you don't need anything installed on your host system.

```
# Build docker image (only needed once)
docker build . -t screenshot-plugin-builder

# make 
docker run -it --rm -v ${PWD}:/project screenshot-plugin-builder make

# make clean
docker run -it --rm -v ${PWD}:/project screenshot-plugin-builder make clean
```

## Format the code via docker

`docker run --rm -v ${PWD}:/src ghcr.io/wiiu-env/clang-format:13.0.0-2 -r ./src -i`
