#ifndef FUJI_H
#define FUJI_H

#include <fujinet-fuji.h>

#define HOST_COUNT    8
#define SLOT_COUNT    4
#define PREVIEW_SLOT  3
#define EMPTY_SLOT    0xFF
#define PATH_SIZE     256
#define NAME_WIDTH    14
#define MAX_ENTRIES   300
#define MAX_DETAILS   11      /* the rows on the screen */
#define MAX_FILES     72
#define NO_MARK       0xFFFF

enum EntryType { ENTRY_UP, ENTRY_DIR, ENTRY_DSK, ENTRY_CAS, ENTRY_ROM, ENTRY_OTHER };

/* name is uppercase, cut to what a pane can show, and not terminated if full.
 * A full one may have been cut. */
typedef struct
{
  char name[NAME_WIDTH];
  word where;       /* position in the directory, with the type in the top bits */
} Entry;

#define TYPE_SHIFT    13
#define MAX_POSITION  0x1FFF
#define MAX_PAGES     (MAX_POSITION / (MAX_ENTRIES - 1) + 2)

typedef struct
{
  word kilobytes;
  word date;        /* YYYYYYYMMMMDDDDD, years since 1970 */
} Detail;

enum FileType { FILE_BASIC, FILE_DATA, FILE_ML, FILE_TEXT };
enum DateField { DATE_MONTH_SHIFT = 5, DATE_YEAR_SHIFT = 9, DATE_DAY_MASK = 31, DATE_MONTH_MASK = 15 };

typedef struct
{
  char name[8];
  char ext[3];
  byte type;
  byte ascii;
  byte unused[3];
} File;

enum ListResult { LIST_OK, LIST_FULL, LIST_FAILED };

extern HostSlot hosts[HOST_COUNT];
extern byte host;
extern char path[PATH_SIZE];     /* current directory, ending in '/' */
extern char full_name[PATH_SIZE];

#define NAME_IS_FULL(name) ((name)[NAME_WIDTH - 1] != '\0')

extern Entry entries[MAX_ENTRIES];
extern word entry_count;
extern byte page;            /* which MAX_ENTRIES of the directory entries[] holds */

extern File *files;
extern byte file_count;
extern DeviceSlot slots[SLOT_COUNT];
extern word marks[SLOT_COUNT];   /* entry holding what each slot has, or NO_MARK */

extern bool disk_is_os9, disk_boots, disk_needs_cart, is_fujiversal, dir_unreadable;

bool fuji_load_slots(void);
bool fuji_read_slots(void);
char *fuji_slot_path(byte slot);
char fuji_mark_of(word entry);
void fuji_eject(byte slot);
byte fuji_mount_slots(void);
bool fuji_mount_host(byte new_host);
void fuji_short_name(char *to, const char *name);
byte fuji_type_of(word entry);
byte fuji_list_directory(void);
void fuji_read_details(word first);
const Detail *fuji_detail_of(word entry);
bool fuji_get_full_name(const Entry *entry);
bool fuji_mount(byte slot, byte mode);
bool fuji_preview(void);
void fuji_sort_files(void);
void fuji_restore_preview_slot(void);

#endif /* FUJI_H */
