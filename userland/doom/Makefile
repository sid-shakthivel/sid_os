# Doom for sid_os, built on doomgeneric and the newlib port.
#
#   make            build ./doom
#   make install    copy it to isodir/modules (stripped)
#
# The IWAD is linked into the executable, see doomgeneric_sidos.c for why.

include ../sidos.mk

DOOMGENERIC_URL := https://github.com/ozkl/doomgeneric.git
DOOMGENERIC_COMMIT := e257a09527062bfb986b6e5e0780839b6cbd5b71
DOOMGENERIC := doomgeneric/doomgeneric

WAD ?= $(SIDOS_ROOT)/res/doom1.wad

TARGET := doom
BUILD := build

# Everything doomgeneric's own Makefile builds, minus its X11 backend
DOOM_SOURCES := dummy am_map doomdef doomstat dstrings d_event d_items d_iwad \
	d_loop d_main d_mode d_net f_finale f_wipe g_game hu_lib hu_stuff info \
	i_cdmus i_endoom i_joystick i_scale i_sound i_system i_timer memio m_argv \
	m_bbox m_cheat m_config m_controls m_fixed m_menu m_misc m_random p_ceilng \
	p_doors p_enemy p_floor p_inter p_lights p_map p_maputl p_mobj p_plats \
	p_pspr p_saveg p_setup p_sight p_spec p_switch p_telept p_tick p_user \
	r_bsp r_data r_draw r_main r_plane r_segs r_sky r_things sha1 sounds \
	statdump st_lib st_stuff s_sound tables v_video wi_stuff w_checksum \
	w_file w_main w_wad z_zone w_file_stdc i_input i_video doomgeneric

OBJS := $(addprefix $(BUILD)/,$(addsuffix .o,$(DOOM_SOURCES))) \
	$(BUILD)/doomgeneric_sidos.o $(BUILD)/wad.o

# Doom renders at 320x200 and doomgeneric scales it up by this whole number
# (1 = native, 2 = 640x400, 3 = 960x600; the screen is 1024x768)
SCALE ?= 2
RESOLUTION := -DDOOMGENERIC_RESX=$(shell echo $$((320 * $(SCALE)))) \
	-DDOOMGENERIC_RESY=$(shell echo $$((200 * $(SCALE))))

# doomgeneric predates C23 (it defines its own true/false)
DOOM_CFLAGS := $(SIDOS_CFLAGS) $(RESOLUTION) -std=gnu17 -D_DEFAULT_SOURCE \
	-DNORMALUNIX -I$(DOOMGENERIC)

.PHONY: all install clean FORCE

all: $(TARGET)

$(DOOMGENERIC)/doomgeneric.h:
	git clone $(DOOMGENERIC_URL) doomgeneric
	git -C doomgeneric checkout --quiet $(DOOMGENERIC_COMMIT)

$(TARGET): $(OBJS)
	$(SIDOS_LINK) -o $@ $(OBJS) $(SIDOS_LIBS)

$(BUILD)/doomgeneric_sidos.o: doomgeneric_sidos.c $(DOOMGENERIC)/doomgeneric.h Makefile $(BUILD)/scale | $(BUILD)
	$(CC) $(DOOM_CFLAGS) -Wall -Wextra -c $< -o $@

$(BUILD)/wad.o: wad.S $(WAD) | $(BUILD)
	$(CC) -DWAD_PATH='"$(WAD)"' -c $< -o $@

$(BUILD)/%.o: $(DOOMGENERIC)/%.c Makefile $(BUILD)/scale | $(BUILD)
	$(CC) $(DOOM_CFLAGS) -w -c $< -o $@

$(DOOMGENERIC)/%.c: $(DOOMGENERIC)/doomgeneric.h ;

$(BUILD):
	mkdir -p $@

# Records SCALE so that changing it rebuilds the objects
$(BUILD)/scale: FORCE | $(BUILD)
	@echo $(SCALE) | cmp -s - $@ || echo $(SCALE) > $@

FORCE:

$(WAD):
	$(error $(WAD) not found: put the shareware doom1.wad there or pass WAD=path)

install: $(TARGET)
	mkdir -p $(SIDOS_MODULES)
	$(STRIP) -o $(SIDOS_MODULES)/$(TARGET) $(TARGET)

clean:
	rm -rf $(BUILD) $(TARGET)
