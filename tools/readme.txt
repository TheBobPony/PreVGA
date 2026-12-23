PreVGA: display drivers for EGA, SuperEGA, CGA, ColorPlus, Tandy, Hercules and MDA

INSTALL

Run setup.exe. On Windows 95 to 7 the CD can also start it by itself when you
insert it, or open its drive in My Computer. A floppy cannot.

Choose your card and restart. If your old card is still in the computer, install
first, then shut down and swap the cards. On NT and later, log on as an administrator.
On 2000 and later, accept the warning that the driver is not signed.
Remove the floppy before you restart.

Change the colors and the desktop size (with or without scrolling) with PreVGA
UniConfig in Control Panel. NT 3.1 to 3.51 always have 16 colors, and so do CGA
and MDA on 95, 98 and ME.
Without scrolling, Windows uses smaller buttons, menus, dialogs and fonts.
Dialogs change after a restart.
In XP, look under Appearance and Themes; in Vista and 7, under Appearance and
Personalization.

Windows 8 and newer, and 64-bit Windows, are not supported.
An EGA card needs at least 128 KB of memory.


UNINSTALL OR CHANGE THE DRIVER

Run setup.exe again: Yes uninstalls, No changes the driver, Cancel exits.
On Windows 95 and later and NT 4.0 you can also use Add/Remove Programs.
On NT 3.1 to 3.51 without the disc: File > Run > prevga.exe

Restart afterwards. Windows then uses its own display driver again, which needs
a VGA or newer card.


TEXT MODE BOOT SCREEN

Windows 95, 98, ME and 2000 to 7 show a picture made for VGA while they boot.
Setup asks if the boot screen should be in text mode instead. Windows itself does
not change. Uninstalling brings the picture back. To keep the driver but get the
picture back:

95, 98, ME: in a command prompt, run  attrib -r -s -h C:\MSDOS.SYS
            and delete the line Logo=0 from that file. In C:\WINDOWS, rename
            LOGOW.PVG and LOGOS.PVG to end in .SYS (one may not be there).
2000, XP:   in a command prompt, run  attrib -r -s -h C:\boot.*
            and then  copy C:\boot.pvg C:\boot.ini
Vista, 7:   in a command prompt run as administrator:
            bcdedit /deletevalue {current} quietboot
            bcdedit /deletevalue {current} sos
            bcdedit /deletevalue {current} graphicsmodedisabled


INSTALL BY HAND

Each folder has the drivers for all cards:

win9x   95:     Control Panel > Display > Settings > Change Display Type > Change > Have Disk
                (Advanced Properties > Change on later versions of 95)
        98, ME: Control Panel > Display > Settings > Advanced > Adapter > Change.
                Choose to display a list of all drivers, then Have Disk.
        Install over the display adapter that Windows already has. Do not add a second
        one with Add New Hardware: Windows then reports a conflict.
nt3     3.5, 3.51: Control Panel > Display > Change Display Type > Other
        3.1:       Windows NT Setup > Options > Change System Settings > Display > Other
nt4     Control Panel > Display > Settings > Display Type > Change > Have Disk
nt5     2000 to 7: Device Manager > Display adapters > Update Driver > Have Disk


WINDOWS 95, 98 AND ME

On ME, use setup.exe. A driver installed by hand is forgotten when you swap the card.

DOS programs run in a window and in full screen (Alt+Enter). On an MDA card some
lines overlap in a window; in full screen all of them show.

With a CGA card, some motherboards stop before Windows starts. This is not the driver:
use another motherboard or card.

On an EGA, Windows 95 and 98 pause DOS programs with 640x350 graphics in a window, and
say so. Press Alt+Enter to run them in full screen.


WINDOWS NT 4.0

On an EGA or SuperEGA card with a color monitor, command prompts and DOS programs run
in a window and in full screen (Alt+Enter). DOS programs with graphics need full screen.
