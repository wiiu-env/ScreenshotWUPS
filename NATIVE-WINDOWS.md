# Native Wii U development on Windows

This is the full Screenshot Plugin source with Windows devkitPro setup and native build scripts. Keep this extracted copy separate from any Docker build. It contains no webhook, seed or precompiled plugin.

1. If you already use devkitPro for Switch, reuse that installation. Otherwise install devkitPro for Windows from https://devkitpro.org/wiki/Getting_Started and select Wii U development. The default installation location is C:\devkitPro. Use a path without spaces for the SDK itself.
2. Close other devkitPro terminals and package managers. Open the extracted folder and double-click **Setup-WiiU.cmd**. This uses the devkitPro MSYS2 shell and pacman. It requests a full update of the shared installation, so review any Switch or custom repository changes before accepting. It does not remove the Switch SDK or edit repository settings. At the wiiu-dev selection prompt press Enter for all members. If MSYS2 needs to restart, close it and repeat setup.
3. Look for **Wii U compiler check passed**. Setup checks the tool paths and compiles a small C++ object using wut.h. Double-click **Build-Native.cmd**. This command also works for subsequent builds after making changes. No Docker or PowerShell is needed to compile.
4. On success find **native-output/screenshot.wps**. The build uses a temporary working copy so project and user names may contain spaces. A failed rebuild leaves any previous output intact. Check the timestamp and success line before installing.
5. See START-HERE.md for SD setup. If already configured, retain seed.bin and change the destination in config.ini if needed. The original Build.cmd is still the optional Docker build.

## Troubleshooting

- Custom installation location example in Command Prompt, from this folder

```bat
set "WIIU_DKP=D:\devkitPro"
Setup-WiiU.cmd
Build-Native.cmd
```

- If Windows cannot find bash.exe, check for msys2\usr\bin\bash.exe inside devkitPro. In devkitPro MSYS2 you can also cd to this project and run `bash native.sh setup` or `bash native.sh build`.
- If pacman fails on package signatures or custom repositories, stop and review the first error. Do not disable signature checks. If MSYS2 just updated itself, reopen the shell and rerun setup.
- Logs are native-setup.log and native-build.log in this folder. Never share config.ini or seed.bin. Check logs for private paths or repository information before sharing.

## What is installed

The installer runs `pacman -Syu --needed wiiu-dev ppc-zlib ppc-libgd ppc-libpng ppc-libjpeg-turbo make curl tar`. This installs devkitPPC and WUT alongside the other devkitPro toolchains.

It downloads the PowerPC libraries from the public wiiu-env GitHub Container Registry via HTTPS. It verifies each archive's SHA-256 before extraction. The versions match the project Dockerfile. No container runtime is used. The additional libraries are under `$DEVKITPRO/wiiu-env/screenshot-20260418/{wups,wums}`. The Makefile accepts WUPS_ROOT and WUMS_ROOT overrides so these libraries stay separate from your other plugin SDKs. Other projects that hard-code the default WUPS path will need their own build configuration.

References include https://github.com/devkitPro/wut and https://github.com/wiiu-env/ScreenshotWUPS.
