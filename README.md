<p align="center">
  <img src="res/readme/wordmark.png" alt="TortikOS" height="72">
  &nbsp;&nbsp;&nbsp;&nbsp;
  <img src="res/readme/turtle.png" alt="" height="84">
</p>

<p align="center">
  <b>A <ins>fast</ins>, focused custom firmware for the Anbernic RG353VS, RG ARC-D and RG ARC-S.</b><br>
  An unofficial port of <a href="https://github.com/ericreinsmidt/TortOS">TortOS</a> by Eric Reinsmidt, about games.
</p>

<p align="center">
  <a href="https://github.com/SergeShack/TortikOS/releases/latest"><b>Download</b></a> &nbsp;·&nbsp;
  <a href="#install">Install</a> &nbsp;·&nbsp;
  <a href="#supported-systems">Systems</a> &nbsp;·&nbsp;
  <a href="#controls">Controls</a> &nbsp;·&nbsp;
  <a href="#faq">FAQ</a>
</p>

<div align="center">
  
https://github.com/user-attachments/assets/09b52bf2-bdb6-4a93-8613-27059d825ebf

</div>

<div align="center">

<table>
  <tr>
    <td align="center"><img src="res/readme/systems.png" width="240" alt="The consoles row"><br><sub>Scroll horizontally</sub></td>
    <td align="center"><img src="res/readme/vertical.png" width="240" alt="The shelf standing on end"><br><sub>Vertically</sub></td>
    <td align="center"><img src="res/readme/cubic.png" width="240" alt="The cube"><br><sub>Or as a cube</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="res/readme/saturn.png" width="240" alt="Saturn's card, between Sega 32X and PlayStation"><br><sub>Saturn, PlayStation, Nintendo 64 and more</sub></td>
    <td align="center"><img src="res/readme/cheevos.png" width="240" alt="An achievements list"><br><sub>RetroAchievements on the device</sub></td>
    <td align="center"><img src="res/readme/menu.png" width="240" alt="The main menu"><br><sub>All settings in one menu</sub></td>
  </tr>
</table>

</div>

## Why TortikOS

**Games start the moment you press A.** The emulator is already running before you choose anything.

**You pick up exactly where you left off.** Quit from the menu or just press the power button. The game is saved on the way out, and next time it continues from that moment.

**Everything happens on the handheld.** Join Wi-Fi, fetch box art, sign in to RetroAchievements, pair headphones and gamepads, send games over from your phone and install updates. You need a computer once, to set up the card.

**Your console stays yours.** TortikOS runs from the SD card and changes nothing on the console itself.

## Supported consoles

One card image starts any of them.

| Console | Status | Good to know |
|---|---|---|
| **RG353VS** | Tested | Two analog sticks, with calibration and dead zones in **MENU > Analog Sticks** |
| **RG ARC-D** | Tested | Android stays as it is. The touchscreen works in ScummVM and as a light gun on Saturn |
| **RG ARC-S** | A user reports that everything works | Not tested here. What this page says of the RG ARC-D goes for it too, except Android and the touchscreen, which it doesn't have |

<a name="anbernic-rg353vs-and-rg-arc-d"></a>
<a name="anbernic-rg353vs-rg-arc-d-and-rg-arc-s"></a>

## Install

You need a microSD card and, just this once, a computer.

1. **Download** `TortikOS-v<version>-rk3566.img.xz` from [Releases](https://github.com/SergeShack/TortikOS/releases/latest).
2. **Write it to the card** with any program that writes disk images, such as Rufus or balenaEtcher. **It erases the whole card.**
3. **Put the card in TF1 and turn the console on.** The first start makes a partition called `TORTOS` over the rest of the card, for games, saves and music.
4. **Set the time zone** under **MENU > Date & Time**. The function button is MENU. Wi-Fi sets the clock whenever it connects; without it, set the time there too.
5. **Add games** and [BIOS files](#bios-files): put the card back in the computer, where it shows up as `TORTOS`, or send them over [Wi-Fi or the USB cable](#adding-games).

**Android on the RG ARC-D:** hold the function button while you turn the console on, until it buzzes, and Android starts with the card in.

**To remove TortikOS,** take the card out. Everything it keeps is on the card, Wi-Fi passwords included, so erase it before you give it away.

### Updating

Games, music, saves and settings stay on the card. An update needs the charger, or more than 10% battery.

- **Over Wi-Fi:** **MENU > System Update** downloads the new version, checks it and installs it. The shelf says when one is out.
- **Over the USB cable:** open **MENU > Down To The Wire**, then its page in a browser on your computer. When a newer version is out, the page offers it, and you confirm on the console.

If the power goes while it writes, turn the console on again and it carries on.

**Coming from 2.3.1 or before,** which has no System Update: write the new version to the card as the first was. That erases the card, so copy the saves, games and BIOS files off it first.

### Adding games

<img align="right" width="360" src="res/readme/hare.png" alt="Over The Hare, with a browser connected">

**Over Wi-Fi, with Over The Hare:**

1. Join a network under **MENU > Wi-Fi**.
2. Open **MENU > Over The Hare**. It shows an address and a PIN, new every time.
3. Open that address in a browser on your phone or computer, and type the PIN.
4. Drag games into their console's folder. They're on the shelf when you leave the screen.

**Over the USB cable, with Down To The Wire:** the same thing with no Wi-Fi, on a Mac, Linux or Windows 11. Windows 10 has no driver for it. Connect the console to the computer, on the RG353VS by the port marked DC, and open **MENU > Down To The Wire**, which takes Over The Hare's place while a computer is on the cable. The address is `http://10.42.0.1`.

<br clear="right">

## Features

- **Three ways to browse:** a row of covers, a column, or a cube that turns both ways.
- **Two looks:** Plain Jane cards, or Fancy Pants photos of the consoles that have one.
- **Autosave and resume,** plus six save slots. When the battery is almost empty, the game is saved and the console turns off.
- **Rewind:** hold MENU and L1. Not in PlayStation, Saturn, Nintendo 64 and ScummVM games.
- **Fast forward:** hold MENU and press R1 for 2x, 3x or 4x, and once more to go back.
- **Turbo buttons:** X and Y press A and B for you, on the nine consoles whose controllers had two face buttons. On Game Boy Advance, L2 and R2 do the same for L and R.
- **HDMI:** plug a screen in and the picture and sound move to it, even in the middle of a game. **Audio Output > Speaker** keeps the sound on the console. **TV Picture** is how games fill a wide screen: **Original** keeps their shape, **Wider 14:9** and **Full 16:9** widen them.
- **Bluetooth headphones and gamepads,** paired in **MENU > Bluetooth**.
- **Two players,** with a gamepad as player 2.
- **RetroAchievements:** a game's achievements download once and then work offline, and anything you unlock offline is sent later. When you're signed in, a cup marks the games that have them.
- **Battery icon** at the top right of the shelf and the in-game menu.
- **Box art** fetched on the device, with no account. Or add your own.
- **Favorites, sorting and Play Time:** Y favorites a game, each console sorts by name, play time, last played or recently added, and Play Time says how long you've played.
- **Mono audio,** in both ears or just one.
- **Music and audiobooks,** in two small players called Muse and Lore. [The guide](docs/guide.md#muse-and-lore) says how to add them.

## Supported systems

| Console | Put games in | File types | Core |
|---|---|---|---|
| NES | `Roms/NES` | `.nes` `.fds` `.unf` `.unif` `.zip` | FCEUmm |
| Master System | `Roms/Master System` | `.sms` `.zip` | Genesis Plus GX |
| Game Boy | `Roms/Game Boy` | `.gb` `.dmg` `.zip` | mGBA |
| Genesis | `Roms/Genesis` | `.md` `.gen` `.bin` `.smd` `.zip` | Genesis Plus GX |
| TurboGrafx-16 and CD | `Roms/TurboGrafx-16` | `.pce` `.sgx` `.cue` `.ccd` `.chd` `.toc` `.m3u` `.zip` | Beetle PCE Fast |
| Game Gear | `Roms/Game Gear` | `.gg` `.zip` | Genesis Plus GX |
| SNES | `Roms/SNES` | `.sfc` `.smc` `.zip` | Snes9x 2010 |
| Neo Geo Pocket | `Roms/Neo Geo Pocket` | `.ngp` `.ngc` `.ngpc` `.npc` `.zip` | Beetle NeoPop |
| Game Boy Color | `Roms/Game Boy Color` | `.gbc` `.cgb` `.zip` | mGBA |
| Neo Geo Pocket Color | `Roms/Neo Geo Pocket Color` | `.ngp` `.ngc` `.ngpc` `.npc` `.zip` | Beetle NeoPop |
| Game Boy Advance | `Roms/Game Boy Advance` | `.gba` `.agb` `.zip` | mGBA |
| Sega CD | `Roms/Sega CD` | `.m3u` `.chd` `.cue` `.iso` | Genesis Plus GX |
| Sega 32X | `Roms/32X` | `.32x` `.bin` `.zip` | PicoDrive |
| Saturn | `Roms/Saturn` | `.m3u` `.chd` `.cue` `.mds` `.iso` `.zip` | Yabanjin |
| PlayStation | `Roms/PlayStation` | `.m3u` `.chd` `.cue` `.pbp` | PCSX ReARMed |
| Nintendo 64 | `Roms/Nintendo 64` | `.z64` `.n64` `.v64` `.zip` | Mupen64Plus-Next |
| ScummVM | `Roms/ScummVM` | a folder for each game | ScummVM |

- **Games on several discs** need an `.m3u`: a text file with the name of each disc's file on a line of its own. The in-game menu then has a **Disc** row.
- **Sega 32X** games don't run from `Roms/Genesis`.
- **Saturn** games as CloneCD images (`.ccd`) crash the emulator. Use `.cue` or `.chd`.
- **Nintendo 64:** not every game runs at full speed.
- **ScummVM** has adventure and role-playing games made for computers. It isn't in the image: the first time you open its shelf, the device downloads it over Wi-Fi, about 70 MB, and it stays on the card through updates. Without Wi-Fi, put `TortikOS-scummvm-<version>.tar.xz` from the same release in `Roms/ScummVM`, and the shelf installs it from there. Each game is a folder in `Roms/ScummVM` with the game's own files in it, unpacked, or in a folder inside it as on the game's CD, and the folder's name is the game's in the menu.

### BIOS files

They go loose in `Bios/`, not in folders. None are included.

| Console | Files | |
|---|---|---|
| TurboGrafx-CD | `syscard3.pce` | Needed |
| Sega CD | `bios_CD_U.bin` (USA), `bios_CD_E.bin` (Europe), `bios_CD_J.bin` (Japan) | The one of the game's region is needed |
| Saturn | `mpr-17933.bin`, `sega_101.bin` or `saturn_bios.bin` | Any one is needed |
| PlayStation | such as `scph5501.bin` | Optional, but more games run with one |
| Game Boy Advance | `gba_bios.bin` | Optional, for the original boot animation |

## Controls

| Button | What it does |
|---|---|
| **A / B** | Choose and back |
| **MENU** (the function button) | Settings for whatever you're looking at. In a game: save, load, quit and more |
| **MENU + R1** | Fast forward a game |
| **MENU + L1**, held | Rewind a game |
| **MENU + volume** | Brightness |
| **X / Y** | In a game, turbo A and B, where the console has them. On the shelf, a game's details and favorite |
| **SELECT / START** | Outside a game, Muse and Lore |
| **POWER** | Save and turn off |

The device lists every button under **MENU > Controls**.

### In games

**ScummVM, on all three:** the d-pad or the left stick moves the pointer, and A and B are the mouse's buttons. X is Space, Y is Escape, L1 skips a line and R1 slows the pointer. A keyboard opens on the screen where a name or other text is asked for, and SELECT opens and closes it at any time. START is ScummVM's own menu, where games are saved and loaded: there are no save states and no rewind.

**RG ARC-D and RG ARC-S**

- **Genesis, Sega CD and Sega 32X:** all six buttons are the ones they are labelled as.
- **In the other games,** C is R1 and Z is L1, except Nintendo 64.
- **Nintendo 64:** the d-pad is the stick. Tap SELECT to make it the pad's own d-pad, and again to go back, or hold SELECT to switch it for as long as you hold it. A and B are what they say, X, Y, Z and C are C left, up, right and down, and L2 and R2 are both Z.
- **PlayStation:** there are no sticks, so a game that needs them needs a gamepad.
- **Touchscreen,** on the RG ARC-D only. In ScummVM, a tap is a click, a longer one the right button, and a finger drawn along moves the pointer. In a Saturn game made for a light gun, **Touch Gun** in the in-game menu makes the screen the gun: a tap shoots there, and R1 shoots off the screen, which reloads. It is kept for each game. The menus don't use the touchscreen, and it is off while a screen is on HDMI.

**RG353VS**

- **Nintendo 64:** B is the pad's A, Y its B, L2 its Z, and the right stick the C buttons. With R2 held, the four face buttons are the C buttons too.
- **PlayStation:** the sticks are a DualShock's, and pressing one in is L3 or R3. L1, R1 and SELECT together turn its ANALOG light on and off.

## FAQ

<details>
<summary><b>My games don't show up.</b></summary>

Check the folder name against the table above, spelled exactly, and that the file type is listed for that console. A console with nothing in its folder is hidden. Games sent over Over The Hare appear when you leave its screen. Games copied any other way while the console is on appear after **Rescan Folder** in that system's menu, or after a restart.

</details>

<details>
<summary><b>A game has no box art.</b></summary>

**MENU > Box Art** fetches every missing cover over Wi-Fi from [libretro's thumbnail collection](https://thumbnails.libretro.com), looking a game up by its file name and, for zipped games, by checksum. TortOS's other source, ScreenScraper, isn't in this build.

Some games aren't in the collection, like fan translations and homebrew. Add your own: a PNG named exactly like the game file, in `Roms/<console>/.media/`. `My Game.gb` wants `My Game.png`. Around 512 pixels on the long side is plenty.

Don't like a cover? Press X on the game and choose **Replace Box Art**. If nothing better turns up, you keep the one you had.

</details>

<details>
<summary><b>How do achievements work?</b></summary>

Sign in to your RetroAchievements account under **MENU > Cheevos**. The first time you start a game, the device needs Wi-Fi to look it up and download its achievements. After that the game works offline, and anything you unlock offline is kept and sent to your account later.

Games on discs, PlayStation, Saturn and Sega CD among them, have no achievements here yet.

</details>

<details>
<summary><b>Can I use a Bluetooth gamepad?</b></summary>

Yes. Put it in pairing mode, open **MENU > Bluetooth**, press **Y** to search and **A** to pair. It reconnects by itself when it's switched on. In the menus its buttons go by their letters; in games by their position, like the device's own. Home (PS, Guide) opens the menu. For PlayStation games, connect it before the game starts, so that its sticks work.

Tested with one Bluetooth LE pad with Xbox letters. The drivers for DualShock and DualSense, Switch Pro and Joy-Con, and Xbox pads are in, but untested.

</details>

<details>
<summary><b>How do two people play?</b></summary>

With a gamepad connected, the in-game menu has a **Gamepad** row. Choose player 2 there, and the gamepad is the second player's while the device's own buttons are the first's. With two gamepads, the one connected first is player 2 and the other plays as player 1. The choice is kept for the next games. Systems that were handhelds have no second pad, so there a gamepad is always player 1.

</details>

<details>
<summary><b>Can I use Bluetooth headphones?</b></summary>

Yes. Put them in pairing mode, open **MENU > Bluetooth**, press **Y** to search and **A** to pair. They reconnect by themselves from then on. Wired headphones always win when they're plugged in.

The volume is the device's: each press on the headphones moves it one step. Headphones already at their own top or bottom send nothing more that way, so use the device's buttons then.

</details>

<details>
<summary><b>Where are my saves?</b></summary>

Battery saves are `.srm` files in `Saves/`, named after the game; Sega CD's are `.brm` files beside them. Save states, the autosave included, are in `.userdata/shared/.tortos/`, one folder per console. Neo Geo Pocket Color games write no `.srm`, so their progress lives in the autosave.

</details>

<details>
<summary><b>How is it different from TortOS?</b></summary>

TortOS runs on the TrimUI Brick, Brick Hammer and GKD Pixel 2. TortikOS is its port to these Anbernic consoles, with more systems to play. It has its own version numbers, and takes over from a new TortOS only what suits a games console. Up to 2.3.1 the port was called TortOS too, and the card's `TORTOS` partition and `TortOS` folder still are.

The TortOS Installer doesn't know these consoles.

</details>

<details>
<summary><b>Something went wrong. How do I send the logs?</b></summary>

Open **MENU > Over The Hare** (**Down To The Wire** over the USB cable), open its address in a browser, and click **Download logs** at the bottom of the first page. You get one `.tar.gz` file with the last ten boots' logs and a short summary of the device. Wi-Fi network, headset and account names are masked in it. The logs themselves are on the card, in `.userdata/rk3566/logs/`.

Then [open an issue](https://github.com/SergeShack/TortikOS/issues) here and attach the file. Please don't report problems with TortikOS to TortOS.

</details>

[The guide](docs/guide.md) covers every menu and setting in detail. It is TortOS's own and also describes the devices TortOS runs on.

## For developers

TortikOS is C and SDL2. Games run in [diatom](https://github.com/SergeShack/diatom), a small libretro frontend that starts once at boot and stays running. The system under them is [plastron](https://github.com/SergeShack/plastron), a small Linux made with Buildroot. All three are forks of Eric Reinsmidt's, with the port on the `rk3566` branch. [Building](docs/building.md) covers the toolchain and the checks.

## License

TortikOS, like TortOS, is free software under the GNU General Public License, version 3 or any later version ([LICENSE](LICENSE)). Diatom is under the Mozilla Public License 2.0. The cores keep their own licenses. Three of them, Snes9x 2010, Genesis Plus GX and PicoDrive, are for non-commercial use only, so a card with the released image can't be sold, nor a device that comes with one. Full notices are in [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md).

Thanks to Eric Reinsmidt for [TortOS](https://github.com/ericreinsmidt/TortOS), which this is built on.

<p align="center">
  <a href="https://github.com/SergeShack/TortikOS/releases"><img src="https://img.shields.io/github/downloads/SergeShack/TortikOS/total?color=80B076" alt="Downloads"></a>
</p>
