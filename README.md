# FUJIEXP

FUJIEXP is a file explorer for the Tandy Color Computer with a FujiNet. It
browses the FujiNet's hosts, shows the files on a disk or tape image, and
runs one with a single key.

It needs a CoCo 2 or CoCo 3, and a FujiNet with HDB-DOS or
[FujiDOS](https://github.com/RichStephens/fujidos-coco), on either the
Fujiversal or the serial-port cartridge.

Put `fujiexp.dsk` in drive slot 0 and boot it. From BASIC, use
`RUNM"FUJIEXP"`.

## Files

| File | What it does |
|---|---|
| `.dsk`, `.vhd` | Boots if it has a boot track or `AUTOEXEC.BAS`. Otherwise you pick a program |
| `.cas` | RIGHT opens it, then you pick a program |
| `.dmk` | Like `.dsk`, including copy-protected disks, read through `DRIVE OFF` (Fujiversal only) |
| `.ccc`, `.rom` | Starts the cartridge image (Fujiversal only) |

Other files show in the list, but have no disk or tape actions.

## Keys

| Key | What it does |
|---|---|
| Arrows | Move, or change panes |
| SHIFT-UP, SHIFT-DOWN | Move one screen |
| SHIFT-LEFT, SHIFT-RIGHT | First or last in the list |
| A-Z, 0-9 | Jump to a name |
| ENTER | Open, or run read-only |
| SHIFT-ENTER | Run read/write |
| SHIFT-F, SHIFT-W | Run read-only or read/write with `DRIVE OFF` (Fujiversal only) |
| SHIFT-0 to SHIFT-3 | Mount in that drive slot |
| SHIFT-D | Show the drive slots, to go to a file or eject it |
| CLEAR | Reread the folder |
| SHIFT-CLEAR | Go to the root, then to the hosts |
| SHIFT-E | Show sizes and dates |
| SHIFT-S | Sort the files |
| SHIFT-C | Change the border color |
| SHIFT-V | RGB or composite colors (CoCo 3 only) |
| SHIFT-H | Help |
| BREAK | Exit to BASIC |

Either joystick works once you press one of its buttons. Button 1 is ENTER and
button 2 goes up one level.

A folder is shown 300 files at a time. UP at the top or DOWN at the end of the
list turns the page.

## OS-9

The Fujiversal cartridge boots OS-9 disks made for the floppy controller, and
NitrOS-9 disks that use DriveWire over the Becker port. The serial-port
cartridge boots only NitrOS-9 disks that use DriveWire over the serial port.

## Building

Needs [CMOC](http://sarrazip.com/dev/cmoc.html), `decb` from
[ToolShed](https://github.com/nitros9project/toolshed) and Python 3, all
included in [defoogi](https://github.com/FozzTexx/defoogi).

```
defoogi make coco
```

This produces `r2r/coco/fujiexp.dsk`. The program has to end below `$7C00`, and
the link fails if it doesn't.

## Releasing

Set `VERSION` in `src/help.h`, add a `## [x.y]` section to `CHANGELOG.md`, then
push the tag `x.y`. The release fails unless the program's version, the tag and
the newest changelog section agree.

## Credits

FUJIEXP is by Rich Stephens. It is based on CoCo SDC Explorer by Guillaume
Major, which was based on SideKick by Luis Antoniosi.
