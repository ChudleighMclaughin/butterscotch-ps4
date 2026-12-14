# Phase 2 test .pkg. Needs OO_PS4_TOOLCHAIN, clang and ld.lld (Linux). Adapted from OpenOrbis samples/SDL2.
TITLE      := Butterscotch Hello
VERSION    := 1.01
TITLE_ID   := BTSC00099
CONTENT_ID := IV0000-BTSC00099_00-HELLOWORLD000000

TOOLCHAIN  := $(OO_PS4_TOOLCHAIN)
BIN        := $(TOOLCHAIN)/bin/linux
# OpenOrbis' own libc.prx / libSceFios2.prx / right.sprx, as copied into its samples (no console files needed).
SAMPLE     := $(TOOLCHAIN)/samples/hello_world
LIBS       := -lc -lkernel -lc++ -lSceUserService -lSceVideoOut -lSceAudioOut -lScePad -lSceSysmodule -lSDL2

all: $(CONTENT_ID).pkg

$(CONTENT_ID).pkg: pkg.gp4
	$(BIN)/PkgTool.Core pkg_build $< .

pkg.gp4: eboot.bin sce_sys/about/right.sprx sce_sys/param.sfo sce_sys/icon0.png sce_module/libc.prx sce_module/libSceFios2.prx
	$(BIN)/create-gp4 -out $@ --content-id=$(CONTENT_ID) --files "$^"

eboot.bin: main.c
	clang --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -isysroot $(TOOLCHAIN) -isystem $(TOOLCHAIN)/include -c main.c -o main.o
	ld.lld main.o -o hello.elf -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x --eh-frame-hdr -L$(TOOLCHAIN)/lib $(LIBS) $(TOOLCHAIN)/lib/crt1.o
	$(BIN)/create-fself -in=hello.elf -out=hello.oelf --eboot eboot.bin --paid 0x3800000000000011

sce_module/%.prx:
	mkdir -p sce_module && cp $(SAMPLE)/sce_module/$*.prx $@

sce_sys/about/right.sprx:
	mkdir -p $(@D) && cp $(SAMPLE)/sce_sys/about/right.sprx $@

sce_sys/icon0.png:
	mkdir -p sce_sys && cp $(SAMPLE)/sce_sys/icon0.png $@

sce_sys/param.sfo: Makefile
	mkdir -p sce_sys
	$(BIN)/PkgTool.Core sfo_new $@
	$(BIN)/PkgTool.Core sfo_setentry $@ APP_TYPE --type Integer --maxsize 4 --value 1
	$(BIN)/PkgTool.Core sfo_setentry $@ APP_VER --type Utf8 --maxsize 8 --value '$(VERSION)'
	$(BIN)/PkgTool.Core sfo_setentry $@ ATTRIBUTE --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ CATEGORY --type Utf8 --maxsize 4 --value 'gd'
	$(BIN)/PkgTool.Core sfo_setentry $@ CONTENT_ID --type Utf8 --maxsize 48 --value '$(CONTENT_ID)'
	$(BIN)/PkgTool.Core sfo_setentry $@ DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ SYSTEM_VER --type Integer --maxsize 4 --value 0
	$(BIN)/PkgTool.Core sfo_setentry $@ TITLE --type Utf8 --maxsize 128 --value '$(TITLE)'
	$(BIN)/PkgTool.Core sfo_setentry $@ TITLE_ID --type Utf8 --maxsize 12 --value '$(TITLE_ID)'
	$(BIN)/PkgTool.Core sfo_setentry $@ VERSION --type Utf8 --maxsize 8 --value '$(VERSION)'

clean:
	rm -rf *.pkg pkg.gp4 eboot.bin *.o *.elf *.oelf sce_module sce_sys

.PHONY: all clean
