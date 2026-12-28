# Build it yourself

[Back to the main page](../README.md)

You only need this to change the app or to add AnaMod. To just play, use the [download](install.md).

## What you need

- **Your own disc as an `.iso`** (2006, USA and Europe).
- **A computer with [Docker](https://docs.docker.com/get-docker/)**, at least 8 GB of memory for Docker, and about 25 GB free. On
  Windows, run the commands inside WSL.

## Build

1. Download this project (green **Code** button, then **Download ZIP**, or `git clone`).
2. Put your `.iso` in the `disc` folder.
3. Put `ps5-clang.zip` in the `clang` folder. This is the compiler your PS5 will use. [clang/README.txt](../clang/README.txt) says where to
   get it.
4. Run:

```bash
./build.sh
```

The first run downloads the public sources and compiles everything, which takes a while. If it stops, run it again: finished steps
are kept, and later builds take a minute or so.

The result is `out/PPSA99808`. [Install it](install.md) like the download. Nothing in it comes from your disc, unless you add AnaMod.

**Your own look (optional).** Put these in `sce_sys` before building: `icon.png` (square, the home screen icon) and
`background.png` (1920x1080, the picture behind the setup).

`tools/release.py <version>` packs the result into a zip like the one on the Releases page.
