# GoldHEN .pkg of the Butterscotch runner. Needs OO_PS4_TOOLCHAIN and the ELF built by CMake:
#   cmake -B build-ps4 -DPLATFORM=ps4 -DCMAKE_BUILD_TYPE=Release && cmake --build build-ps4 && make -C ps4
# The .pkg holds only our code; the player copies their own game files to /data/butterscotch (see NOTES.md).
TITLE      := Butterscotch
VERSION := 1.16
TITLE_ID   := BTSC00001
CONTENT_ID := IV0000-BTSC00001_00-BUTTERSCOTCH0000
ELF        ?= ../build-ps4/butterscotch

TOOLCHAIN  := $(OO_PS4_TOOLCHAIN)
BIN        := $(TOOLCHAIN)/bin/linux
# OpenOrbis' Piglet sample: its libc.prx / libSceFios2.prx / right.sprx, and the fself rights Piglet needs.
SAMPLE     := $(TOOLCHAIN)/samples/piglet
PAID       := 0x3800000000000035
AUTHINFO   := 000000000000000000000000001C004000FF000000000080000000000000000000000000000000000000008000400040000000000000008000000000000000080040FFFF000000F000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000

all: $(CONTENT_ID).pkg

$(CONTENT_ID).pkg: pkg.gp4
	$(BIN)/PkgTool.Core pkg_build $< .

pkg.gp4: eboot.bin sce_sys/about/right.sprx sce_sys/param.sfo sce_sys/icon0.png sce_module/libc.prx sce_module/libSceFios2.prx
	$(BIN)/create-gp4 -out $@ --content-id=$(CONTENT_ID) --files "$^"

eboot.bin: $(ELF)
	$(BIN)/create-fself -in=$< -out=butterscotch.oelf --eboot $@ --paid $(PAID) --authinfo $(AUTHINFO)

sce_module/%.prx:
	mkdir -p sce_module && cp $(SAMPLE)/sce_module/$*.prx $@

sce_sys/about/right.sprx:
	mkdir -p $(@D) && cp $(SAMPLE)/sce_sys/about/right.sprx $@

# Butterscotch's pie logo (from src/android/frontend/app/src/main/ic_launcher-playstore.png), 512x512 RGB.
sce_sys/icon0.png: icon0.png
	mkdir -p sce_sys && cp $< $@

sce_sys/param.sfo: Makefile
	mkdir -p sce_sys
	$(BIN)/PkgTool.Core sfo_new $@
	$(BIN)/PkgTool.Core sfo_setentry $@ APP_TYPE --type Integer --maxsize 4 --value 1
	$(BIN)/PkgTool.Core sfo_setentry $@ APP_VER --type Utf8 --maxsize 8 --value '$(VERSION)'
	$(BIN)/PkgTool.Core sfo_setentry $@ ATTRIBUTE --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ CATEGORY --type Utf8 --maxsize 4 --value 'gde'
	$(BIN)/PkgTool.Core sfo_setentry $@ FORMAT --type Utf8 --maxsize 4 --value 'obs'
	$(BIN)/PkgTool.Core sfo_setentry $@ CONTENT_ID --type Utf8 --maxsize 48 --value '$(CONTENT_ID)'
	$(BIN)/PkgTool.Core sfo_setentry $@ DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ SYSTEM_VER --type Integer --maxsize 4 --value 1020
	$(BIN)/PkgTool.Core sfo_setentry $@ TITLE --type Utf8 --maxsize 128 --value '$(TITLE)'
	$(BIN)/PkgTool.Core sfo_setentry $@ TITLE_ID --type Utf8 --maxsize 12 --value '$(TITLE_ID)'
	$(BIN)/PkgTool.Core sfo_setentry $@ VERSION --type Utf8 --maxsize 8 --value '$(VERSION)'

clean:
	rm -rf *.pkg pkg.gp4 eboot.bin *.oelf sce_module sce_sys

.PHONY: all clean
