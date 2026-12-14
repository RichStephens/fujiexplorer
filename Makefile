PRODUCT = fujiexp
PLATFORMS = coco

SRC_DIRS = src

FUJINET_LIB = 5.1.1

# Loads over BASIC's program space, so AUTOEXEC.BAS must use RUNM
CFLAGS_EXTRA_COCO = --no-relocate
LDFLAGS_EXTRA_COCO = --no-relocate --org=0E00 --limit=7C00

include mekkogx/toplevel-rules.mk

coco/disk-post::
	printf '10 RUNM"%s"\n' $(shell echo $(PRODUCT) | tr a-z A-Z) > $(OBJ_DIR)/autoexec.bas
	$(call copy-to-disk,-a -0 -l,$(OBJ_DIR)/autoexec.bas,AUTOEXEC.BAS,$(DISK))
