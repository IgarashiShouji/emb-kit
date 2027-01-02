#
# embkit (ekit) build (all targets are built on a Linux PC)
#
#   make            build all targets: linux, windows, raspi, winxp
#   make linux      Linux (x86_64)          -> build/linux/ekit
#   make windows    Windows (x86_64, MXE)   -> build/windows/ekit.exe
#   make raspi      Raspberry Pi (aarch64)  -> build/raspi/ekit
#   make winxp      Windows XP (i686, MXE)  -> build/winxp/ekit.exe
#   make clean      remove build/
#   make help       show all targets and options
#
# Every binary is statically linked: copy the one file to the target and run it.
#

# ------------------------------------------------------------------------------------------ options
# CPU specific optimization (off by default), e.g. LINUX_MARCH=-march=native RASPI_MARCH=-mcpu=cortex-a76
LINUX_MARCH   ?=
RASPI_MARCH   ?=
RASPI32_MARCH ?=
# toolchains
MXE_DIR        ?= /opt/mxe
LINUX_PREFIX   ?=
WINDOWS_PREFIX ?= x86_64-w64-mingw32.static-
WINXP_PREFIX   ?= i686-w64-mingw32.static-
RASPI_PREFIX   ?= aarch64-unknown-linux-gnu-
RASPI32_PREFIX ?= armv7a-unknown-linux-gnueabihf-
HOST_CC        ?= gcc

export PATH := $(MXE_DIR)/usr/bin:$(PATH)

# ------------------------------------------------------------------------------------------ third party sources
# versions (tag or commit): change one and `make` updates the clone and rebuilds what uses it
MRUBY_VERSION    := 4.1.1
OPENXLSX_VERSION := v0.5.1
QRCODE_VERSION   := v1.8.0
LZ4_VERSION      := v1.11.1
# Monocypher: the encrypted script pack (ekit pack -k / -e)
MONO_VERSION     := 4.0.2
# MyUtilities: Rev1.00.00 (the commit; no tag)
MYUTIL_VERSION   := 6aa9c56
LIBGIT2_VERSION  := v1.9.8
# libiconv: the release archive of GNU (checked with its SHA-256)
LIBICONV_VERSION := 1.19
LIBICONV_SHA256  := 88dd96a8c0464eca144fc791ae60cd31cd8ee78321e67397e25fc095c4a19aa6

# <clone>/.embkit-version holds the version that is checked out
MRUBY_STAMP    := mruby/.embkit-version
OPENXLSX_STAMP := OpenXLSX/.embkit-version
QRCODE_STAMP   := QR-Code-generator/.embkit-version
LZ4_STAMP      := lz4/.embkit-version
MONO_STAMP     := Monocypher/.embkit-version
MYUTIL_STAMP   := MyUtilities/.embkit-version
LIBGIT2_STAMP  := libgit2/.embkit-version
LIBICONV_STAMP := libiconv/.embkit-version

QRCODE_SRC   := QR-Code-generator/cpp/qrcodegen.cpp
LZ4_SRC      := lz4/lib/lz4.c
MONO_SRC     := Monocypher/src/monocypher.c
MYUTIL_SRC   := MyUtilities/Include/Entity.hpp
DEPS_SRC     := $(MRUBY_STAMP) $(OPENXLSX_STAMP) $(QRCODE_STAMP) $(LZ4_STAMP) $(MONO_STAMP) $(MYUTIL_STAMP) $(LIBGIT2_STAMP) $(LIBICONV_STAMP)

# ------------------------------------------------------------------------------------------ targets
TARGETS := linux windows raspi winxp

linux_PREFIX     := $(LINUX_PREFIX)
linux_EXE        := ekit
linux_ALIAS      := ln -sf ekit
linux_OPT        := -O3 $(LINUX_MARCH)
linux_PLATFORM   := linux-api.o linux-termios2.o linux-device.o linux-git.o
linux_HOST       :=
linux_GIT2       :=
linux_MRUBY      := host
linux_TOOLCHAIN  :=
linux_LIBS       := -lpthread
linux_ASFLAGS    := -Wa,--noexecstack

windows_PREFIX    := $(WINDOWS_PREFIX)
windows_EXE       := ekit.exe
windows_ALIAS     := cp -p $(CURDIR)/build/windows/ekit.exe
windows_OPT       := -Os
windows_PLATFORM  := mingw-api.o mingw-SerialControl.o mingw-device.o mingw-git.o
windows_HOST      := x86_64-w64-mingw32.static
windows_GIT2      := yes
windows_MRUBY     := cross-mingw
windows_TOOLCHAIN := -DCMAKE_TOOLCHAIN_FILE=$(CURDIR)/cmake/windows.cmake
windows_LIBS      := -lpthread -lsecur32 -lsetupapi -lhid -lksguid -lole32 -lwinmm -ldsound -lws2_32 -liphlpapi
windows_ASFLAGS   :=

# Windows XP (32 bit): the API of XP (_WIN32_WINNT=0x0501) and Source/xp-compat.c for the functions
# of Vista and later that libgit2 and mruby use; mruby with 64-bit integers as on the other targets
winxp_PREFIX     := $(WINXP_PREFIX)
winxp_EXE        := ekit.exe
winxp_ALIAS      := cp -p $(CURDIR)/build/winxp/ekit.exe
winxp_OPT        := -Os -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 -DMRB_INT64 -DMRB_NO_BOXING
winxp_PLATFORM   := $(windows_PLATFORM) xp-compat.o
winxp_HOST       := i686-w64-mingw32.static
winxp_GIT2       := yes
winxp_MRUBY      := cross-winxp
winxp_TOOLCHAIN  := -DCMAKE_TOOLCHAIN_FILE=$(CURDIR)/cmake/winxp.cmake
winxp_LIBS       := $(windows_LIBS)
winxp_ASFLAGS    := -Wa,--defsym,LEADING_UNDERSCORE=1

raspi_PREFIX     := $(RASPI_PREFIX)
raspi_EXE        := ekit
raspi_ALIAS      := ln -sf ekit
raspi_OPT        := -O3 $(RASPI_MARCH)
raspi_PLATFORM   := linux-api.o linux-termios2.o linux-device.o linux-git.o
raspi_HOST       := aarch64-unknown-linux-gnu
raspi_GIT2       :=
raspi_MRUBY      := cross-aarch64
raspi_TOOLCHAIN  := -DCMAKE_TOOLCHAIN_FILE=$(CURDIR)/cmake/raspi.cmake
raspi_LIBS       := -lpthread
raspi_ASFLAGS    := -Wa,--noexecstack

raspi32_PREFIX   := $(RASPI32_PREFIX)
raspi32_EXE      := ekit
raspi32_ALIAS    := ln -sf ekit
raspi32_OPT      := -O3 $(RASPI32_MARCH) -DMRB_INT64 -DMRB_NO_BOXING
raspi32_PLATFORM := linux-api.o linux-termios2.o linux-device.o linux-git.o
raspi32_HOST     := armv7a-unknown-linux-gnueabihf
raspi32_GIT2     :=
raspi32_MRUBY    := cross-armv7
raspi32_TOOLCHAIN:= -DCMAKE_TOOLCHAIN_FILE=$(CURDIR)/cmake/raspi32.cmake
raspi32_LIBS     := -lpthread
raspi32_ASFLAGS  := -Wa,--noexecstack

# mruby config file of each mruby build (host = Linux)
MRUBY_CONFIG_host          := mruby-config/host.rb
MRUBY_CONFIG_cross-mingw   := mruby-config/windows.rb
MRUBY_CONFIG_cross-winxp   := mruby-config/winxp.rb
MRUBY_CONFIG_cross-aarch64 := mruby-config/raspi.rb
MRUBY_CONFIG_cross-armv7   := mruby-config/raspi32.rb

# ------------------------------------------------------------------------------------------ common
GEN     := build/gen
TOOLS   := build/tools
# the source paths in the objects (debug information, __FILE__) relative to the repository:
# the binary does not change with the directory it is built in (also used by mruby-config/*.rb)
PREFIX_MAP := -ffile-prefix-map=$(CURDIR)=.
MRBC    := mruby/build/host/bin/mrbc
HEADERS := $(wildcard Include/*.hpp)
# self test copied next to each binary (build/<target>/test): run.sh, or run.bat for Windows
# (sorted: the order of find depends on the file system, and the archive must not change with it)
TEST_SRC := $(sort $(wildcard test/*.rb)) $(sort $(shell find test/data -type f))
# example scripts that the self test runs (examples/NAME in the archive)
TEST_EXAMPLES := examples/modbus_monitor.rb examples/greenpak_ram_test.rb examples/eeprom.rb examples/eeprom_test.rb
# scripts in the binary (ekit xmodem / ymodem: scripts/xymodem.rb; ekit hart: scripts/hart.rb; ekit:NAME for ekit run)
SCRIPTS_SRC := $(sort $(wildcard scripts/*.rb))
# definitions of devices (#13), in the binary as ekit:devices/NAME
DEVICES_SRC := $(sort $(wildcard devices/*.rb))
COMMON_OBJS := main.o ekit.o gitdiff.o bin2format.o binedit.o hexfile.o regexp.o thread.o serial.o xlsx.o device.o device-port.o pack.o default_options.o default_script.o help.o qrcodegen.o lz4.o monocypher.o

.PHONY: all $(TARGETS) raspi32 clean $(addprefix clean-,$(TARGETS)) clean-raspi32 deps doc help dist
.DELETE_ON_ERROR:

all: $(TARGETS)

help:
	@echo 'make [TARGET...] [OPTION=VALUE...]'
	@echo ''
	@echo 'targets:'
	@echo '  all (default)   linux, windows, raspi and winxp'
	@echo '  linux           build/linux/ekit        Linux x86_64'
	@echo '  windows         build/windows/ekit.exe  Windows x86_64 (MXE)'
	@echo '  raspi           build/raspi/ekit        Raspberry Pi aarch64'
	@echo '  raspi32         build/raspi32/ekit      Raspberry Pi armv7 (32 bit; Pi 2/3/3+/4 on a 32-bit OS)'
	@echo '  winxp           build/winxp/ekit.exe    Windows XP i686 (MXE; also Windows 7 and later)'
	@echo '                  (each also gets smon: the same binary; obj/ekit keeps the debug information)'
	@echo '  deps            download third party sources'
	@echo '  doc             doxygen document'
	@echo '  dist            release packages in build/dist (tar.gz, zip, SHA256SUMS)'
	@echo '  clean           remove build/'
	@echo '  clean-linux / clean-windows / clean-raspi / clean-winxp'
	@echo ''
	@echo 'options:'
	@echo '  LINUX_MARCH=-march=native     CPU specific optimization for linux'
	@echo '  RASPI_MARCH=-mcpu=cortex-a76  CPU specific optimization for raspi (Raspberry Pi 5)'
	@echo '  MXE_DIR=$(MXE_DIR)'

clean:
	rm -rf build

# ------------------------------------------------------------------------------------------ release packages
# build/dist/ekit-VERSION-{linux-x86_64,raspi-aarch64}.tar.gz, ekit-VERSION-{windows-x86_64,winxp-i686}.zip, SHA256SUMS
EKIT_VERSION := $(shell sed -n 's/^.*SoftwareRevision *= *"\([0-9.]*\)".*$$/\1/p' Source/main.cpp)
DIST_DIR     := build/dist
DIST_FILES   := LICENSE THIRD-PARTY-NOTICES.txt README.md examples
# $(call dist_dir,target,arch,binaries)
define dist_dir
	mkdir -p $(DIST_DIR)/ekit-$(EKIT_VERSION)-$(1)-$(2)
	cp -a $(addprefix build/$(1)/,$(3)) $(DIST_FILES) $(DIST_DIR)/ekit-$(EKIT_VERSION)-$(1)-$(2)/
endef

dist: all
	rm -rf $(DIST_DIR)
	$(call dist_dir,linux,x86_64,ekit smon)
	$(call dist_dir,raspi,aarch64,ekit smon)
	$(call dist_dir,windows,x86_64,ekit.exe smon.exe)
	$(call dist_dir,winxp,i686,ekit.exe smon.exe)
	cd $(DIST_DIR) && tar czf ekit-$(EKIT_VERSION)-linux-x86_64.tar.gz --owner=0 --group=0 ekit-$(EKIT_VERSION)-linux-x86_64
	cd $(DIST_DIR) && tar czf ekit-$(EKIT_VERSION)-raspi-aarch64.tar.gz --owner=0 --group=0 ekit-$(EKIT_VERSION)-raspi-aarch64
	cd $(DIST_DIR) && zip -qr ekit-$(EKIT_VERSION)-windows-x86_64.zip ekit-$(EKIT_VERSION)-windows-x86_64
	cd $(DIST_DIR) && zip -qr ekit-$(EKIT_VERSION)-winxp-i686.zip ekit-$(EKIT_VERSION)-winxp-i686
	cd $(DIST_DIR) && sha256sum *.tar.gz *.zip > SHA256SUMS

doc:
	doxygen Doxyfile

deps: $(DEPS_SRC)

# ------------------------------------------------------------------------------------------ third party download
# $(call fetch,dir,url,version): clone if missing, fetch if the version is not there, check it out
# (with its submodules: mruby 4 has the Prism compiler as one), then apply our fixes in
# patches/<dir>/<version>-*.patch. Local changes in the clone are discarded by the checkout.
define fetch
	test -d $(1)/.git || git clone -q $(2) $(1)
	git -C $(1) rev-parse -q --verify '$(3)^{commit}' >/dev/null || git -C $(1) fetch -q --tags origin
	git -C $(1) checkout -q -f $(3)
	git -C $(1) submodule update -q --init --recursive
	$(foreach p,$(call patches,$(1),$(3)),git -C $(1) apply $(CURDIR)/$(p)
	)echo '$(3)' > $@
endef
patches = $(sort $(wildcard patches/$(1)/$(2)-*.patch))
# a stamp is remade when it does not hold the wanted version, or a patch for it changed
stamp_force = $(if $(filter $(2),$(shell cat $(1) 2>/dev/null)),,FORCE)
.PHONY: FORCE
$(MRUBY_STAMP): $(call stamp_force,$(MRUBY_STAMP),$(MRUBY_VERSION)) $(call patches,mruby,$(MRUBY_VERSION))
	$(call fetch,mruby,https://github.com/mruby/mruby.git,$(MRUBY_VERSION))
$(OPENXLSX_STAMP): $(call stamp_force,$(OPENXLSX_STAMP),$(OPENXLSX_VERSION)) $(call patches,OpenXLSX,$(OPENXLSX_VERSION))
	$(call fetch,OpenXLSX,https://github.com/troldal/OpenXLSX.git,$(OPENXLSX_VERSION))
$(QRCODE_STAMP): $(call stamp_force,$(QRCODE_STAMP),$(QRCODE_VERSION)) $(call patches,QR-Code-generator,$(QRCODE_VERSION))
	$(call fetch,QR-Code-generator,https://github.com/nayuki/QR-Code-generator.git,$(QRCODE_VERSION))
$(LZ4_STAMP): $(call stamp_force,$(LZ4_STAMP),$(LZ4_VERSION)) $(call patches,lz4,$(LZ4_VERSION))
	$(call fetch,lz4,https://github.com/lz4/lz4.git,$(LZ4_VERSION))
$(QRCODE_SRC): | $(QRCODE_STAMP)
$(LZ4_SRC): | $(LZ4_STAMP)
$(MONO_STAMP): $(call stamp_force,$(MONO_STAMP),$(MONO_VERSION)) $(call patches,Monocypher,$(MONO_VERSION))
	$(call fetch,Monocypher,https://github.com/LoupVaillant/Monocypher.git,$(MONO_VERSION))
$(MONO_SRC): | $(MONO_STAMP)
$(MYUTIL_STAMP): $(call stamp_force,$(MYUTIL_STAMP),$(MYUTIL_VERSION)) $(call patches,MyUtilities,$(MYUTIL_VERSION))
	$(call fetch,MyUtilities,https://github.com/IgarashiShouji/MyUtilities.git,$(MYUTIL_VERSION))
$(LIBGIT2_STAMP): $(call stamp_force,$(LIBGIT2_STAMP),$(LIBGIT2_VERSION)) $(call patches,libgit2,$(LIBGIT2_VERSION))
	$(call fetch,libgit2,https://github.com/libgit2/libgit2.git,$(LIBGIT2_VERSION))
# libiconv/: the release archive, extracted (configure is run in build/<target>/libiconv)
$(LIBICONV_STAMP): $(call stamp_force,$(LIBICONV_STAMP),$(LIBICONV_VERSION))
	mkdir -p libiconv
	curl -fsSL -o libiconv/libiconv-$(LIBICONV_VERSION).tar.gz https://ftp.gnu.org/gnu/libiconv/libiconv-$(LIBICONV_VERSION).tar.gz
	echo '$(LIBICONV_SHA256)  libiconv/libiconv-$(LIBICONV_VERSION).tar.gz' | sha256sum -c --quiet
	tar xzf libiconv/libiconv-$(LIBICONV_VERSION).tar.gz -C libiconv --strip-components=1
	echo '$(LIBICONV_VERSION)' > $@
$(MYUTIL_SRC): | $(MYUTIL_STAMP)

# ------------------------------------------------------------------------------------------ mruby
# one mruby tree is shared by all targets: minirake runs are serialized with flock
define MRUBY_RULES
mruby/build/$(1)/lib/libmruby.a: $(MRUBY_STAMP) mruby-config/host.rb $(MRUBY_CONFIG_$(1))
	flock mruby/.make.lock sh -c 'cd mruby && MRUBY_CONFIG=$(CURDIR)/$(MRUBY_CONFIG_$(1)) ruby minirake -m'
	touch $$@
endef
$(foreach m,host cross-mingw cross-winxp cross-aarch64 cross-armv7,$(eval $(call MRUBY_RULES,$(m))))

$(MRBC): mruby/build/host/lib/libmruby.a
	@test -x $@

# ------------------------------------------------------------------------------------------ generated sources
$(GEN) $(TOOLS):
	mkdir -p $@

$(GEN)/%.c: Source/%.rb $(MRBC) | $(GEN)
	$(MRBC) -g -B$* -o $@ $<     # -g: file name and line numbers in error messages

# help text for --help-misc: help.txt + test1.rb in one LZ4 block
$(TOOLS)/lz4pack: tools/lz4pack.c $(LZ4_SRC) $(LZ4_STAMP) | $(TOOLS)
	$(HOST_CC) -O2 -I lz4/lib -o $@ tools/lz4pack.c $(LZ4_SRC)
$(GEN)/help.txt.compress: Source/help.txt test-script/test1.rb $(TOOLS)/lz4pack | $(GEN)
	$(TOOLS)/lz4pack $@ Source/help.txt test-script/test1.rb
# self test for "ekit test": test/*.rb and the files under test/data as an archive (names relative to test/)
$(GEN)/test.compress: $(TEST_SRC) $(TEST_EXAMPLES) $(TOOLS)/lz4pack | $(GEN)
	cd test && ../$(TOOLS)/lz4pack -a ../$@ $(patsubst test/%,%,$(TEST_SRC)) $(foreach f,$(TEST_EXAMPLES),$(f)=../$(f))
# scripts for ekit xmodem / ymodem and "ekit run ekit:NAME": scripts/*.rb as an archive (names without scripts/)
$(GEN)/scripts.compress: $(SCRIPTS_SRC) $(DEVICES_SRC) $(TOOLS)/lz4pack | $(GEN)
	cd scripts && ../$(TOOLS)/lz4pack -a ../$@ $(patsubst scripts/%,%,$(SCRIPTS_SRC)) $(foreach f,$(DEVICES_SRC),$(f)=../$(f))
# license for "ekit license": LICENSE and THIRD-PARTY-NOTICES.txt as an archive
$(GEN)/license.compress: LICENSE THIRD-PARTY-NOTICES.txt $(TOOLS)/lz4pack | $(GEN)
	$(TOOLS)/lz4pack -a $@ LICENSE THIRD-PARTY-NOTICES.txt

# ------------------------------------------------------------------------------------------ per target rules
define TARGET_RULES
$(1)_CXX      := $$($(1)_PREFIX)g++
$(1)_CC       := $$($(1)_PREFIX)gcc
$(1)_DIR      := build/$(1)
$(1)_OBJDIR   := build/$(1)/obj
$(1)_BIN      := build/$(1)/$$($(1)_EXE)
$(1)_DBG      := build/$(1)/obj/$$($(1)_EXE)
$(1)_OXL_DIR  := build/$(1)/OpenXLSX
$(1)_OXL_LIB  := build/$(1)/OpenXLSX/output/libOpenXLSX-bundled.a
$(1)_MRB_LIB  := mruby/build/$$($(1)_MRUBY)/lib/libmruby.a
$(1)_ICV_DIR  := build/$(1)/libiconv
$(1)_ICV_LIB  := build/$(1)/libiconv/lib/.libs/libiconv.a
$(1)_GIT2_DIR := build/$(1)/libgit2
$(1)_GIT2_LIB := $$(if $$($(1)_GIT2),build/$(1)/libgit2/libgit2.a)
$(1)_INC      := -I Include -I MyUtilities/Include \
                 -I mruby/include -I mruby/build/$$($(1)_MRUBY)/include \
                 -I OpenXLSX/OpenXLSX -I OpenXLSX/OpenXLSX/headers -I $$($(1)_OXL_DIR)/OpenXLSX \
                 -I $$($(1)_OXL_DIR)/_deps/pugixml_fetch-src/src \
                 -I $$($(1)_OXL_DIR)/_deps/miniz_fetch-src -I $$($(1)_OXL_DIR)/_deps/miniz_fetch-build \
                 -I QR-Code-generator/cpp -I lz4/lib -I Monocypher/src -I $$($(1)_ICV_DIR)/include -I libgit2/include
$(1)_CFLAGS   := -g -pipe $$($(1)_OPT) $(PREFIX_MAP) --input-charset=UTF-8 --exec-charset=UTF-8
$(1)_CXXFLAGS := -std=c++17 $$($(1)_CFLAGS) $$($(1)_INC)
$(1)_OBJS     := $$(addprefix $$($(1)_OBJDIR)/,$(COMMON_OBJS) $$($(1)_PLATFORM))

# the same binary as smon: a symbolic link (Linux, Raspberry Pi) or a copy (Windows)
$(1)_ALIASES  := $$(addprefix build/$(1)/,$$(subst ekit,smon,$$($(1)_EXE)))

$(1): $$($(1)_BIN) $$($(1)_ALIASES)

$$($(1)_ALIASES): $$($(1)_BIN)
	cd build/$(1) && $$($(1)_ALIAS) $$(notdir $$@)

clean-$(1):
	rm -rf $$($(1)_DIR)

$$($(1)_OBJDIR):
	mkdir -p $$@

# obj/ekit keeps the debug information (gdb), build/<target>/ekit is stripped
$$($(1)_DBG): $$($(1)_OBJS) $$($(1)_MRB_LIB) $$($(1)_OXL_LIB) $$($(1)_ICV_LIB) $$($(1)_GIT2_LIB)
	$$($(1)_CXX) -static -o $$@ $$($(1)_OBJS) -L mruby/build/$$($(1)_MRUBY)/lib -L $$($(1)_OXL_DIR)/output -lmruby -lOpenXLSX-bundled $$($(1)_GIT2_LIB) $$($(1)_ICV_LIB) $$($(1)_LIBS)
$$($(1)_BIN): $$($(1)_DBG)
	$$($(1)_PREFIX)strip -o $$@ $$<

# OpenXLSX: built with cmake in build/<target>/OpenXLSX, as one static library with its
# dependencies (pugixml, miniz: cmake downloads the versions that OpenXLSX pins)
$$($(1)_OXL_LIB): $(OPENXLSX_STAMP)
	cmake -S OpenXLSX -B $$($(1)_OXL_DIR) $$($(1)_TOOLCHAIN) -DCMAKE_BUILD_TYPE=Release \
	      -DOPENXLSX_MONOLITHIC_LIBRARY=ON -DPREFER_STATIC=ON -DOPENXLSX_ENABLE_LTO=OFF \
	      -DOPENXLSX_CREATE_DOCS=OFF -DOPENXLSX_BUILD_SAMPLES=OFF \
	      -DCMAKE_C_FLAGS='$(PREFIX_MAP)' -DCMAKE_CXX_FLAGS='$(PREFIX_MAP)'
	+cmake --build $$($(1)_OXL_DIR) --target bundling_target
	touch $$@

# libiconv (all targets: the encodings of gitdiff, cp932 of Windows): a static library of
# the release archive, built in build/<target>/libiconv
$$($(1)_ICV_LIB): $(LIBICONV_STAMP)
	mkdir -p $$($(1)_ICV_DIR)
	cd $$($(1)_ICV_DIR) && CC=$$($(1)_CC) CFLAGS='-g -O2 $(PREFIX_MAP)' $(CURDIR)/libiconv/configure $$(if $$($(1)_HOST),--host=$$($(1)_HOST)) \
	      --enable-static --disable-shared --disable-nls -q
	+$(MAKE) -s -C $$($(1)_ICV_DIR)
	touch $$@
$$($(1)_OBJDIR)/gitdiff.o $$($(1)_OBJDIR)/mingw-api.o: $$($(1)_ICV_LIB)

# libgit2 (Windows: gitdiff without the git command): built with cmake in build/<target>/libgit2,
# without network (no HTTPS, no SSH) and with its own zlib, PCRE and http-parser
ifneq ($$($(1)_GIT2),)
$$($(1)_GIT2_LIB): $(LIBGIT2_STAMP)
	cmake -S libgit2 -B $$($(1)_GIT2_DIR) $$($(1)_TOOLCHAIN) -DCMAKE_BUILD_TYPE=Release \
	      -DBUILD_SHARED_LIBS=OFF -DBUILD_TESTS=OFF -DBUILD_CLI=OFF -DUSE_SSH=OFF -DUSE_HTTPS=OFF \
	      -DUSE_GSSAPI=OFF -DUSE_SHA1=CollisionDetection -DUSE_SHA256=Builtin -DUSE_HTTP_PARSER=builtin \
	      -DREGEX_BACKEND=builtin -DUSE_BUNDLED_ZLIB=ON \
	      -DCMAKE_C_FLAGS='$(PREFIX_MAP)' -DCMAKE_CXX_FLAGS='$(PREFIX_MAP)'
	+cmake --build $$($(1)_GIT2_DIR)
	touch $$@
$$($(1)_OBJDIR)/mingw-git.o: $$($(1)_GIT2_LIB)
endif

# objects: the sources include embkit.hpp, which needs the headers generated by the mruby
# and OpenXLSX builds (mruby/presym/id.h, ...); main.o also prints the library versions for -v
$$($(1)_OBJDIR)/main.o: Source/main.cpp $(HEADERS) $$($(1)_MRB_LIB) $$($(1)_OXL_LIB) $(QRCODE_STAMP) $(LZ4_STAMP) $(MONO_STAMP) | $$($(1)_OBJDIR) $(DEPS_SRC)
	$$($(1)_CXX) $$($(1)_CXXFLAGS) -DEMBKIT_OPENXLSX_VERSION='"$(OPENXLSX_VERSION)"' -DEMBKIT_QRCODE_VERSION='"$(QRCODE_VERSION)"' -DEMBKIT_MONO_VERSION='"$(MONO_VERSION)"' -c -o $$@ $$<
$$($(1)_OBJDIR)/%.o: Source/%.cpp $(HEADERS) $$($(1)_MRB_LIB) $$($(1)_OXL_LIB) | $$($(1)_OBJDIR) $(DEPS_SRC)
	$$($(1)_CXX) $$($(1)_CXXFLAGS) -c -o $$@ $$<
$$($(1)_OBJDIR)/%.o: $(GEN)/%.c | $$($(1)_OBJDIR) $(DEPS_SRC)
	$$($(1)_CXX) $$($(1)_CXXFLAGS) -c -o $$@ $$<
$$($(1)_OBJDIR)/%.o: Source/%.c | $$($(1)_OBJDIR)
	$$($(1)_CC) $$($(1)_CFLAGS) -c -o $$@ $$<
$$($(1)_OBJDIR)/help.o: Source/help.s Source/help.txt $(GEN)/help.txt.compress $(GEN)/test.compress $(GEN)/license.compress $(GEN)/scripts.compress | $$($(1)_OBJDIR)
	$$($(1)_CC) -c $$($(1)_ASFLAGS) -Wa,-I,Source -Wa,-I,$(GEN) -o $$@ $$<
$$($(1)_OBJDIR)/qrcodegen.o: $(QRCODE_SRC) $(QRCODE_STAMP) | $$($(1)_OBJDIR)
	$$($(1)_CXX) $$($(1)_CXXFLAGS) -c -o $$@ $$<
$$($(1)_OBJDIR)/lz4.o: $(LZ4_SRC) $(LZ4_STAMP) | $$($(1)_OBJDIR)
	$$($(1)_CC) $$($(1)_CFLAGS) -c -o $$@ $$<
$$($(1)_OBJDIR)/monocypher.o: $(MONO_SRC) $(MONO_STAMP) | $$($(1)_OBJDIR)
	$$($(1)_CC) $$($(1)_CFLAGS) -c -o $$@ $$<
endef
$(foreach t,$(TARGETS),$(eval $(call TARGET_RULES,$(t))))
$(eval $(call TARGET_RULES,raspi32))
