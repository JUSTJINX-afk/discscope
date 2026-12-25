# DiscScope

<img src="apps/logo.png" width="480" alt="The DiscScope logo: a CD with a green sound wave through it">

A free program for Windows, Mac, Linux, iPhone, iPad and Android. It plays audio CDs (on computers) and your own songs, with 24 visual patterns in chunky 1990s console graphics.

**Download:** [Windows](https://github.com/JUSTJINX-afk/discscope/releases/latest/download/DiscScope-windows-setup.exe) ([zip](DiscScope.zip)) · [Mac](https://github.com/JUSTJINX-afk/discscope/releases/latest/download/DiscScope-mac.pkg) · Linux ([AppImage](https://github.com/JUSTJINX-afk/discscope/releases/latest/download/DiscScope-linux.AppImage), [.deb](https://github.com/JUSTJINX-afk/discscope/releases/latest/download/DiscScope-linux.deb), [.rpm](https://github.com/JUSTJINX-afk/discscope/releases/latest/download/DiscScope-linux.rpm), [Flatpak](https://github.com/JUSTJINX-afk/discscope/releases/latest/download/DiscScope-linux.flatpak), [.tar.gz](https://github.com/JUSTJINX-afk/discscope/releases/latest/download/DiscScope-linux.tar.gz)) · [iPhone and iPad](https://github.com/JUSTJINX-afk/discscope/releases/latest/download/DiscScope-iphone-ipad.ipa) · [Android](https://github.com/JUSTJINX-afk/discscope/releases/latest/download/DiscScope-android.apk)

Setup steps are on the [website](https://justjinx-afk.github.io/discscope/#start). On a computer, press **Alt+3** for the visuals.

> **Seizure warning:** the visuals flash quickly with bright colors.

## Updates

DiscScope reads [version.txt](version.txt) from this repository each time it opens. If there's a newer version, a box shows what's new. **Update** opens the download page. It only downloads that small text file, and it doesn't send anything about you or your music.

To release a version, add its number and `- what's new` lines to the top of `version.txt`, build, replace `DiscScope.zip`, and push to the `release` branch with `[release]` in the commit message. GitHub then builds the other versions and publishes them. After that, merge `release` into `main`, which is what tells people about the update.

## Building it

The source is in `src`. On Linux with mingw-w64, run `cd src && ./build.sh` for the Windows version. The other versions are built by `.github/workflows/apps.yml` from `apps`.

## Credits

Sound: [miniaudio](https://github.com/mackron/miniaudio) and [stb_vorbis](https://github.com/nothings/stb). The menu font is original and drawn by `src/makefont.py`. The website also uses Lato (SIL Open Font License).

DiscScope is a free fan project inspired by the CD player on the original PlayStation (PS1). It contains no Sony code or graphics files, and it isn't connected to or approved by Sony. PlayStation is a trademark of Sony Interactive Entertainment.
