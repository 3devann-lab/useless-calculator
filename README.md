# awesome calculator for 3DS

An unofficial Nintendo 3DS port of **[awesome calculator](https://deaen.itch.io/awesomecalculator)** by **[deaen](https://deaen.itch.io)**.

> The BEST! calculator you will ever use! It's so GOOD! And USEFUL! And EASY!

All the jokes and design come from deaen's original app. This repo just rebuilds it in C (citro2d) so it runs natively on a 3DS and installs as a CIA with its own HOME Menu icon.

<p align="center">
  <img src="screenshots/main.png" alt="Main screen" width="260">
  <img src="screenshots/credits.png" alt="Credits window" width="260">
  <img src="screenshots/result.png" alt="Result screen" width="260">
</p>

## Credits

**Original app: awesome calculator, by deaen**
- itch.io: https://deaen.itch.io/awesomecalculator
- Source code: https://github.com/ddeaen/AwesomeCalculator (LGPL-2.1)
- deaen on X: https://x.com/ddeaen
- The original was made with [Godot](https://godotengine.org). It references a cantaloupe video by Yahiamice and an epic calculator level in Geometry Dash by betopiaGD.

Everything about how this app looks, sounds and behaves is deaen's work. The images (cantaloupe, cupan sprite, icons, settings/back/close buttons), the app icon and the audio come from the original repository.

**Other assets**
- Music: *DEAF KEV - Invincible* (NCS release), the song used in the original app.
- Font: [Comic Neue](https://github.com/crozynski/comicneue) by Craig Rozynski, SIL Open Font License 1.1 (see [`fonts/OFL.txt`](fonts/OFL.txt)). It replaces Comic Sans MS, which can't be redistributed.
- Pointing finger: [Noto Emoji](https://github.com/googlefonts/noto-emoji) by Google, Apache-2.0. It replaces the original's finger image.
- Godot logo by Andrea Calabró, CC BY 4.0. It appears in the credits window like in the original.

**3DS port tools:** [devkitPro / libctru / citro2d](https://devkitpro.org), [mpg123](https://www.mpg123.de), [makerom](https://github.com/3DSGuy/Project_CTR) and [bannertool](https://github.com/diasurgical/bannertool).

## Download

Scan this from **FBI → Remote Install → Scan QR Code** to install the latest CIA:

<p align="center"><img src="qr.png" alt="QR code for the latest CIA" width="256"></p>

Direct link: https://github.com/3devann-lab/useless-calculator/releases/latest/download/awesome-calculator.cia

Every release also has `awesome-calculator.3dsx` for the Homebrew Launcher.

## Controls

| Input | Action |
| --- | --- |
| Touch | Tap the number and operator boxes to pick from the list, tap **answer**, tap the gear for credits |
| D-Pad | Move between boxes and buttons (also moves inside the pick lists) |
| A | Open a list / pick an item / press a button |
| B | Close a list or the credits window, go back from the result |
| X | Answer |
| START | Quit to the HOME Menu |

Like the original, it supports addition, subtraction, multiplication, division and exponentiation. It also keeps the original's quirks and easter eggs.

## Building

GitHub Actions builds everything on every push (see [`.github/workflows/build.yml`](.github/workflows/build.yml)). Pushes to `main` publish a new release with the CIA, the 3DSX and the QR code.

To build locally you need [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the `3ds-dev` and `3ds-mpg123` packages, plus `makerom` and `bannertool` on your PATH:

```bash
make
```

```bash
make cia
```

Or use the devkitPro Docker image:

```bash
docker run --rm -v "$PWD":/src -w /src devkitpro/devkitarm make
```

## License

The original awesome calculator is licensed under the GNU Lesser General Public License v2.1, so this port is too (see [`LICENSE`](LICENSE)). Comic Neue is under the SIL OFL 1.1.

This is a fan port and isn't affiliated with deaen. If deaen wants it changed or taken down, just open an issue.
