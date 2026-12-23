# PreVGA

Display drivers for MDA, CGA, Hercules, ColorPlus, Tandy, EGA and SuperEGA cards, for Windows 95, 98 and ME, and 32-bit (x86) Windows NT 3.1 to Windows 7.

| Driver | Card | Screen |
|---|---|---|
| **UniSEGA** | SuperEGA (Chips & Technologies), ATI EGA Wonder 800+ | 640x480, 16 colors |
| **UniEGA** | EGA | 640x350, 16 colors |
| **UniTGA** | Tandy graphics (Tandy 1000) | 640x200, 4 colors |
| **UniPCP** | Plantronics ColorPlus | 640x200, 4 colors |
| **UniCGA** | CGA | 640x200, black and white |
| **UniHerc** | Hercules | 720x348, black and white |
| **UniMDA** | MDA | 80x25 text, experimental |

The 4 colors are black, cyan, red and white. Where the screen is smaller than the desktop, it scrolls with the mouse, so tall windows fit. On Windows 95, 98, ME, NT 4.0 and later, full color is dithered to what the card can show; on 95, 98 and ME, CGA and MDA always have 16 colors.

## Why these drivers exist

Windows NT never officially supported EGA, CGA, Hercules or MDA cards: from the first version, NT 3.1, it needs VGA or better. Windows 95 also [requires VGA](https://devblogs.microsoft.com/oldnewthing/20250211-00/?p=110862). The Windows 3.1 family was the last to come with EGA and Hercules drivers, and [CGA support was already cut back there](https://jeffpar.github.io/kbarchive/kb/083/Q83297/).

PreVGA adds the missing drivers, for old PCs, for emulators, and for fun. The name means "before VGA".

### Compared with the Windows 3.1 EGA driver

Windows 95, 98 and ME can also use the EGA driver of Windows 3.1. PreVGA was made for these versions, and does more:

| | Windows 3.1 EGA driver | PreVGA |
|---|---|---|
| Desktop | 640x350 only, so taller windows, such as Display Properties, are cut off | 640x480 that scrolls with the mouse, or 640x350 |
| Window parts and fonts at 640x350 | normal size | smaller, so more fits |
| Colors | 16 | 16, or 16-bit and 32-bit color, dithered |
| Changing the settings | nothing to choose | PreVGA UniConfig in Control Panel |
| Installing | by hand, or by upgrading from Windows 3.1 | setup program, with uninstall |
| In Display Properties | "Unknown Device" | PreVGA - EGA |
| Other cards | separate Windows 3.x drivers, for some cards | SuperEGA, CGA, ColorPlus, Tandy, Hercules and MDA too |

Microsoft also [recommended](https://learn.microsoft.com/en-us/previous-versions/cc751098%28v=technet.10%29) display drivers made for Windows 95 over those for Windows 3.1, as more reliable and with more features.

DOS programs also run in a window. In 86Box, Windows 98 on an EGA card stopped with a blue screen when a DOS window was opened with the Windows 3.1 driver; with PreVGA it works, in a window and in full screen (Alt+Enter). The speed of the two drivers was not compared.

## Screenshots

The Windows XP, 98, 2000, 7 and NT 3.1 pictures show the desktop [without scrolling](#smaller-windows-without-scrolling), where Windows uses smaller title bars, menus, dialogs and fonts.

**EGA**, Windows XP: 16 colors, and full color dithered, chosen in PreVGA UniConfig

![Windows XP on EGA](pictures/ega_xp_16_vs_full_color.png)

**EGA**, Windows 98: 16 colors, and full 16-bit color dithered

![Windows 98 on EGA](pictures/ega_win98.png)

**Tandy** (ColorPlus looks the same), the Windows Vista Start menu in 4 colors

![Windows Vista in Tandy colors](pictures/tandy_colors_vista.png)

**CGA**, Windows 2000

![Windows 2000 on CGA](pictures/cga_windows2000.png)

**Hercules**, Windows 7

![Windows 7 on Hercules](pictures/hercules_windows7.png)

**EGA and CGA**, Windows NT 3.1

![Windows NT 3.1 on EGA, 640x350](pictures/ega_nt31_plain.png)
![Windows NT 3.1 on CGA, 640x200](pictures/cga_nt31_plain.png)

**MDA**, the Windows XP Start menu in text mode

![Windows XP Start menu on MDA](pictures/mda_xp_start_menu.png)

**Emulated cards**, Windows NT 4.0 in 86Box and PCem: SuperEGA, ColorPlus, Hercules, then MDA

![Windows NT 4.0 on an emulated SuperEGA card](pictures/superega_card_nt4.png)
![Windows NT 4.0 on an emulated ColorPlus card](pictures/colorplus_card_nt4.png)
![Windows NT 4.0 on an emulated Hercules card](pictures/hercules_real_card_nt4.png)
![Windows NT 4.0 on an emulated MDA card](pictures/mda_real_card_nt4.png)

## Disc and floppy

`prevga.iso` (CD) and `prevga.img` (1.44 MB floppy) are on the [Releases page](https://github.com/TheBobPony/PreVGA/releases/latest); [building](#build) them puts them in `out`. Both have every driver for every Windows version. The setup program finds your Windows version and asks which card you have. The floppy only lacks `autorun.inf`.

| Folder | Windows |
|---|---|
| `win9x` | 95, 98, ME |
| `nt3` | NT 3.1, 3.5, 3.51 |
| `nt4` | NT 4.0 |
| `nt5` | 2000, XP, Vista, 7 |

Each folder has the drivers for all seven cards.

## Install

Run `setup.exe` on the CD or floppy. On Windows 95 to 7 the CD can also start it by itself when you insert it, or open its drive in My Computer. A floppy cannot; remove it before you restart.

Choose your card. On NT and later, log on as an administrator first. On 2000 and later, accept Windows' warning that the driver is unsigned.

![The setup program asks for the card](pictures/setup_card_list.png)

To install without the setup program, choose the folder for your Windows version when asked for a disk:

- **95:** Control Panel > Display > Settings > Change Display Type > Change > Have Disk.
- **98, ME:** Control Panel > Display > Settings > Advanced > Adapter > Change. Show a list of all drivers, then Have Disk.
- **NT 3.1:** Windows NT Setup > Options > Change System Settings > Display > Other.
- **NT 3.5, 3.51:** Control Panel > Display > Change Display Type > Other.
- **NT 4.0:** Control Panel > Display > Settings > Display Type > Change > Have Disk.
- **2000 to 7:** Device Manager > Display adapters > Update Driver > Have Disk.

Restart afterwards. If your old card is still in the computer, install the driver first, then shut down and swap the cards. When installing by hand on 95, 98 and ME, replace the display adapter that Windows already lists: adding a second one with Add New Hardware causes a conflict. If the screen is unreadable, start Windows in VGA or safe mode.

## Change the colors or desktop size

Open **PreVGA UniConfig** in Control Panel. It only works while a PreVGA driver is running.

![PreVGA UniConfig in the Windows 7 Control Panel](pictures/control_panel_windows7.png)

| Windows | Colors | Desktop size | When it changes |
|---|---|---|---|
| 95, 98, ME | in UniConfig; CGA and MDA always 16 colors | in UniConfig | size: after a restart; colors: at once if Windows can do it, but switching between 16 colors and full color needs a restart |
| NT 3.1, 3.5, 3.51 | always 16 colors | in UniConfig | after a restart |
| NT 4.0 | in UniConfig | in UniConfig | at once, but switching between 16 colors and full color needs a restart |
| 2000 to 7 | in UniConfig | in UniConfig | at once |

The desktop either has 480 lines and scrolls with the mouse, or has the card's native size and does not scroll. SuperEGA shows all 480 lines and MDA always scrolls, so these two have no size to choose. On NT 3.1 to 3.51 nothing is left to choose for them, so PreVGA UniConfig is not installed there. The same goes for MDA on 95, 98 and ME. On NT 3.1 to 3.51, log on as an administrator to change it.

### Smaller windows without scrolling

Without scrolling, window buttons, scroll bars, menus, dialogs and their fonts are smaller, as with the EGA, Hercules and CGA drivers of Windows 3.x, so more fits on 350, 348 or 200 lines. With scrolling, and after uninstalling, they have the normal size again.

On 95, 98, ME, NT 4.0 and later:

- Setup and PreVGA UniConfig change the sizes. If you install by hand, open PreVGA UniConfig afterwards, choose the other desktop size, and then the one you want.
- Title bars, menus and scroll bars change at once, only for the user who is logged on. They replace sizes and fonts you chose yourself, which come back with scrolling. Uninstalling also only resets them for the user who uninstalls, so other users should choose scrolling first.
- Dialogs change for all users after a restart. On NT and later this needs an administrator, and Vista and 7 ask for permission.
- Dialogs only get smaller on Windows versions for Western European languages, such as English.
- Programs that draw their own windows or choose their own fonts keep their size, such as parts of Explorer in Vista and 7.

You can also start it with Run: `uniconfig` on NT 4.0 and later, `uniconfg` on the others.

## Uninstall or change the driver

Run `setup.exe` again. It asks what to do: **Yes** uninstalls, **No** changes the driver, **Cancel** exits.

On Windows 95 and later and NT 4.0, you can also uninstall from Add/Remove Programs (Programs and Features on Vista and 7). For this, setup leaves a copy of itself in the Windows folder, `prevga.exe`. Without the driver folders next to it, the program can only uninstall. On NT 3.1 to 3.51, which have no such list, use File > Run > `prevga.exe`.

Uninstalling removes the drivers, puts the boot screen back, and needs a restart. Then:

- **95, 98, ME, NT 3.1 to 4.0:** the display driver used before comes back.
- **2000 to 7:** Windows finds the display adapter again and installs a driver for it. It may ask you to confirm that driver, or to restart once more.

The display driver of Windows needs a VGA or newer card. If the driver was installed by hand or by an older version of the setup program, 95, 98 and ME get the standard VGA driver instead, and NT 3.1 to 4.0 VGA mode.

## Text mode boot screen

Windows 95, 98, ME and 2000 to 7 show a picture made for VGA while they boot. The setup program asks if the boot screen should be in text mode instead. Only the boot screen changes, not Windows itself. NT 3.1 to 4.0 already boot in text mode.

![The setup program asks about the boot screen](pictures/setup_boot_question.png)

Windows 2000 booting in text mode:

![Windows 2000 booting in text mode](pictures/text_boot_windows2000.png)

Uninstalling brings the picture back. To get it back and keep the driver:

- **95, 98, ME:** in a command prompt, run `attrib -r -s -h C:\MSDOS.SYS`, then delete the line `Logo=0` from that file. In `C:\WINDOWS`, rename `LOGOW.PVG` and `LOGOS.PVG` to end in `.SYS`; one of them may not be there.
- **2000, XP:** in a command prompt, run `attrib -r -s -h C:\boot.*`, then `copy C:\boot.pvg C:\boot.ini`. This is the file from before the change, so later changes to it are lost.
- **Vista, 7:** in a command prompt run as administrator:

  ```
  bcdedit /deletevalue {current} quietboot
  bcdedit /deletevalue {current} sos
  bcdedit /deletevalue {current} graphicsmodedisabled
  ```

## Known limits

- Windows NT and later: 32-bit only. On 64-bit Windows, the setup program says so and closes.
- EGA: the card needs at least 128 KB of memory for 16 colors at 640x350. With 64 KB, as on an IBM EGA without its memory expansion, the picture will not be right. The drivers do not check this.
- Windows 8 and newer are not supported. The setup program says so and closes.
- 95, 98, ME: DOS programs run in a window and in full screen (Alt+Enter) on all these cards. On an MDA card some lines overlap in a window, because it has fewer lines than the window; in full screen all of them show.
- 98, ME: with a CGA card, some motherboards stop before Windows starts. In 86Box, one with a HighPoint HPT366 disk controller did, also without this driver. EGA, Hercules and MDA cards work there; for CGA, use another motherboard.
- 95, 98: on an EGA card, run DOS programs with 640x350 graphics in full screen (Alt+Enter). In a window, Windows pauses them and says so. This was not tried in ME.
- NT 4.0: on EGA and SuperEGA cards with a color monitor, command prompts and DOS programs run in a window and in full screen (Alt+Enter). DOS programs with graphics need full screen: in a window, Windows pauses them and adds FROZEN to the title. On a VGA card, Windows does this with its own driver.
- NT 4.0 with other cards, and the other versions of Windows NT with an EGA card: full screen was not added.
- 95, 98, ME: tested in 86Box on emulated EGA, SuperEGA, CGA, Hercules, MDA and VGA cards. Tandy and ColorPlus were only tried on a VGA card.
- ME: use the setup program. After a card swap ME forgets a driver installed by hand and starts its own VGA driver, so the setup program also sets the driver in `SYSTEM.INI`.
- 98: on an EGA card, the text is stretched for about 3 seconds before the desktop appears, with or without the text mode boot screen.
- The text mode boot screen was tried in 86Box for 95, 98 and ME, on an EGA card only for 98, and in VirtualBox for 2000 to 7.
- 95, 98, ME: changing between 16 colors and more needs a restart. Display > Settings always shows 480 lines, also when scrolling is off.
- NT and later: tested in VirtualBox, which imitates these modes on a VGA card. All except UniTGA were also started on emulated cards in 86Box or PCem. No physical card has been tested.
- Tandy: no known computer with this adapter can run Windows NT. The screen setup was only checked with a small test program on emulated Tandy 1000s.
- SuperEGA: 640x480 needs a multisync monitor. A card that cannot show it stays at 640x350 and scrolls.
- ColorPlus: if red and cyan are exchanged on your card, set the DWORD value `SwapPlanes` to 1 in `HKLM\SYSTEM\CurrentControlSet\Services\unipcp\Device0` and restart.
- MDA has no graphics: text is readable, but icons and pictures are only shades, and some text is missing.

## Build

You need Windows and the Windows Driver Kit 7.1, in a folder without spaces in its path. Set `WDKROOT` to that folder. For the Windows 95, 98 and ME drivers you also need [Open Watcom 2](https://github.com/open-watcom/open-watcom-v2). Set `WATCOM` to its folder.

1. Build PreVGA UniConfig and the setup program:

   ```
   .\tools\uniconfig\build.cmd
   .\tools\setup\build.cmd
   ```

2. Build the drivers, once for each card: `ega`, `sega` (SuperEGA), `tga` (Tandy), `pcp` (ColorPlus), `cga`, `herc` (Hercules) and `mda`. For example, for CGA:

   ```
   .\build_nt3.cmd cga
   .\build_win9x.cmd cga
   ```

   `build_nt3.cmd` makes the drivers for Windows NT 3.1 to 7 (it runs `build_nt4.cmd` itself), and `build_win9x.cmd` those for 95, 98 and ME. They go to `out\prevga`.

3. When all seven cards are built for both, make the CD and floppy images:

   ```
   powershell -ExecutionPolicy Bypass -File tools\make-disc.ps1 -Iso out\prevga.iso -Img out\prevga.img
   ```

   To save room, the floppy has the INF files for NT 4.0 to 7 without their comments. It has about 8 KB free. If the files no longer fit, the script stops with an error.

The small fonts and window parts for NT 3.x are already in the source. Only to change them, edit and run `tools\make-nt3-fonts.py` and `tools\make-nt31-res.py` (Python 3) before building. For Windows 95, NT 4.0 and later, the small font is in `tools\make-small-fonts.py`, and the sizes are in `tools\uniconfig\sizes.h`.

## License

[MIT](LICENSE). Parts of the Windows 95, 98 and ME drivers come from boxv9x by Michal Necasek and vmdisp9x by JHRobotics, which is based on it, also MIT (`src\win9x\ddk\LICENSE`). The MDA font is public domain, by Joseph Gil.
