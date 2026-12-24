#include "fuji.h"
#include <coco.h>

#define SECTOR        256
#define BOOT_TRACK    34
#define BOOT_SECTORS  18
#define DIR_TRACK     17
#define DIR_FIRST     3
#define DIR_SECTORS   9
#define DIR_ENTRY     32

enum DirField { DE_NAME_LEN = 11, DE_ASCII = 12, DE_GRANULE = 13, DE_END = 0xFF, DE_ASCII_ON = 0xFF };
enum Os9Field { OS9_TOT = 0, OS9_TKS = 3, OS9_FMT = 0x10, OS9_SPT = 0x11 };

#define BLOCK_PAGES       8
#define BLOCK_MODE        0xC0
#define BLOCK_HEADER      4
#define GROUP_HEADER      5
#define GROUP_LAST        0x80
#define ENTRY_HEADER      8
#define ENTRY_IS_DIR      0x80

/* IDNUM in HDB-DOS and FUJIDOS: the slot that DSKCON reads, as set by DRIVE# */
#define DOS_SLOT      (*(byte *) 0x0151)

/* HDFLAG: DSKCON uses the floppy controller for drives below this, as set by DRIVE OFF */
#define DOS_FLOPPIES  (*(byte *) 0x014E)
#define MAX_GRANULES  80     /* 40 tracks; 68 on 35 */
#define FLOPPY_SLOT   0      /* the floppy path reads drive 0, which is slot 0 */
#define FLOPPY_DRIVES 4      /* what DRIVE OFF stores in DOS_FLOPPIES */

#define DSKCON_VARS   ((DskconVars *) 0x00EA)

#define BECKER_STATUS (*(byte *) 0xFF41)
#define CART_STATUS   0x40   /* set by the fujiversal whenever no ROM is loading */
#define CART_PROBE    (*(byte *) 0xFF43)
#define PROBE_MASK    0x60

#define DOS_ROM       ((const byte *) 0xC000)
#define DOS_ROM_END   ((const byte *) 0xDFF0)

enum DskconOp { DSKCON_READ = 2 };

typedef struct
{
  byte operation;
  byte drive;
  byte track;
  byte sector;
  byte *buffer;
  byte status;
} DskconVars;

enum DriveWireOp { OP_NOP = 0x00, OP_TIME = 0x23 };

byte dwread(byte *s, int l);
byte dwwrite(byte *s, int l);

HostSlot hosts[HOST_COUNT];
byte host;
char path[PATH_SIZE];
char full_name[PATH_SIZE];

Entry entries[MAX_ENTRIES];
word entry_count;
byte page;
static word page_starts[MAX_PAGES];

File *files;
byte file_count;
bool disk_is_os9, disk_boots, disk_needs_cart, is_fujiversal, dir_unreadable;

DeviceSlot slots[SLOT_COUNT];
word marks[SLOT_COUNT];

/* What each slot holds, split for matching against a listing */
typedef struct
{
  word dir_check, name_check;
  char name[NAME_WIDTH];        /* as in Entry */
} SlotFile;

static SlotFile slot_files[SLOT_COUNT];
static char full_path[PATH_SIZE];
static char saved_path[PATH_SIZE];   /* what PREVIEW_SLOT held before a preview */
static bool previewing;

static Detail shown[MAX_DETAILS];
static word shown_first, shown_count;
static byte buffer[DIR_SECTORS * SECTOR];

/* The status poll in a Becker port DOS's DWRead */
static const byte becker_poll[] = { 0xF6, 0xFF, 0x41, 0xC5, 0x02 };

/* The read command in NitrOS-9's DriveWire boot module, LDA #OP_READEX and LDB WhichDrv,PCR */
static const byte drivewire_read[] = { 0x86, 0xD2, 0xE6, 0x8D };

static bool has_becker;

static bool contains(const byte *p, const byte *end, const byte *code, byte len)
{
  for (; p < end; p++)
    if (*p == *code && !memcmp(p, code, len))
      return true;
  return false;
}

/* Either the status bit, in cart firmware since 2026-06-07, or $FF43 reading back bits of the
 * last byte sent, since 2026-12-11 */
static bool detect_fujiversal(void)
{
  byte op, nop_bits, time_bits;
  byte reply[6];

  has_becker = contains(DOS_ROM, DOS_ROM_END, becker_poll, sizeof(becker_poll));
  if (!has_becker)
    return false;
  if (BECKER_STATUS & CART_STATUS)
    return true;
  op = OP_NOP;
  dwwrite(&op, 1);
  nop_bits = CART_PROBE;
  op = OP_TIME;
  dwwrite(&op, 1);
  time_bits = CART_PROBE;
  dwread(reply, sizeof(reply));
  return !nop_bits && time_bits == (OP_TIME & PROBE_MASK);
}

bool fuji_load_slots(void)
{
  is_fujiversal = detect_fujiversal();
  return fuji_get_host_slots(hosts, HOST_COUNT) && fuji_read_slots();
}

static word checksum(const char *s, word len)
{
  word sum = 0;

  while (len--)
    sum = (sum << 1 | sum >> 15) + (byte) toupper(*s++);
  return sum;
}

/* Puts NAME_WIDTH characters of name in to, as in Entry */
void fuji_short_name(char *to, const char *name)
{
  byte i;

  for (i = 0; i < NAME_WIDTH; i++)
    *to++ = *name ? (char) toupper(*name++) : '\0';
}

static void remember_slot(byte slot, const char *p)
{
  SlotFile *sf = &slot_files[slot];
  const char *name;

  if (*p == '/')
    p++;
  name = strrchr(p, '/');
  name = name ? name + 1 : p;
  sf->dir_check = checksum(p, (word) (name - p));
  sf->name_check = checksum(name, strlen(name));
  fuji_short_name(sf->name, name);
}

/* Where fuji_read_slots() leaves a slot's path, until a listing or preview */
char *fuji_slot_path(byte slot)
{
  return (char *) buffer + (word) slot * PATH_SIZE;
}

bool fuji_read_slots(void)
{
  byte slot;
  char *p;

  fuji_restore_preview_slot();
  if (!fuji_get_device_slots(slots, SLOT_COUNT))
    return false;
  for (slot = 0; slot < SLOT_COUNT; slot++)
  {
    p = fuji_slot_path(slot);
    if (slots[slot].hostSlot >= HOST_COUNT || !fuji_get_device_filename(slot, p))
      *p = '\0';
    remember_slot(slot, p);
  }
  strcpy(saved_path, fuji_slot_path(PREVIEW_SLOT));
  return true;
}

/* Finds the entries that the slots hold. Only a full name needs a look at the host. */
static void find_marks(void)
{
  word dir = checksum(path + 1, strlen(path + 1));
  const SlotFile *sf;
  byte slot;
  word i;

  for (slot = 0; slot < SLOT_COUNT; slot++)
  {
    sf = &slot_files[slot];
    marks[slot] = NO_MARK;
    if (slots[slot].hostSlot != host || sf->dir_check != dir)
      continue;
    for (i = 1; i < entry_count; i++)
      if (!memcmp(entries[i].name, sf->name, NAME_WIDTH)
          && (!NAME_IS_FULL(sf->name) || (fuji_get_full_name(&entries[i])
                                          && checksum(full_name, strlen(full_name)) == sf->name_check)))
      {
        marks[slot] = i;
        break;
      }
  }
}

/* The first slot holding the entry, as a digit, or 0 */
char fuji_mark_of(word entry)
{
  byte slot;

  for (slot = 0; slot < SLOT_COUNT; slot++)
    if (marks[slot] == entry)
      return '0' + (char) slot;
  return '\0';
}

void fuji_eject(byte slot)
{
  fuji_unmount_disk_image(slot);
  slots[slot].hostSlot = EMPTY_SLOT;
  marks[slot] = NO_MARK;
}

/* Remounts every assigned slot, so what is mounted is what is listed.
 * Returns the first slot that failed, or EMPTY_SLOT. */
byte fuji_mount_slots(void)
{
  byte slot;
  byte failed = EMPTY_SLOT;
  const DeviceSlot *d;

  if (!fuji_get_device_slots(slots, SLOT_COUNT))
    return failed;
  for (slot = 0; slot < SLOT_COUNT; slot++)
  {
    d = &slots[slot];
    if (d->hostSlot >= HOST_COUNT || !d->file[0])
      continue;
    fuji_mount_host_slot(d->hostSlot);
    if (!fuji_mount_disk_image(slot, d->mode & (FUJI_DISK_MODE_READ | FUJI_DISK_MODE_WRITE))
        && failed == EMPTY_SLOT)
      failed = slot;
  }
  return failed;
}

bool fuji_mount_host(byte new_host)
{
  if (!hosts[new_host][0] || !fuji_mount_host_slot(new_host))
    return false;
  host = new_host;
  return true;
}

static byte type_of(const char *name)
{
  const char *ext = strrchr(name, '.');

  if (!ext)
    return ENTRY_OTHER;
  if (!stricmp(ext, ".DSK") || !stricmp(ext, ".VHD") || !stricmp(ext, ".DMK"))
    return ENTRY_DSK;
  if (!stricmp(ext, ".CAS"))
    return ENTRY_CAS;
  if (!stricmp(ext, ".CCC") || !stricmp(ext, ".ROM"))
    return ENTRY_ROM;
  return ENTRY_OTHER;
}

static bool add_entry(const byte *details, word position)
{
  const char *name = (const char *) details + ENTRY_HEADER;
  Entry *e = &entries[entry_count];
  byte type = details[1] & ENTRY_IS_DIR ? ENTRY_DIR : type_of(name);

  if (name[0] == '.' || position > MAX_POSITION)
    return true;
  if (entry_count == MAX_ENTRIES)
  {
    page_starts[page + 1] = position;
    return false;
  }

  e->where = ((word) type << TYPE_SHIFT) | position;
  fuji_short_name(e->name, name);
  entry_count++;
  return true;
}

static word position_of(const Entry *e)
{
  return e->where & MAX_POSITION;
}

byte fuji_type_of(word entry)
{
  return (byte) (entries[entry].where >> TYPE_SHIFT);
}

static bool add_detail(const byte *details, word position)
{
  Detail *d = &shown[shown_count];

  if (position != position_of(&entries[shown_first + shown_count]))
    return true;
  d->date = ((word) details[0] << DATE_YEAR_SHIFT) | ((word) (details[1] & 0x0F) << DATE_MONTH_SHIFT) | (details[2] >> 3);
  d->kilobytes = ((word) details[6] << 6) | (details[5] >> 2);
  if (details[4] || (details[5] & 3))
    d->kilobytes++;
  shown_count++;
  return shown_count < MAX_DETAILS && shown_first + shown_count < entry_count;
}

static bool open_at(word position)
{
  strcpy(full_path, path);
  full_path[strlen(path) + 1] = '\0';    /* an empty filter */
  return fuji_open_directory(host, full_path)
    && (!position || fuji_set_directory_position(position));
}

/* Passes each name in path on host to handle(), from position on, until it returns false.
 * Blocks come as one group per name, so a group that didn't fit is only ever one name. */
static byte walk_directory(word position, bool (*handle)(const byte *details, word position))
{
  const byte *group;
  byte groups;
  bool last = !open_at(position);
  byte result = last ? LIST_FAILED : LIST_OK;

  files = NULL;
  while (!last)
  {
    if (!FUJICALL_A1_A2_RV(FUJICMD_READ_DIR_ENTRY, BLOCK_PAGES, BLOCK_MODE | 1,
                           buffer, BLOCK_PAGES * SECTOR)
        || buffer[0] != 'M' || buffer[1] != 'F')
    {
      result = LIST_FAILED;
      break;
    }

    group = buffer + BLOCK_HEADER;
    for (groups = buffer[3]; groups; groups--)
    {
      last = (group[0] & GROUP_LAST) != 0;
      if (!group[1])
        break;
      if (!(*handle)(group + GROUP_HEADER, position))
      {
        last = true;
        result = LIST_FULL;
        break;
      }
      position++;
      group += GROUP_HEADER + group[2] + ((word) group[3] << 8);
    }

    /* The firmware counts a last group that it then had no room to send */
    if (groups && !last && !fuji_set_directory_position(position))
    {
      result = LIST_FAILED;
      break;
    }
  }
  fuji_close_directory();
  return result;
}

/* Fills entries[] with one page, leaving out what can't be opened */
byte fuji_list_directory(void)
{
  byte result;

  memset(&entries[0], 0, sizeof(Entry));
  strcpy(entries[0].name, "..");
  entry_count = 1;
  shown_count = 0;
  result = walk_directory(page ? page_starts[page] : 0U, add_entry);
  find_marks();
  return result;
}

/* Gets the sizes and dates of a screen of entries. Takes the place of any preview. */
void fuji_read_details(word first)
{
  shown_first = first ? first : 1U;
  shown_count = 0;
  if (shown_first < entry_count)
    walk_directory(position_of(&entries[shown_first]), add_detail);
}

const Detail *fuji_detail_of(word entry)
{
  entry -= shown_first;
  if (entry >= shown_count)
    return NULL;
  return &shown[entry];
}

/* Puts the name in full_name */
bool fuji_get_full_name(const Entry *entry)
{
  bool ok;

  ok = open_at(position_of(entry)) && fuji_read_directory(255, 0, full_name);
  fuji_close_directory();
  return ok && full_name[0] != FUJI_DIR_EOF;
}

static bool mount_path(byte slot, byte mode)
{
  return fuji_set_device_filename(mode, host, slot, full_path)
    && fuji_mount_disk_image(slot, mode);
}

/* Mounts full_name. The preview slot keeps it from then on. */
bool fuji_mount(byte slot, byte mode)
{
  if (strlen(path) + strlen(full_name) >= PATH_SIZE)
    return false;
  strcpy(full_path, path);
  strcat(full_path, full_name);
  /* Try it in the preview slot first, so a refusal leaves the real slot alone */
  if (slot == PREVIEW_SLOT || mode == FUJI_DISK_MODE_WRITE)
  {
    previewing = true;
    if (!mount_path(PREVIEW_SLOT, mode))
    {
      fuji_restore_preview_slot();
      return false;
    }
    if (slot != PREVIEW_SLOT)
      fuji_restore_preview_slot();
  }
  if (slot == PREVIEW_SLOT)
  {
    previewing = false;
    strcpy(saved_path, full_path);
  }
  else if (!mount_path(slot, mode))
    return false;
  slots[slot].hostSlot = host;
  slots[slot].mode = mode | FUJI_DISK_MODE_MOUNTED;
  remember_slot(slot, full_path);
  return true;
}

void fuji_restore_preview_slot(void)
{
  DeviceSlot *was = &slots[PREVIEW_SLOT];
  byte mode = was->mode & (FUJI_DISK_MODE_READ | FUJI_DISK_MODE_WRITE);

  if (!previewing)
    return;
  previewing = false;
  fuji_unmount_disk_image(PREVIEW_SLOT);
  if (was->hostSlot >= HOST_COUNT)
    return;
  fuji_set_device_filename(mode, was->hostSlot, PREVIEW_SLOT, saved_path);
  if (was->mode & FUJI_DISK_MODE_MOUNTED)
    fuji_mount_disk_image(PREVIEW_SLOT, mode);
}

/* CMOC's readDiskSector() does this, but brings 2K of file functions with it */
static byte read_floppies;

static bool read_sector(byte track, byte sector, byte *buf)
{
  byte slot = DOS_SLOT;
  byte floppies = DOS_FLOPPIES;

  DSKCON_VARS->operation = DSKCON_READ;
  DSKCON_VARS->drive = 0;
  DSKCON_VARS->track = track;
  DSKCON_VARS->sector = sector;
  DSKCON_VARS->buffer = buf;
  DOS_SLOT = read_floppies ? FLOPPY_SLOT : PREVIEW_SLOT;
  DOS_FLOPPIES = read_floppies;
  asm
  {
    pshs u,y
    jsr  [$C004]
    puls y,u
  }
  DOS_SLOT = slot;
  DOS_FLOPPIES = floppies;
  return !DSKCON_VARS->status;
}

static bool sane_name(const byte *name)
{
  byte i;

  for (i = 0; i < DE_NAME_LEN; i++)
    if (name[i] < ' ' || name[i] > 'z')
      return false;
  return true;
}

/* An OS-9 disk that goes on reading over DriveWire has to use the same port as the DOS. Any other
 * needs the fujiversal's floppy controller. Sectors pass through buffer two at a time. */
static void check_boot_track(void)
{
  byte sector;
  bool over_drivewire = false, over_becker = false;

  for (sector = 1; sector <= BOOT_SECTORS; sector++)
  {
    memcpy(buffer, buffer + SECTOR, SECTOR);
    if (!read_sector(BOOT_TRACK, sector, buffer + SECTOR))
      break;
    if (contains(buffer, buffer + SECTOR, drivewire_read, sizeof(drivewire_read)))
      over_drivewire = true;
    if (contains(buffer, buffer + SECTOR, becker_poll, sizeof(becker_poll)))
      over_becker = true;
  }
  disk_boots = over_drivewire ? over_becker == has_becker : is_fujiversal;
  disk_needs_cart = !disk_boots && (!over_drivewire || over_becker);
}

static bool read_directory(void);

static bool is_dmk(void)
{
  const char *ext = strrchr(full_name, '.');

  return ext && !stricmp(ext, ".DMK");
}

static bool read_boot_track(void)
{
  return read_sector(BOOT_TRACK, 1, buffer) && buffer[0] == 'O' && buffer[1] == 'S';
}

/* Mounts the preview in FLOPPY_SLOT, runs read through the floppy path, then puts that slot back */
static bool with_floppy(bool (*read)(void))
{
  DeviceSlot was = slots[FLOPPY_SLOT];
  char saved[PATH_SIZE];
  bool ok = false;

  saved[0] = '\0';
  if (was.hostSlot < HOST_COUNT && !fuji_get_device_filename(FLOPPY_SLOT, saved))
    return false;
  if (fuji_set_device_filename(FUJI_DISK_MODE_READ, host, FLOPPY_SLOT, full_path)
      && fuji_mount_disk_image(FLOPPY_SLOT, FUJI_DISK_MODE_READ))
  {
    read_floppies = FLOPPY_DRIVES;
    ok = read();
    read_floppies = 0;
  }
  fuji_unmount_disk_image(FLOPPY_SLOT);
  if (was.hostSlot < HOST_COUNT)
  {
    byte mode = was.mode & (FUJI_DISK_MODE_READ | FUJI_DISK_MODE_WRITE);

    fuji_set_device_filename(mode, was.hostSlot, FLOPPY_SLOT, saved);
    if (was.mode & FUJI_DISK_MODE_MOUNTED)
      fuji_mount_disk_image(FLOPPY_SLOT, mode);
  }
  fuji_get_device_slots(slots, SLOT_COUNT);
  return ok;
}

/* Reads the directory into files; on a bad read or name, leaves no files and returns false */
static bool read_directory(void)
{
  const byte *d;
  byte i;

  file_count = 0;
  for (i = 0; i < DIR_SECTORS; i++)
    if (!read_sector(DIR_TRACK, DIR_FIRST + i, buffer + (word) i * SECTOR))
      return false;

  for (d = buffer, i = 0; i < MAX_FILES && *d != DE_END; i++, d += DIR_ENTRY)
  {
    if (!*d)
      continue;
    if (!sane_name(d) || (d[DE_ASCII] && d[DE_ASCII] != DE_ASCII_ON) || d[DE_GRANULE] >= MAX_GRANULES)
    {
      file_count = 0;
      return false;
    }
    memmove(&files[file_count], d, sizeof(File));
    /* What DOS runs when there's no boot track */
    if (!memcmp(files[file_count].name, "AUTOEXECBAS", DE_NAME_LEN) && files[file_count].type != FILE_ML)
      disk_boots = true;
    file_count++;
  }
  return true;
}

bool fuji_preview(void)
{
  bool two_sided, has_boot_track;

  files = NULL;
  file_count = 0;
  disk_is_os9 = disk_boots = disk_needs_cart = dir_unreadable = false;

  if (strlen(path) + strlen(full_name) >= PATH_SIZE)
    return false;
  strcpy(full_path, path);
  strcat(full_path, full_name);
  previewing = true;
  if (!mount_path(PREVIEW_SLOT, FUJI_DISK_MODE_READ))
    return false;

  if (!read_sector(0, 1, buffer))
    return false;
  /* DD.TKS and DD.SPT are both 18, on a disk of up to 128MB (DD.TOT) */
  disk_is_os9 = buffer[OS9_TOT] < 8 && buffer[OS9_TKS] == 18 && !buffer[OS9_SPT] && buffer[OS9_SPT + 1] == 18;
  /* Only the fujiversal's floppy controller can boot a double-sided disk (DD.FMT bit 0) */
  two_sided = disk_is_os9 && (buffer[OS9_FMT] & 1);
  has_boot_track = read_sector(two_sided ? BOOT_TRACK * 2 : BOOT_TRACK, 1, buffer)
    && buffer[0] == 'O' && buffer[1] == 'S';
  if (!has_boot_track && is_dmk() && is_fujiversal)
    has_boot_track = with_floppy(read_boot_track);
  if (has_boot_track)
  {
    disk_boots = !two_sided || is_fujiversal;
    disk_needs_cart = !disk_boots;
    if (disk_is_os9 && !two_sided)
      check_boot_track();
  }

  files = (File *) buffer;
  if (disk_is_os9)
    return true;
  dir_unreadable = !read_directory();
  if ((dir_unreadable || !file_count) && is_dmk() && is_fujiversal)
    dir_unreadable = !with_floppy(read_directory);
  return true;
}

/* Not qsort(): CMOC's recurses once per item when the list is already sorted */
void fuji_sort_files(void)
{
  File moving;
  byte i, to;

  for (i = 1; i < file_count; i++)
  {
    for (to = i; to && memcmp(&files[i], &files[to - 1], DE_NAME_LEN) < 0; to--)
      ;
    if (to == i)
      continue;
    memcpy(&moving, &files[i], sizeof(File));
    memmove(&files[to + 1], &files[to], (word) (i - to) * sizeof(File));
    memcpy(&files[to], &moving, sizeof(File));
  }
}
