# Changelog

## [Unreleased]

## [1.2] 2026-12-23

- Shows every file in a folder; disk and tape actions only apply to images
- Recognizes `.DMK` disk images and lowercase extensions
- Previews and boots `.DMK` disks that need the Fujiversal cartridge's `DRIVE OFF` path
- Mounting a file in a slot that already holds it moves it to the new slot
- A slot in use asks before it is replaced

## [1.1] 2026-12-17

- Mounts every assigned drive slot on exit and before a launch, so the disk in a slot is the one listed
- Fixed: a slot could stay unmounted after exit, with another disk left in it
- Drive slot list no longer marks slots as not mounted
- Folders page 300 files at a time, down from 400, to make room for the folder counts
- The folder and disk status lines count folders and files
- Only `.BIN` and `.BAS` files can be run

## [1.0] 2026-12-14

- Browse the FujiNet's hosts, and run a program or boot a disk with one key
- Previews of the programs on a disk or tape image before you run anything
- Boots OS-9 disks, and cartridge ROMs on the Fujiversal cartridge
- `DRIVE OFF` launches for games that need them, on the Fujiversal cartridge
- Mounts images in drive slots 0-3, and shows and ejects what they hold
- Large folders, 400 files at a time
- File sizes and dates, sorted program lists, and jumping to a name by typing it
- Joystick control
- Reopens the last folder at startup
