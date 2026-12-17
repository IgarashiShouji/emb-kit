#
# smon build (all targets are built on a Linux PC)
#
#   make            build all targets: linux, windows, raspi
#   make linux      Linux (x86_64)          -> build/linux/smon
#   make windows    Windows (x86_64, MXE)   -> build/windows/smon.exe
#   make raspi      Raspberry Pi (aarch64)  -> build/raspi/smon
#   make clean      remove build/
#   make help       show all targets and options
#
# Every binary is statically linked: copy the one file to the target and run it.
#

# ------------------------------------------------------------------------------------------ options
# CPU specific optimization (off by default), e.g. LINUX_MARCH=-march=native RASPI_MARCH=-mcpu=cortex-a76
LINUX_MARCH   ?=
RASPI_MARCH   ?=
# toolchains
MXE_DIR        ?= /opt/mxe
LINUX_PREFIX   ?=
WINDOWS_PREFIX ?= x86_64-w64-mingw32.static-
RASPI_PREFIX   ?= aarch64-unknown-linux-gnu-
HOST_CC        ?= gcc

export PATH := $(MXE_DIR)/usr/bin:$(PATH)

# ------------------------------------------------------------------------------------------ third party sources
MRUBY_VERSION    := 3.3.0
OPENXLSX_COMMIT  := f85f7f1bd632094b5d78d4d1f575955fc3801886
QRCODE_VERSION   := v1.8.0
LZ4_VERSION      := v1.10.0

MRUBY_SRC    := mruby/Rakefile
OPENXLSX_SRC := OpenXLSX/CMakeLists.txt
QRCODE_SRC   := QR-Code-generator/cpp/qrcodegen.cpp
LZ4_SRC      := lz4/lib/lz4.c
MYUTIL_SRC   := MyUtilities/Include/Entity.hpp
DEPS_SRC     := $(MRUBY_SRC) $(OPENXLSX_SRC) $(QRCODE_SRC) $(LZ4_SRC) $(MYUTIL_SRC)

# ------------------------------------------------------------------------------------------ targets
TARGETS := linux windows raspi

linux_PREFIX     := $(LINUX_PREFIX)
linux_EXE        := smon
linux_OPT        := -O3 $(LINUX_MARCH)
linux_PLATFORM   := linux-api.o linux-termios2.o
linux_MRUBY      := host
linux_TOOLCHAIN  :=
linux_LIBS       := -lpthread
linux_ASFLAGS    := -Wa,--noexecstack
linux_STRIP      :=

windows_PREFIX    := $(WINDOWS_PREFIX)
windows_EXE       := smon.exe
windows_OPT       := -Os
windows_PLATFORM  := mingw-api.o mingw-SerialControl.o
windows_MRUBY     := cross-mingw
windows_TOOLCHAIN := -DCMAKE_TOOLCHAIN_FILE=$(CURDIR)/cmake/windows.cmake
windows_LIBS      := -lpthread -liconv -lsetupapi -lhid -lksguid -lole32 -lwinmm -ldsound -lws2_32
windows_ASFLAGS   :=
windows_STRIP     := yes

raspi_PREFIX     := $(RASPI_PREFIX)
raspi_EXE        := smon
raspi_OPT        := -O3 $(RASPI_MARCH)
raspi_PLATFORM   := linux-api.o linux-termios2.o
raspi_MRUBY      := cross-aarch64
raspi_TOOLCHAIN  := -DCMAKE_TOOLCHAIN_FILE=$(CURDIR)/cmake/raspi.cmake
raspi_LIBS       := -lpthread
raspi_ASFLAGS    := -Wa,--noexecstack
raspi_STRIP      := yes

# mruby config file of each mruby build (host = Linux)
MRUBY_CONFIG_host          := mruby-config/host.rb
MRUBY_CONFIG_cross-mingw   := mruby-config/windows.rb
MRUBY_CONFIG_cross-aarch64 := mruby-config/raspi.rb

# ------------------------------------------------------------------------------------------ common
GEN     := build/gen
TOOLS   := build/tools
MRBC    := mruby/build/host/bin/mrbc
HEADERS := $(wildcard Include/*.hpp)
COMMON_OBJS := main.o default_options.o default_script.o help.o qrcodegen.o lz4.o Entity.o MyUtilities.o MyConsole.o

.PHONY: all $(TARGETS) clean $(addprefix clean-,$(TARGETS)) deps doc help
.DELETE_ON_ERROR:

all: $(TARGETS)

help:
	@echo 'make [TARGET...] [OPTION=VALUE...]'
	@echo ''
	@echo 'targets:'
	@echo '  all (default)   linux, windows and raspi'
	@echo '  linux           build/linux/smon        Linux x86_64'
	@echo '  windows         build/windows/smon.exe  Windows x86_64 (MXE)'
	@echo '  raspi           build/raspi/smon        Raspberry Pi aarch64'
	@echo '  deps            download third party sources'
	@echo '  doc             doxygen document'
	@echo '  clean           remove build/'
	@echo '  clean-linux / clean-windows / clean-raspi'
	@echo ''
	@echo 'options:'
	@echo '  LINUX_MARCH=-march=native     CPU specific optimization for linux'
	@echo '  RASPI_MARCH=-mcpu=cortex-a76  CPU specific optimization for raspi (Raspberry Pi 5)'
	@echo '  MXE_DIR=$(MXE_DIR)'

clean:
	rm -rf build

doc:
	doxygen Doxyfile

deps: $(DEPS_SRC)

# ------------------------------------------------------------------------------------------ third party download
$(MRUBY_SRC):
	git clone --branch $(MRUBY_VERSION) https://github.com/mruby/mruby.git mruby
$(OPENXLSX_SRC):
	git clone https://github.com/troldal/OpenXLSX.git OpenXLSX
	git -C OpenXLSX checkout -q $(OPENXLSX_COMMIT)
$(QRCODE_SRC):
	git clone --branch $(QRCODE_VERSION) https://github.com/nayuki/QR-Code-generator.git QR-Code-generator
$(LZ4_SRC):
	git clone --branch $(LZ4_VERSION) https://github.com/lz4/lz4.git lz4
$(MYUTIL_SRC):
	git clone https://github.com/IgarashiShouji/MyUtilities.git MyUtilities
MyUtilities/Source/Entity.cpp MyUtilities/Source/MyUtilities.c MyUtilities/Source/MyConsole.c: | $(MYUTIL_SRC)

# ------------------------------------------------------------------------------------------ mruby
# one mruby tree is shared by all targets: minirake runs are serialized with flock
define MRUBY_RULES
mruby/build/$(1)/lib/libmruby.a: $(MRUBY_SRC) mruby-config/host.rb $(MRUBY_CONFIG_$(1))
	flock mruby/.make.lock sh -c 'cd mruby && MRUBY_CONFIG=$(CURDIR)/$(MRUBY_CONFIG_$(1)) ruby minirake -m'
	touch $$@
endef
$(foreach m,host cross-mingw cross-aarch64,$(eval $(call MRUBY_RULES,$(m))))

$(MRBC): mruby/build/host/lib/libmruby.a
	@test -x $@

# ------------------------------------------------------------------------------------------ generated sources
$(GEN) $(TOOLS):
	mkdir -p $@

$(GEN)/%.c: Source/%.rb $(MRBC) | $(GEN)
	$(MRBC) -B$* -o $@ $<

# help text for --help-misc: help.txt + test1.rb in one LZ4 block
$(TOOLS)/lz4pack: tools/lz4pack.c $(LZ4_SRC) | $(TOOLS)
	$(HOST_CC) -O2 -I lz4/lib -o $@ tools/lz4pack.c $(LZ4_SRC)
$(GEN)/help.txt.compress: Source/help.txt test-script/test1.rb $(TOOLS)/lz4pack | $(GEN)
	$(TOOLS)/lz4pack $@ Source/help.txt test-script/test1.rb

# ------------------------------------------------------------------------------------------ per target rules
define TARGET_RULES
$(1)_CXX      := $$($(1)_PREFIX)g++
$(1)_CC       := $$($(1)_PREFIX)gcc
$(1)_DIR      := build/$(1)
$(1)_OBJDIR   := build/$(1)/obj
$(1)_BIN      := build/$(1)/$$($(1)_EXE)
$(1)_OXL_DIR  := build/$(1)/OpenXLSX
$(1)_OXL_LIB  := build/$(1)/OpenXLSX/output/libOpenXLSX.a
$(1)_MRB_LIB  := mruby/build/$$($(1)_MRUBY)/lib/libmruby.a
$(1)_INC      := -I Include -I MyUtilities -I MyUtilities/Include \
                 -I mruby/include -I mruby/build/$$($(1)_MRUBY)/include \
                 -I OpenXLSX/OpenXLSX -I OpenXLSX/OpenXLSX/headers -I $$($(1)_OXL_DIR)/OpenXLSX \
                 -I OpenXLSX/Examples/external/nowide/include -I QR-Code-generator/cpp -I lz4/lib
$(1)_CFLAGS   := -g -pipe $$($(1)_OPT) --input-charset=UTF-8 --exec-charset=UTF-8
$(1)_CXXFLAGS := -std=c++17 $$($(1)_CFLAGS) $$($(1)_INC)
$(1)_OBJS     := $$(addprefix $$($(1)_OBJDIR)/,$(COMMON_OBJS) $$($(1)_PLATFORM))

$(1): $$($(1)_BIN)

clean-$(1):
	rm -rf $$($(1)_DIR)

$$($(1)_OBJDIR):
	mkdir -p $$@

$$($(1)_BIN): $$($(1)_OBJS) $$($(1)_MRB_LIB) $$($(1)_OXL_LIB)
	$$($(1)_CXX) -static -o $$@ $$($(1)_OBJS) -L mruby/build/$$($(1)_MRUBY)/lib -L $$($(1)_OXL_DIR)/output -lmruby -lOpenXLSX $$($(1)_LIBS)
	$$(if $$($(1)_STRIP),$$($(1)_PREFIX)strip $$@)

# OpenXLSX: built with cmake in build/<target>/OpenXLSX
$$($(1)_OXL_LIB): $(OPENXLSX_SRC)
	cmake -S OpenXLSX -B $$($(1)_OXL_DIR) $$($(1)_TOOLCHAIN) -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="-include cstdint"
	+cmake --build $$($(1)_OXL_DIR) --target OpenXLSX
	touch $$@

# objects (main.o also needs the headers generated by the mruby and OpenXLSX builds)
$$($(1)_OBJDIR)/main.o: Source/main.cpp $(HEADERS) $$($(1)_MRB_LIB) $$($(1)_OXL_LIB) | $$($(1)_OBJDIR) $(DEPS_SRC)
	$$($(1)_CXX) $$($(1)_CXXFLAGS) -c -o $$@ $$<
$$($(1)_OBJDIR)/%.o: Source/%.cpp $(HEADERS) | $$($(1)_OBJDIR) $(DEPS_SRC)
	$$($(1)_CXX) $$($(1)_CXXFLAGS) -c -o $$@ $$<
$$($(1)_OBJDIR)/%.o: $(GEN)/%.c | $$($(1)_OBJDIR) $(DEPS_SRC)
	$$($(1)_CXX) $$($(1)_CXXFLAGS) -c -o $$@ $$<
$$($(1)_OBJDIR)/%.o: Source/%.c | $$($(1)_OBJDIR)
	$$($(1)_CC) $$($(1)_CFLAGS) -c -o $$@ $$<
$$($(1)_OBJDIR)/help.o: Source/help.s Source/help.txt $(GEN)/help.txt.compress | $$($(1)_OBJDIR)
	$$($(1)_CC) -c $$($(1)_ASFLAGS) -Wa,-I,Source -Wa,-I,$(GEN) -o $$@ $$<
$$($(1)_OBJDIR)/qrcodegen.o: $(QRCODE_SRC) | $$($(1)_OBJDIR)
	$$($(1)_CXX) $$($(1)_CXXFLAGS) -c -o $$@ $$<
$$($(1)_OBJDIR)/lz4.o: $(LZ4_SRC) | $$($(1)_OBJDIR)
	$$($(1)_CC) $$($(1)_CFLAGS) -c -o $$@ $$<
$$($(1)_OBJDIR)/Entity.o: MyUtilities/Source/Entity.cpp | $$($(1)_OBJDIR)
	$$($(1)_CXX) $$($(1)_CXXFLAGS) -c -o $$@ $$<
$$($(1)_OBJDIR)/%.o: MyUtilities/Source/%.c | $$($(1)_OBJDIR)
	$$($(1)_CC) $$($(1)_CFLAGS) -std=c99 -I MyUtilities -I MyUtilities/Include -c -o $$@ $$<
endef
$(foreach t,$(TARGETS),$(eval $(call TARGET_RULES,$(t))))
