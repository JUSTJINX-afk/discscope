# DiscScope

A free Windows program that plays audio CDs and your own songs, with 24 visual patterns in chunky 1990s console graphics.

**Download:** [DiscScope.zip](DiscScope.zip). Unzip it and open `DiscScope.exe`. Press **Alt+3** for the visuals.

> **Seizure warning:** the visuals flash quickly with bright colors.

## Updates

DiscScope reads [version.txt](version.txt) from this repository each time it opens. If there's a newer version, a box shows what's new. **Update** opens the download page. It only downloads that small text file, and it doesn't send anything about you or your music.

To release a version, add its number and `- what's new` lines to the top of `version.txt`, build, and replace `DiscScope.zip`.

## Building it

The source is in `src`. On Linux with mingw-w64, run `cd src && ./build.sh`.

## Credits

Sound: [miniaudio](https://github.com/mackron/miniaudio) and [stb_vorbis](https://github.com/nothings/stb). The menu font is original and drawn by `src/makefont.py`. The website also uses Lato (SIL Open Font License).

DiscScope is a free fan project inspired by the CD player on the original PlayStation (PS1). It contains no Sony code or graphics files, and it isn't connected to or approved by Sony. PlayStation is a trademark of Sony Interactive Entertainment.
