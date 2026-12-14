#include "launch.h"
#include <coco.h>

#define CASSETTE_BUFFER ((byte *) 0x01DA)

bool drive_off;

static char command[56];
static word basic_stack;

/* BASIC wants a zero in front of its program space, which this program is loaded over,
 * so the last step runs from the cassette buffer. */
static const byte last_step[] = {
  0x9E, 0x19,         /* LDX <$19     start of the BASIC program */
  0x6F, 0x1F,         /* CLR -1,X */
  0x7E, 0xAD, 0xC0    /* JMP $ADC0    execute the command */
};

/* Keeps main()'s stack, for handing back to BASIC. Asm only, so S points at the return address. */
void launch_init(void)
{
  asm
  {
    leax 2,s
    stx  :basic_stack
  }
}

static void run_basic_command(void)
{
  cls(255);
  memcpy(CASSETTE_BUFFER, last_step, sizeof(last_step));
  asm
  {
    leax :command
    lds  :basic_stack
    stx  <$A6
    jsr  $B821      ; crunch the line
    ldd  #$FFFF
    std  <$68       ; direct mode
    jmp  $01DA
  }
}

/* DRIVE# picks the FujiNet slot, and FUJIEXP may not have been run from slot 0.
 * DRIVE OFF uses the floppy controller, which only the fujiversal has. */
static void start_command(void)
{
  strcpy(command, "DRIVE#0:DRIVE 0:");
  if (drive_off && is_fujiversal)
    strcat(command, "DRIVE OFF:");
}

void run_file(const File *file)
{
  char name[13];

  memcpy(name, file->name, 8);
  name[8] = '.';
  memcpy(name + 9, file->ext, 3);
  name[12] = '\0';

  start_command();
  strcat(command, file->type == FILE_ML ? "LOADM\"" : "RUN\"");
  strcat(command, name);
  strcat(command, file->type == FILE_ML ? "\":EXEC" : "\"");
  run_basic_command();
}

void boot_disk(void)
{
  if (disk_is_os9)
    drive_off = true;     /* most OS-9 disks need it */
  start_command();
  strcat(command, "DOS");
  run_basic_command();
}

void boot_rom(void)
{
  fuji_enable_user_rom();
  coldStart();
}

void exit_to_basic(void)
{
  strcpy(command, "DRIVE 0:NEW");
  run_basic_command();
}
