#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITARM)/3ds_rules

#---------------------------------------------------------------------------------
TARGET		:=	Cloud3DS
BUILD		:=	build
SOURCES		:=	source lib lib/webp/src/dec lib/webp/src/dsp lib/webp/src/utils
DATA		:=	data
INCLUDES	:=	source lib lib/webp nsweb/libdom/src mupdf/include faad2/include
GRAPHICS	:=	gfx
GFXBUILD	:=	$(BUILD)
ROMFS		:=	romfs

APP_TITLE	:=	i3DS
APP_DESCRIPTION	:=	Tu nube local
APP_AUTHOR	:=	VENOMSHiNE
ICON		:=	cia/icon.png

#---------------------------------------------------------------------------------
ARCH	:=	-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft

CFLAGS	:=	-g -Wall -O2 -mword-relocations \
			-ffunction-sections \
			$(ARCH)

CFLAGS	+=	$(INCLUDE) -D__3DS__ -DJS_NAN_BOXING=0
ifneq ($(TEST_CA),)
CFLAGS	+=	-DTEST_CA_SD
endif

CXXFLAGS	:= $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++11

ASFLAGS	:=	-g $(ARCH)
LDFLAGS	=	-specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map) -Wl,--gc-sections -Wl,--wrap=fontGlyphIndexFromCodePoint -Wl,--wrap=poll

LIBS	:= -lnsweb -lqjs -lmupdf -lmupdf-third -lfaad -lcitro2d -lcitro3d -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lmpg123 -lvorbisidec -logg -lz -lctru -lm -lstdc++

LIBDIRS	:= $(CTRULIB) $(PORTLIBS) $(CURDIR)/nsweb $(CURDIR)/qjs $(CURDIR)/mupdf $(CURDIR)/faad2

# .zcia (source/zcia.c): con la libzstd de devkitPro (dkp-pacman -S 3ds-zstd). Sin ella se compila
# igual: los .zcia se reconocen pero no se instalan (la consola explica por qué)
ifneq ($(wildcard $(PORTLIBS)/lib/libzstd.a),)
CFLAGS	+=	-DHAVE_ZSTD
LIBS	:=	-lzstd $(LIBS)
endif

# pruebas: make UPDATE_URL=http://… apunta las actualizaciones a otro servidor
ifneq ($(strip $(UPDATE_URL)),)
CFLAGS	+=	-DUPDATE_URL=\"$(UPDATE_URL)\"
endif

#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export TOPDIR	:=	$(CURDIR)

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
			$(foreach dir,$(GRAPHICS),$(CURDIR)/$(dir)) \
			$(foreach dir,$(DATA),$(CURDIR)/$(dir))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

export LD	:=	$(CC)

export OFILES_SOURCES 	:=	$(CFILES:.c=.o)
export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES))
export OFILES := $(OFILES_BIN) $(OFILES_SOURCES)
export HFILES	:=	$(addsuffix .h,$(subst .,_,$(BINFILES)))

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
			$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
			-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

export _3DSXDEPS	:=	$(OUTPUT).smdh $(CURDIR)/$(ROMFS)/web/index.html.gz $(CURDIR)/$(ROMFS)/gfx/sprites.t3x
export APP_ICON := $(TOPDIR)/$(ICON)
export _3DSXFLAGS += --smdh=$(CURDIR)/$(TARGET).smdh
export _3DSXFLAGS += --romfs=$(CURDIR)/$(ROMFS)

.PHONY: all clean web cia nsweb qjs mupdf faad2

#---------------------------------------------------------------------------------
# La página web se sirve comprimida desde romfs
all: nsweb qjs mupdf faad2 web $(BUILD) $(DEPSDIR)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

web: $(ROMFS)/web/index.html.gz $(ROMFS)/gfx/sprites.t3x

# librerías de NetSurf (MIT) para leer páginas web: nsweb/lib/libnsweb.a
nsweb:
	@$(MAKE) --no-print-directory -C nsweb
	@[ ! -f $(TARGET).elf ] || [ ! nsweb/lib/libnsweb.a -nt $(TARGET).elf ] || rm -f $(TARGET).elf # que se vuelva a enlazar

# MuPDF (AGPL-3.0), el motor del Lector (PDF, CBZ, EPUB, DOCX y TXT): mupdf/lib/libmupdf*.a
mupdf:
	@$(MAKE) --no-print-directory -C mupdf
	@[ ! -f $(TARGET).elf ] || [ ! mupdf/lib/libmupdf.a -nt $(TARGET).elf ] || rm -f $(TARGET).elf # que se vuelva a enlazar

# FAAD2 (GPL-2.0-or-later), el AAC de SoundCloud: faad2/lib/libfaad.a
faad2:
	@$(MAKE) --no-print-directory -C faad2
	@[ ! -f $(TARGET).elf ] || [ ! faad2/lib/libfaad.a -nt $(TARGET).elf ] || rm -f $(TARGET).elf # que se vuelva a enlazar

# QuickJS-ng (MIT), el JavaScript del navegador: qjs/lib/libqjs.a
qjs:
	@$(MAKE) --no-print-directory -C qjs
	@[ ! -f $(TARGET).elf ] || [ ! qjs/lib/libqjs.a -nt $(TARGET).elf ] || rm -f $(TARGET).elf # que se vuelva a enlazar

# logo, resplandor y halo (imágenes de gfx/, generadas con tools/gen_art.py)
$(ROMFS)/gfx/sprites.t3x: gfx/sprites.t3s $(wildcard gfx/*.png)
	@mkdir -p $(ROMFS)/gfx
	@tex3ds -i $< -o $@
	@echo gfx/sprites.t3s

$(ROMFS)/web/index.html.gz: web/index.html
	@mkdir -p $(ROMFS)/web
	@gzip -9 -n -c $< > $@
	@echo web/index.html

$(BUILD):
	@mkdir -p $@

# .cia con banner y sonido (necesita bannertool y makerom en el PATH)
cia: all
	@tools/build_cia.sh

ifneq ($(DEPSDIR),$(BUILD))
$(DEPSDIR):
	@mkdir -p $@
endif

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).3dsx $(OUTPUT).smdh $(TARGET).elf $(ROMFS)/web/index.html.gz $(ROMFS)/gfx

#---------------------------------------------------------------------------------
else

$(OUTPUT).3dsx	:	$(OUTPUT).elf $(_3DSXDEPS)

$(OFILES_SOURCES) : $(HFILES)

$(OUTPUT).elf	:	$(OFILES)

-include $(DEPSDIR)/*.d

#---------------------------------------------------------------------------------
endif
