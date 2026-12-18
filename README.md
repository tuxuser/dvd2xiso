# dvd2xiso

![ai](https://img.shields.io/badge/ai-assisted-orange?logo=micro%3Abit&logoColor=white&label=ai)

- Rips an original Xbox game disc to your Xbox hard drive as an XISO image, on the console itself.
- Leaves out the unused space on the disc by default, so images are often far smaller than the 7 GB disc.
- Shows the drive state live (open, closing, detecting and so on), and the game's name, size and title image once detected.
- Opens and closes the tray from the controller.
- Splits images of nearly 4 GiB or more into `.1.iso` and `.2.iso` parts, because FATX cannot hold bigger files.
- Shows a progress bar with transfer rate, elapsed time and ETA.
- Lets you pick the destination folder from a folder browser. Your choice is remembered.

## Usage

Copy `default.xbe` to a folder on your Xbox, for example `E:\Apps\dvd2xiso`, and launch it from your dashboard. You need a softmodded or hardmodded console.

1. Press Y to open the tray, insert a game disc, and press Y again to close it. The app detects the disc on its own. If it does not, press A to detect it again.
2. Press X for settings.
   - **Destination** picks where rips go. Move with the D-pad, open a folder with A, go up with B, and press START to use the current folder. The default is `E:\Games`.
   - **Output** switches between Rebuilt and Full. Rebuilt (the default) packs the game's files together, like [extract-xiso](https://github.com/XboxDev/extract-xiso) `-r` does on a PC. Full copies the whole game partition sector for sector.
3. Press A to start. Press B to cancel. A cancelled or failed rip deletes its partial files.

Each game lands in its own folder named after the title:

```
E:\Games\Halo_ Combat Evolved\Halo_ Combat Evolved.iso
```

The main screen shows how much real game data the disc holds and how big your image will be. Images of nearly 4 GiB or more are split into parts. Loaders that support split XISO images (for example [Cerbios](https://www.cerbios.com/) and [XBMC4Gamers](https://github.com/Rocky5/XBMC4Gamers)) open them directly.

Full images contain the whole game partition. The copy-protection sectors the drive refuses to read are written as zeros, as other on-console rippers do. Rebuilt images never touch those sectors.

## Building

You need [nxdk](https://github.com/XboxDev/nxdk) and Python 3.

```sh
make NXDK_DIR=/path/to/nxdk
```

The result is `bin/default.xbe`. Post-build steps embed `assets/title_image.xpr` as the dashboard icon and set the title ID. `tools/make_icon.py` regenerates that icon.

Run the host tests with `make test`.
