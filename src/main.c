#include "fuji.h"
#include "help.h"
#include "input.h"
#include "launch.h"
#include "screen.h"
#include "session.h"

#define TITLE          " FUJIEXP " VERSION
#define PREVIEW_DELAY  20     /* ticks the cursor rests before each of these */
#define SCROLL_DELAY   45
#define SCROLL_STEP    12
#define SCROLL_PAUSE   4      /* steps held at each end */
#define JUMP_MAX       8
#define JUMP_TIMEOUT   60
#define DIR_HOSTS_NAME "HOSTS"
#define FAILURE_TICKS  90
#define SLOT_ROW       3
#define SLOT_DETAIL_ROW 8
#define SLOT_PATH_ROWS 4

enum PreviewState { PREVIEW_NONE, PREVIEW_READY, PREVIEW_FAILED };

typedef struct
{
  word selected, top, count;
} List;

static const Pane wide_pane = { 1, 30, DIR_HOSTS_NAME };
static const Pane extended_pane = { 1, 30, "FILES" };
static const Pane left_pane = { 1, 14, "FILES" };
static const Pane right_pane = { 17, 14, "FILES" };

static List left, right;
static bool more_pages;       /* below this one */
static bool at_hosts, focus_right;
static byte preview_state;
static bool have_full_name;
static word details_for;      /* the top row they were read for */

static char jump[JUMP_MAX + 1];
static byte jump_len;
static word last_key_at;

static word scroll_at;
static byte scroll_offset, scroll_hold;
static bool scroll_back, scroll_stopped;

static byte left_type(void)
{
  return fuji_type_of(left.selected);
}

/* Whether the cursor is on a disk or a tape */
static bool on_image(void)
{
  byte type = left_type();

  return !at_hosts && (type == ENTRY_DSK || type == ENTRY_CAS);
}

static bool is_extended(void)
{
  return session.extended && !focus_right && !at_hosts;
}

static const Pane *current_left_pane(void)
{
  return at_hosts ? &wide_pane : is_extended() ? &extended_pane : &left_pane;
}

/* Writes the digits right to left, ending just before end (printf takes 1.4K) */
static void put_number(char *end, word number, byte min_digits)
{
  for (; number || min_digits; number /= 10)
  {
    *--end = '0' + (char) (number % 10);
    if (min_digits)
      min_digits--;
  }
}

static void format_left_row(word i, char *row)
{
  const Entry *e = &entries[i];
  const Detail *d;
  byte len;

  if (at_hosts)
  {
    row[0] = '1' + (char) i;
    row[1] = ' ';
    strncpy(row + 2, hosts[i][0] ? (const char *) hosts[i] : "(EMPTY)", 28);
    row[30] = '\0';
    return;
  }

  memset(row, ' ', 30);
  row[30] = '\0';
  for (len = 0; len < NAME_WIDTH && e->name[len]; len++)
    row[len] = e->name[len];
  if (fuji_type_of(i) == ENTRY_DIR)
    row[len < NAME_WIDTH ? len : NAME_WIDTH - 1] = '/';
  if (!is_extended() || !(d = fuji_detail_of(i)))
    return;
  if (fuji_type_of(i) == ENTRY_DIR)
    memcpy(row + 16, "<DIR>", 5);
  else
  {
    put_number(row + 20, d->kilobytes, 1);
    row[20] = 'K';
  }
  put_number(row + 24, ((d->date >> DATE_YEAR_SHIFT) + 70) % 100, 2);
  row[24] = '-';
  put_number(row + 27, (d->date >> DATE_MONTH_SHIFT) & DATE_MONTH_MASK, 2);
  row[27] = '-';
  put_number(row + 30, d->date & DATE_DAY_MASK, 2);
}

static void format_right_row(word i, char *row)
{
  const File *f = &files[i];

  memcpy(row, f->name, 8);
  row[8] = '.';
  memcpy(row + 9, f->ext, 3);
  row[12] = ' ';
  row[13] = f->type <= FILE_TEXT ? "BDMT"[f->type] : '?';
  row[14] = '\0';
}

static void draw_row(bool in_right, word i)
{
  const List *list = in_right ? &right : &left;
  const Pane *pane = in_right ? &right_pane : current_left_pane();
  char row[32];
  bool selected = i == list->selected && (!in_right || focus_right);

  if (i >= list->count)
    row[0] = '\0';
  else if (in_right)
    format_right_row(i, row);
  else
    format_left_row(i, row);
  draw_text(pane->x, (byte) (i - list->top) + LIST_ROW, row, pane->width,
            selected && i < list->count);
  if (!in_right && !at_hosts)
    draw_mark(pane->x + pane->width, (byte) (i - list->top) + LIST_ROW,
              i < list->count ? fuji_mark_of(i) : '\0');
}

/* Arrows in the border for what is above or below the screen */
static void draw_more(bool in_right)
{
  const List *list = in_right ? &right : &left;
  const Pane *pane = in_right ? &right_pane : current_left_pane();
  byte x = pane->x + pane->width - 1;

  draw_mark(x, LIST_ROW - 1, list->top || (!in_right && page) ? '^' : '\0');
  draw_mark(x, LIST_ROW + LIST_ROWS,
            list->top + LIST_ROWS < list->count || (!in_right && more_pages) ? 'V' : '\0');
}

static void draw_list(bool in_right)
{
  word top = in_right ? right.top : left.top;
  byte i;

  for (i = 0; i < LIST_ROWS; i++)
    draw_row(in_right, top + i);
  draw_more(in_right);
}

static void draw_programs(void)
{
  byte type = left_type();

  if (at_hosts || is_extended())
    return;
  draw_more(true);
  if (preview_state == PREVIEW_FAILED)
    pane_message(&right_pane, " CAN'T READ", type == ENTRY_CAS ? " THIS TAPE" : " THIS DISK");
  else if (preview_state == PREVIEW_READY)
  {
    if (file_count)
      draw_list(true);
    else if (disk_is_os9)
      pane_message(&right_pane, disk_needs_cart ? "  NEEDS THE" : "  OS-9 DISK",
                   disk_boots ? " ENTER=BOOT" : disk_needs_cart ? " FUJIVERSAL" : "  NO BOOT");
    else if (disk_boots)
      pane_message(&right_pane, " ENTER=BOOT", "");
    else if (dir_unreadable)
      pane_message(&right_pane, " CAN'T READ", " THIS DISK");
    else
      pane_message(&right_pane, "   NO FILES", "");
  }
  else if (type == ENTRY_CAS)
    pane_message(&right_pane, " TAPE IMAGE", " RIGHT=OPEN");
  else if (type == ENTRY_ROM)
    pane_message(&right_pane, " CARTRIDGE", " ENTER=BOOT");
  else
    clear_pane(&right_pane);
}

/* Writes count then suffix at line */
static void count_line(char *line, word count, const char *suffix)
{
  char digits[6];
  byte n = 0;

  do
  {
    digits[n++] = '0' + (char) (count % 10);
    count /= 10;
  } while (count);
  while (n)
    *line++ = digits[--n];
  strcpy(line, suffix);
}

static void draw_status(void)
{
  char line[SCREEN_WIDTH + 1];
  word folders = 0, files = 0, i;
  byte type;

  if (at_hosts)
    status("ENTER=OPEN  SHIFT-H=HELP");
  else if (!focus_right && preview_state == PREVIEW_READY && disk_boots && file_count)
    status("ENTER=BOOT  RIGHT=FILES");
  else if (focus_right)
  {
    count_line(line, file_count, " FILES");
    status(line);
  }
  else
  {
    for (i = 0; i < entry_count; i++)
    {
      type = fuji_type_of(i);
      if (type == ENTRY_DIR)
        folders++;
      else if (type != ENTRY_UP)
        files++;
    }
    count_line(line, folders, " FOLDERS, ");
    count_line(line + strlen(line), files, more_pages ? "+ FILES" : " FILES");
    status(line);
  }
}

static void draw_location(void)
{
  char line[SCREEN_WIDTH + 1];
  word len;

  if (at_hosts)
  {
    draw_text(0, 1, "CHOOSE A HOST", SCREEN_WIDTH, false);
    return;
  }
  strncpy(line, (const char *) hosts[host], SCREEN_WIDTH);
  line[SCREEN_WIDTH] = '\0';
  len = strlen(line);
  if (len + strlen(path) <= SCREEN_WIDTH)
    strcat(line, path);
  else if (strlen(path) <= SCREEN_WIDTH)
    strcpy(line, path);
  else
    strcpy(line, path + strlen(path) - SCREEN_WIDTH);
  draw_text(0, 1, line, SCREEN_WIDTH, false);
}

static void draw_screen(void)
{
  draw_text(0, 0, TITLE, SCREEN_WIDTH, true);
  draw_location();
  draw_pane(current_left_pane(), !focus_right);
  if (!at_hosts && !is_extended())
    draw_pane(&right_pane, focus_right);
  draw_list(false);
  draw_programs();
  draw_status();
}

static void reset_scroll(void)
{
  scroll_offset = 0;
  scroll_hold = SCROLL_PAUSE;
  scroll_back = scroll_stopped = false;
  scroll_at = getTimer();
}

/* A new choice on the left drops what was known about the old one */
static void selection_changed(void)
{
  have_full_name = false;
  preview_state = PREVIEW_NONE;
  file_count = 0;
  right.selected = right.top = right.count = 0;
  reset_scroll();
}

static void move_to(bool in_right, word selected)
{
  List *list = in_right ? &right : &left;
  word old = list->selected;
  word old_top = list->top;
  bool had_preview = preview_state != PREVIEW_NONE;
  byte old_type = fuji_type_of(old);

  if (!list->count)
    return;
  list->selected = selected;
  if (selected < list->top)
    list->top = selected;
  else if (selected >= list->top + LIST_ROWS)
    list->top = selected - LIST_ROWS + 1;

  if (!in_right && selected != old)
    selection_changed();
  if (list->top != old_top)
    draw_list(in_right);
  else
  {
    draw_row(in_right, old);
    draw_row(in_right, selected);
  }
  if (!in_right && !at_hosts
      && (had_preview || fuji_type_of(selected) != old_type))
  {
    draw_programs();
    draw_status();
  }
}

static const char *name_at(word i)
{
  if (focus_right)
    return files[i].name;
  return at_hosts ? (const char *) hosts[i] : (const char *) entries[i].name;
}

static bool name_matches(word i)
{
  const char *name = name_at(i);
  byte n;

  for (n = 0; n < jump_len; n++)
    if (toupper(name[n]) != jump[n])
      return false;
  return true;
}

/* Typing the same letter again goes to the next name that starts with it */
static void jump_to_name(byte key)
{
  List *list = focus_right ? &right : &left;
  word i, tries;

  if (!list->count)
    return;
  if (at_hosts && key >= '1' && key <= '8')
  {
    move_to(false, key - '1');
    return;
  }
  if (getTimer() - last_key_at > JUMP_TIMEOUT)
    jump_len = 0;
  if (jump_len < JUMP_MAX && !(jump_len == 1 && jump[0] == key))
    jump[jump_len++] = key;

  i = list->selected;
  if (jump_len == 1)
    i++;
  for (tries = list->count; tries; tries--, i++)
  {
    if (i >= list->count)
      i = 0;
    if (name_matches(i))
    {
      move_to(focus_right, i);
      return;
    }
  }
}

static void show_hosts(word selected)
{
  at_hosts = true;
  focus_right = false;
  session.host = EMPTY_SLOT;
  page = 0;
  more_pages = false;
  left.count = HOST_COUNT;
  left.selected = selected;
  left.top = 0;
  selection_changed();
  draw_screen();
}

/* Draws the page in entries[] */
static void show_entries(word selected)
{
  at_hosts = focus_right = false;
  session.host = host;
  details_for = NO_MARK;
  left.count = entry_count;
  left.selected = selected;
  left.top = selected >= LIST_ROWS ? selected - LIST_ROWS / 2 : 0U;
  selection_changed();
  draw_screen();
}

static bool read_page(void)
{
  byte result;

  status("READING THE DIRECTORY...");
  result = fuji_list_directory();
  more_pages = result == LIST_FULL;
  return result != LIST_FAILED;
}

/* Lists path on host, with the cursor on the entry called select, if any page has it */
static bool open_directory(const char *select)
{
  word i;

  page = 0;
  for (;;)
  {
    if (!read_page())
      return false;
    if (!select)
      break;
    for (i = 0; i < entry_count; i++)
      if (!memcmp(entries[i].name, select, NAME_WIDTH))
      {
        show_entries(i);
        return true;
      }
    if (more_pages)
      page++;
    else
    {
      select = NULL;
      if (!page)
        break;
      page = 0;
    }
  }
  show_entries(0);
  return true;
}

static void open_host(byte slot)
{
  if (!hosts[slot][0])
    return;
  status("OPENING THE HOST...");
  strcpy(path, "/");
  if (!fuji_mount_host(slot) || !open_directory(NULL))
  {
    show_hosts(slot);
    status("CAN'T OPEN THAT HOST");
  }
}

static bool load_full_name(void)
{
  if (!have_full_name)
    have_full_name = fuji_get_full_name(&entries[left.selected]);
  if (!have_full_name)
    status("CAN'T READ THE NAME");
  return have_full_name;
}

static void reopen_failed(void)
{
  show_hosts(host);
  status("CAN'T READ THAT DIRECTORY");
}

/* DOWN at the end of a page, or UP at the top of one */
static void turn_page(byte key)
{
  bool down = key == KEY_DOWN || key == KEY_SHIFT_DOWN;

  if (down ? !more_pages : !page || (key != KEY_UP && key != KEY_SHIFT_UP))
    return;
  page += down ? 1 : -1;
  if (read_page())
    show_entries(down ? 1U : entry_count - 1);
  else
    reopen_failed();
}

static bool key_moves(byte key)
{
  List *list = focus_right ? &right : &left;
  word to = list->selected;
  word last = list->count - 1;

  if (!list->count)
    return false;
  switch (key)
  {
  case KEY_UP:
    if (to)
      to--;
    break;
  case KEY_DOWN:
    if (to < last)
      to++;
    break;
  case KEY_SHIFT_UP:
    if (to != list->top)
      to = list->top;
    else
      to = to > LIST_ROWS ? to - LIST_ROWS : 0U;
    break;
  case KEY_SHIFT_DOWN:
    to = list->top + LIST_ROWS - 1;
    if (to == list->selected)
      to += LIST_ROWS;
    if (to > last)
      to = last;
    break;
  case KEY_SHIFT_LEFT:
    to = 0;
    break;
  case KEY_SHIFT_RIGHT:
    to = last;
    break;
  default:
    return false;
  }
  if (to != list->selected)
    move_to(focus_right, to);
  else if (!focus_right && !at_hosts)
    turn_page(key);
  return true;
}

static void enter_directory(void)
{
  word len;

  if (!load_full_name())
    return;
  len = strlen(full_name);
  if (len && full_name[len - 1] == '/')
    full_name[--len] = '\0';
  if (strlen(path) + len + 2 > PATH_SIZE)
  {
    status("THAT PATH IS TOO LONG");
    return;
  }
  strcat(path, full_name);
  strcat(path, "/");
  if (!open_directory(NULL))
    reopen_failed();
}

static void leave_directory(void)
{
  char name[NAME_WIDTH];
  char *slash;

  if (!path[1])
  {
    show_hosts(host);
    return;
  }
  path[strlen(path) - 1] = '\0';
  slash = strrchr(path, '/') + 1;
  fuji_short_name(name, slash);
  *slash = '\0';
  if (!open_directory(name))
    reopen_failed();
}

static bool load_preview(void)
{
  if (preview_state != PREVIEW_NONE)
    return preview_state == PREVIEW_READY;
  if (!load_full_name())
  {
    preview_state = PREVIEW_FAILED;
    return false;
  }
  status(left_type() == ENTRY_CAS ? "READING THE TAPE..." : "READING THE DISK...");
  preview_state = fuji_preview() ? PREVIEW_READY : PREVIEW_FAILED;
  if (session.sort_files)
    fuji_sort_files();
  right.count = file_count;
  right.selected = right.top = 0;
  draw_programs();
  draw_status();
  return preview_state == PREVIEW_READY;
}

static void set_focus(bool to_right)
{
  if (focus_right == to_right)
    return;
  focus_right = to_right;
  jump_len = 0;
  draw_screen();
  reset_scroll();
}

/* Shows the slot number in place of the # */
static void slot_status(const char *text, byte slot)
{
  char line[SCREEN_WIDTH + 1];

  strcpy(line, text);
  *strchr(line, '#') = '0' + slot;
  status(line);
}

static void mount_slots(void)
{
  byte failed;
  word shown;

  status("MOUNTING THE SLOTS...");
  failed = fuji_mount_slots();
  if (failed == EMPTY_SLOT)
    return;
  slot_status("CAN'T MOUNT SLOT #", failed);
  shown = getTimer();
  while (getTimer() - shown < FAILURE_TICKS)
    ;
}

/* Puts the chosen disk in slot 0, ready to start something from it */
static bool mount_to_run(void)
{
  bool writable = shifted;

  memcpy(session.selected, entries[left.selected].name, NAME_WIDTH);
  session_save();
  status("MOUNTING...");
  fuji_restore_preview_slot();
  if (fuji_mount(0, writable ? FUJI_DISK_MODE_WRITE : FUJI_DISK_MODE_READ))
  {
    mount_slots();
    return true;
  }
  selection_changed();
  set_focus(false);
  draw_programs();
  if (left_type() == ENTRY_DSK)
    load_preview();
  status(writable ? "CAN'T OPEN THAT READ/WRITE" : "CAN'T MOUNT THAT IN SLOT 0");
  return false;
}

static void run_selected_file(void)
{
  File file;

  memcpy(&file, &files[right.selected], sizeof(File));
  if (memcmp(file.ext, "BIN", 3) && memcmp(file.ext, "BAS", 3))
  {
    status("THAT IS NOT A PROGRAM");
    return;
  }
  if (mount_to_run())
    run_file(&file);
}

static void open_disk(void)
{
  if (!load_preview())
    return;
  if (disk_boots)
  {
    if (mount_to_run())
      boot_disk();
  }
  else if (file_count)
  {
    set_focus(true);
    if (file_count == 1)
      run_selected_file();
  }
  else if (disk_needs_cart)
    status("THAT DISK NEEDS THE FUJIVERSAL");
  else
    status(disk_is_os9 ? "THAT OS-9 DISK DOESN'T BOOT" : "NO FILES ON THAT DISK");
}

static void open_rom(void)
{
  if (!is_fujiversal)
  {
    status("ROMS NEED THE FUJIVERSAL CART");
    return;
  }
  if (load_full_name() && mount_to_run())
    boot_rom();
}

static void enter_key(void)
{
  if (focus_right)
  {
    run_selected_file();
    return;
  }
  if (at_hosts)
  {
    open_host((byte) left.selected);
    return;
  }
  switch (left_type())
  {
  case ENTRY_UP:
    leave_directory();
    break;
  case ENTRY_DIR:
    enter_directory();
    break;
  case ENTRY_ROM:
    open_rom();
    break;
  case ENTRY_OTHER:
    status("THAT IS NOT A DISK");
    break;
  default:
    open_disk();
  }
}

static void drive_off_key(bool writable)
{
  if (!on_image())
    return;
  shifted = writable;     /* as if SHIFT-ENTER or ENTER */
  drive_off = true;
  enter_key();
  drive_off = false;
}

static bool slot_in_use(byte slot)
{
  return slots[slot].hostSlot < HOST_COUNT;
}

static void mount_key(byte slot)
{
  byte key, other;

  if (!on_image() || !load_full_name())
    return;
  if (slot_in_use(slot))
  {
    slot_status("SLOT #: IN USE. ENTER=REPLACE", slot);
    if (wait_key() != KEY_ENTER)
    {
      draw_status();
      return;
    }
  }
  slot_status("SLOT #: ENTER=READ ONLY W=WRITE", slot);
  key = wait_key();
  if (key == KEY_ENTER)
    key = 'R';
  if (key != 'R' && key != 'W')
  {
    draw_status();
    return;
  }
  status("MOUNTING...");
  if (fuji_mount(slot, key == 'W' ? FUJI_DISK_MODE_WRITE : FUJI_DISK_MODE_READ))
  {
    for (other = 0; other < SLOT_COUNT; other++)
      if (other != slot && marks[other] == left.selected)
        fuji_eject(other);
    marks[slot] = left.selected;
    draw_list(false);
    slot_status("MOUNTED IN SLOT #", slot);
  }
  else
    slot_status("CAN'T MOUNT THAT IN SLOT #", slot);
}

static void apply_video(void)
{
  if (!isCoCo3)
    return;
  if (session.video == VIDEO_RGB)
    rgb();
  else if (session.video == VIDEO_CMP)
    cmp();
}

static void shift_clear_key(void)
{
  if (at_hosts)
    return;
  if (!path[1])
  {
    leave_directory();
    return;
  }
  path[1] = '\0';
  if (!open_directory(NULL))
    reopen_failed();
}

static void refresh_key(void)
{
  char name[NAME_WIDTH];

  if (at_hosts)
    return;
  memcpy(name, entries[left.selected].name, NAME_WIDTH);
  fuji_read_slots();
  if (!open_directory(name))
    reopen_failed();
}

static void draw_slot(byte slot, bool selected)
{
  char row[SCREEN_WIDTH + 1];
  const char *p = fuji_slot_path(slot);
  const char *name = strrchr(p, '/');

  memset(row, ' ', SCREEN_WIDTH);
  row[SCREEN_WIDTH] = '\0';
  row[1] = '0' + (char) slot;
  if (slot_in_use(slot))
  {
    row[6] = '1' + (char) slots[slot].hostSlot;
    row[10] = 'R';
    row[11] = slots[slot].mode & FUJI_DISK_MODE_WRITE ? 'W' : 'O';
    strncpy(row + 15, name ? name + 1 : p, SCREEN_WIDTH - 15);
  }
  else
    strcpy(row + 15, "(EMPTY)");
  draw_text(0, SLOT_ROW + slot, row, SCREEN_WIDTH, selected);
}

/* The chosen slot's host and whole path, or the end of it */
static void draw_slot_detail(byte slot)
{
  const char *p = fuji_slot_path(slot);
  word len = strlen(p);
  byte i;

  if (!slot_in_use(slot))
    len = 0;
  else if (len > SLOT_PATH_ROWS * SCREEN_WIDTH)
  {
    p += len - SLOT_PATH_ROWS * SCREEN_WIDTH;
    len = SLOT_PATH_ROWS * SCREEN_WIDTH;
  }
  draw_text(0, SLOT_DETAIL_ROW, len ? (const char *) hosts[slots[slot].hostSlot] : "",
            SCREEN_WIDTH, false);
  for (i = 0; i < SLOT_PATH_ROWS; i++)
    draw_text(0, SLOT_DETAIL_ROW + 1 + i, (word) i * SCREEN_WIDTH < len ? p + (word) i * SCREEN_WIDTH : "",
              SCREEN_WIDTH, false);
}

/* Lists the directory of what a slot holds, with the cursor on it */
static void go_to_slot(byte slot)
{
  char *p = fuji_slot_path(slot);
  char *name = strrchr(p, '/');
  char select[NAME_WIDTH];

  name = name ? name + 1 : p;
  fuji_short_name(select, name);
  *name = '\0';
  strcpy(path, "/");
  strcat(path, *p == '/' ? p + 1 : p);
  status("OPENING THE HOST...");
  if (!fuji_mount_host(slots[slot].hostSlot) || !open_directory(select))
    reopen_failed();
}

static void slots_page(void)
{
  byte slot = 0;
  byte i, key;

  status("READING THE SLOTS...");
  selection_changed();
  if (!fuji_read_slots())
  {
    draw_screen();
    status("CAN'T READ THE SLOTS");
    return;
  }
  screen_clear();
  draw_text(0, 0, "DRIVE SLOTS", SCREEN_WIDTH, true);
  draw_text(0, SLOT_ROW - 1, "SLOT HOST MODE FILE", SCREEN_WIDTH, false);
  draw_text(0, STATUS_ROW - 2, "SLOTS ARE MOUNTED ON EXIT", SCREEN_WIDTH, false);
  draw_text(0, STATUS_ROW - 1, "ENTER=GO TO FILE  E=EJECT", SCREEN_WIDTH, false);
  do
  {
    for (i = 0; i < SLOT_COUNT; i++)
      draw_slot(i, i == slot);
    draw_slot_detail(slot);
    status("CLEAR=EJECT ALL  BREAK=BACK");
    key = wait_key();
    switch (key)
    {
    case KEY_UP:
      if (slot)
        slot--;
      break;
    case KEY_DOWN:
      if (slot < SLOT_COUNT - 1)
        slot++;
      break;
    case KEY_ENTER:
      if (!slot_in_use(slot))
        break;
      go_to_slot(slot);
      return;
    case 'E':
      fuji_eject(slot);
      break;
    case KEY_CLEAR:
      for (i = 0; i < SLOT_COUNT; i++)
        fuji_eject(i);
      break;
    }
  }
  while (key != KEY_BREAK);
  draw_screen();
}

/* Returns false if the key isn't a command */
static bool shift_command(byte key)
{
  switch (key)
  {
  case 'H':
    show_help();
    draw_screen();
    break;
  case 'E':
    session.extended = !session.extended;
    draw_screen();
    break;
  case 'S':
    session.sort_files = !session.sort_files;
    if (session.sort_files)
      fuji_sort_files();
    else if (preview_state == PREVIEW_READY)
    {
      preview_state = PREVIEW_NONE;
      load_preview();
    }
    draw_programs();
    status(session.sort_files ? "FILES SORTED" : "FILES IN DISK ORDER");
    break;
  case 'V':
    if (!isCoCo3)
      return false;
    session.video = session.video == VIDEO_CMP ? VIDEO_RGB : VIDEO_CMP;
    apply_video();
    break;
  case 'C':
    border_color = session.border = (session.border + 1) & 7;
    draw_screen();
    break;
  case 'D':
    slots_page();
    break;
  case 'F':
  case 'W':
    if (!is_fujiversal)
      return false;
    drive_off_key(key == 'W');
    break;
  case KEY_SHIFT_ZERO:
    mount_key(0);
    break;
  case '!':
  case '"':
  case '#':
    mount_key(key - '!' + 1);
    break;
  default:
    return false;
  }
  return true;
}

static void leave_program(void)
{
  if (!at_hosts)
    memcpy(session.selected, entries[left.selected].name, NAME_WIDTH);
  session_save();
  fuji_restore_preview_slot();
  mount_slots();
  exit_to_basic();
}

static void handle_key(byte key)
{
  if (key_moves(key) || (shifted && shift_command(key)))
  {
    jump_len = 0;
    return;
  }
  switch (key)
  {
  case KEY_LEFT:
    set_focus(false);
    break;
  case KEY_RIGHT:
    if (!focus_right && on_image() && load_preview() && file_count)
      set_focus(true);
    break;
  case KEY_ENTER:
    enter_key();
    break;
  case KEY_CLEAR:
    refresh_key();
    break;
  case KEY_SHIFT_CLEAR:
    shift_clear_key();
    break;
  case KEY_BREAK:
    leave_program();
    break;
  case KEY_JOYSTICK:
    status("JOYSTICK ON  1=ENTER  2=UP");
    break;
  case KEY_BUTTON_2:
    if (focus_right)
      set_focus(false);
    else if (!at_hosts)
      leave_directory();
    break;
  default:
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9'))
      jump_to_name(key);
  }
}

static void scroll_name(void)
{
  const Pane *pane = current_left_pane();
  word len;

  if (scroll_stopped || !NAME_IS_FULL(entries[left.selected].name)
      || getTimer() - scroll_at < SCROLL_STEP)
    return;
  scroll_at = getTimer();
  if (!load_full_name())
  {
    scroll_stopped = true;
    return;
  }
  if (scroll_hold)
  {
    scroll_hold--;
    return;
  }

  len = strlen(full_name);
  if (len <= NAME_WIDTH)
    return;
  scroll_offset += scroll_back ? -1 : 1;
  if (!scroll_offset || scroll_offset >= len - NAME_WIDTH)
  {
    scroll_back = !scroll_back;
    scroll_hold = SCROLL_PAUSE;
  }
  draw_text(pane->x, (byte) (left.selected - left.top) + LIST_ROW,
            full_name + scroll_offset, NAME_WIDTH, true);
}

static void when_idle(void)
{
  word rested = getTimer() - last_key_at;

  if (at_hosts || focus_right)
    return;
  if (rested > PREVIEW_DELAY && is_extended() && details_for != left.top)
  {
    details_for = left.top;
    selection_changed();
    fuji_read_details(left.top);
    draw_list(false);
    draw_status();
  }
  if (rested > PREVIEW_DELAY && preview_state == PREVIEW_NONE && !is_extended()
      && left_type() == ENTRY_DSK)
    load_preview();
  if (rested > SCROLL_DELAY)
    scroll_name();
}

int main(void)
{
  byte key;

  launch_init();
  initCoCoSupport();
  screen_init();
  draw_text(0, 0, TITLE, SCREEN_WIDTH, true);
  status("READING THE HOST LIST...");
  if (!fuji_load_slots())
  {
    status("FUJINET DID NOT ANSWER");
    wait_key();
    exit_to_basic();
  }

  session_load();
  border_color = session.border;
  apply_video();
  if (session.host == EMPTY_SLOT)
    show_hosts(0);
  else
  {
    status("OPENING THE LAST DIRECTORY...");
    key = session.host;
    if (!fuji_mount_host(key) || !open_directory(session.selected))
    {
      show_hosts(key);
      status("CAN'T OPEN THE LAST DIRECTORY");
    }
  }

  for (;;)
  {
    key = read_key();
    if (key)
    {
      handle_key(key);
      last_key_at = getTimer();
    }
    else
      when_idle();
  }
  return 0;
}
