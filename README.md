# embkit (ekit)

`ekit` is a command line tool for embedded development on the PC side.
It monitors half duplex serial lines, sends test data, calculates checksums,
converts data, and runs test sequences written in mruby.

~~~text
ekit SUBCOMMAND [options] [arguments]
~~~

It runs on Linux (x86_64), Windows (x86_64), Windows XP (i686) and Raspberry Pi (aarch64).
Each one is a single statically linked executable: copy the file and run it.
The built packages are on the [Releases](https://github.com/IgarashiShouji/emb-kit/releases) page.
Called `smon`, the same executable takes the command line of smon, the tool it grew from
([smon command line](#smon-command-line)).

## Contents

- [Features](#features)
- [Build](#build)
- [Install](#install)
- [Self test](#self-test)
- [Development and test environment](#development-and-test-environment)
- [Usage](#usage)
  - [Sub commands](#sub-commands)
  - [Serial monitor (`mon`)](#serial-monitor-mon)
    - [Frame gaps and real time](#frame-gaps-and-real-time-linux-raspberry-pi)
  - [One shot send (`send`)](#one-shot-send-send)
  - [File transfer (`xmodem`, `ymodem`)](#file-transfer-xmodem-ymodem)
  - [HART frames (`hart`)](#hart-frames-hart)
  - [Utilities (`crc`, `qr`, `ports`, `version`)](#utilities-crc-qr-ports-version)
  - [Data conversion (`conv`, `csv`, `bin`, `hex2bin`)](#data-conversion-conv-csv-bin-hex2bin)
  - [GPIO, I2C, SPI (`gpio`, `i2c`, `spi`)](#gpio-i2c-spi-gpio-i2c-spi)
  - [Diff of git revisions as SVG (`gitdiff`)](#diff-of-git-revisions-as-svg-gitdiff)
  - [Binary editor (`edit`)](#binary-editor-edit)
  - [smon command line](#smon-command-line)
- [mruby scripting](#mruby-scripting)
  - [Script pack (`pack`)](#script-pack-pack)
    - [Encrypted pack](#encrypted-pack)
- [A Raspberry Pi as a MODBUS RTU monitor](#a-raspberry-pi-as-a-modbus-rtu-monitor)
  - [Set up of a Raspberry Pi only for monitoring](#set-up-of-a-raspberry-pi-only-for-monitoring)
- [Known issues](#known-issues)
- [Repository layout](#repository-layout)
- [License](#license)

## Features

- Monitor several serial ports at the same time, with a time stamp and gap / time out events
- Send data from the keyboard while monitoring, or as a one shot command
- RTS control for RS-485 style half duplex lines
- File transfer with XMODEM (128 / 1K, CRC or checksum) and YMODEM (names and sizes, several files)
- CRC32 / CRC16 (MODBUS) / CRC8 / checksum / XOR sum
- Data conversion between hex data and values (8 to 64 bit integers, float, double, text),
  for log files, binary files and CSV (bin2format)
- GPIO, I2C and SPI of Linux / Raspberry Pi, from the command line and from mruby
- Binary editor (interactive) and QR code (SVG) generator
- Diff of two git revisions as SVG files, side by side, in any text encoding (UTF-8, CP932, GB18030, ...);
  the Windows binary reads the repository itself, without the git command
- mruby scripting for test sequences, with binary, regexp, thread, serial, GPIO / I2C / SPI and xlsx classes

## Build

All targets are built on a Linux PC. Windows and Raspberry Pi are cross builds.

### Requirements

| Target | Toolchain | Notes |
| --- | --- | --- |
| all | `make`, `cmake`, `git`, `ruby`, `flock`, `curl`, `gcc` / `g++` (C++17) | `ruby` runs the mruby build, `curl` downloads libiconv |
| `linux` | host `gcc` / `g++` | static glibc and libstdc++ (`libc.a`, `libstdc++.a`) |
| `windows` | [MXE](https://mxe.cc/) `x86_64-w64-mingw32.static` (in `/opt/mxe`) | |
| `winxp` | MXE `i686-w64-mingw32.static` | Windows XP (32 bit) and later |
| `raspi` | `aarch64-unknown-linux-gnu-gcc` / `g++` (e.g. Gentoo `crossdev`) with static glibc | the libraries must be built for the oldest CPU that runs the binary (see [Raspberry Pi models](#raspberry-pi-models)) |
| `raspi32` | `armv7a-unknown-linux-gnueabihf-gcc` / `g++` with static glibc | 32 bit; not part of `make` / `make all`, not in `make dist` |

On Gentoo, the Raspberry Pi toolchains can be made with `crossdev --target aarch64-unknown-linux-gnu`
and `crossdev --target armv7a-unknown-linux-gnueabihf`.

### Make targets

~~~text
make                # linux, windows, raspi and winxp
make -j8            # the same, in parallel
make linux          # one target
make windows raspi  # some targets
make help           # all targets and options
~~~

| Target | Output |
| --- | --- |
| `linux` | `build/linux/ekit` |
| `windows` | `build/windows/ekit.exe` |
| `raspi` | `build/raspi/ekit` |
| `raspi32` | `build/raspi32/ekit` (only with `make raspi32`) |
| `winxp` | `build/winxp/ekit.exe` (see [Windows XP](#windows-xp)) |
| `deps` | download the third party sources only |
| `doc` | Doxygen document (`doxygen Doxyfile`) |
| `dist` | release packages in `build/dist`: `ekit-VERSION-linux-x86_64.tar.gz`, `ekit-VERSION-raspi-aarch64.tar.gz`, `ekit-VERSION-windows-x86_64.zip`, `ekit-VERSION-winxp-i686.zip` (the binaries, `smon`, LICENSE, THIRD-PARTY-NOTICES.txt, README.md, examples) and `SHA256SUMS` |
| `clean` | remove `build/` |
| `clean-linux`, `clean-windows`, `clean-raspi`, `clean-winxp` | remove one target |

Each target folder also gets `smon` (a symbolic link to `ekit`, or a copy of `ekit.exe`
on Windows). The binary is stripped; `build/<target>/obj/ekit` (`ekit.exe`) is the same binary
with the debug information (for gdb). The [self test](#self-test) is in the binary.
The same source gives the same binaries wherever it is built: the source paths in the objects
are relative to the repository (`-ffile-prefix-map`), and the files of the self test are sorted.

| Option | Default | Meaning |
| --- | --- | --- |
| `LINUX_MARCH` | (none) | CPU specific optimization for `linux`, e.g. `LINUX_MARCH=-march=native` |
| `RASPI_MARCH` | (none) | CPU specific optimization for `raspi`, e.g. `RASPI_MARCH=-mcpu=cortex-a76` (Raspberry Pi 5 only) |
| `RASPI32_MARCH` | (none) | CPU specific optimization for `raspi32` |
| `MXE_DIR` | `/opt/mxe` | MXE install directory |
| `WINDOWS_PREFIX` | `x86_64-w64-mingw32.static-` | Windows toolchain prefix |
| `WINXP_PREFIX` | `i686-w64-mingw32.static-` | Windows XP toolchain prefix |
| `RASPI_PREFIX` | `aarch64-unknown-linux-gnu-` | Raspberry Pi toolchain prefix |
| `RASPI32_PREFIX` | `armv7a-unknown-linux-gnueabihf-` | Raspberry Pi 32 bit toolchain prefix |

Without the `*_MARCH` options, the binaries run on any CPU of the architecture.

### Third party sources

`make` downloads these into the repository directory on the first build (they are not committed):

| Directory | Source | Version |
| --- | --- | --- |
| `mruby/` | <https://github.com/mruby/mruby> | 4.1.1 (with its submodule Prism) |
| `OpenXLSX/` | <https://github.com/troldal/OpenXLSX> | v0.5.1 |
| `QR-Code-generator/` | <https://github.com/nayuki/QR-Code-generator> | v1.8.0 |
| `lz4/` | <https://github.com/lz4/lz4> | v1.11.1 |
| `Monocypher/` | <https://github.com/LoupVaillant/Monocypher> | 4.0.2 ([encrypted pack](#encrypted-pack)) |
| `MyUtilities/` | <https://github.com/IgarashiShouji/MyUtilities> | 6aa9c56 (Rev1.00.00; only the header `Entity.hpp` for `CalcCRC16`, nothing of it is compiled or linked) |
| `libgit2/` | <https://github.com/libgit2/libgit2> | v1.9.8 (Windows only) |
| `libiconv/` | <https://ftp.gnu.org/gnu/libiconv/> | 1.19 (release archive, checked with its SHA-256) |

The versions are set at the top of the `Makefile` (`MRUBY_VERSION`, `OPENXLSX_VERSION`, ..., `MONO_VERSION`, `MYUTIL_VERSION`).
After changing one, `make` checks out that version in the existing clone and rebuilds what uses it
(`<directory>/.embkit-version` records the version that is checked out).

Fixes for a third party version are kept in `patches/<directory>/<version>-*.patch` and are
applied after the checkout (now: mruby 4.1.1, writing to `NUL` on Windows).

mruby is built for each target in `mruby/build/` with the settings in `mruby-config/`.
OpenXLSX is built in `build/<target>/OpenXLSX/` as one static library together with its
dependencies pugixml and miniz, which cmake downloads in the versions that OpenXLSX pins
(and nowide for Windows).
libiconv is built for each target in `build/<target>/libiconv/` (a static library: the
encodings do not depend on the system), and libgit2 for Windows in `build/windows/libgit2/`
without network support (no HTTPS, no SSH: it only reads a repository).

## Install

Copy the one file to the target machine. No other files are needed.
Make `smon` as a link (or a copy) of it if you use the smon command line.

~~~text
scp build/raspi/ekit pi@raspberrypi:~/bin/
ssh pi@raspberrypi 'cd ~/bin && ln -sf ekit smon'
~~~

- Linux / Raspberry Pi: the user needs read/write access to the serial device,
  e.g. add the user to the `dialout` (or `uucp`) group, or `sudo chmod a+rw /dev/ttyUSB0`.
- Raspberry Pi: the binary needs Linux kernel 6.1 or later.
- Windows: give the port as `COMn` (`COM10` and above are opened as `\\.\COM10` automatically).

## Self test

The self test is in the binary (LZ4 compressed, like the `--help-misc` text): copy `ekit`
(`ekit.exe`) and `smon` to the target machine and run `ekit test` there.
It lists which features work in that environment.

~~~text
scp build/raspi/ekit pi@raspberrypi:~/bin/     # smon: ln -s ekit ~/bin/smon
ssh pi@raspberrypi ~/bin/ekit test             # Linux / Raspberry Pi
ekit test                                      # Windows
~~~

`ekit test` writes the scripts to a temporary directory, runs them and removes the directory.

| Command | Meaning |
| --- | --- |
| `ekit test [PORT_A [PORT_B]]` | run the self test |
| `ekit test -d DIR [PORT_A [PORT_B]]` | run it in `DIR` and keep the scripts, `work/` and `result.txt` there |
| `ekit test -x DIR` | write the scripts to `DIR` only (no run): an example for your own scripts; `ekit run DIR/run.rb` runs them |
| `ekit test -l` | list the files of the self test |

Each check prints one line, and the summary lists the checks that did not pass:

~~~text
[INFO] env      platform  (Linux aarch64 (Raspberry Pi 5 Model B Rev 1.0))
[OK  ] binedit  set / get
[OK  ] serial   open (no port): RuntimeError  (RuntimeError: open: /dev/ttyEMBKIT-NONE: No such file or directory)
[SKIP] serial   send / receive  (no port given: ...)

summary: 113 OK, 0 NG, 1 SKIP
~~~

| Mark | Meaning |
| --- | --- |
| `OK` | works |
| `NG` | does not work (the exit status is 1) |
| `SKIP` | not tested here (e.g. no serial port given) |
| `INFO` | environment: version, platform, serial ports |

With `-d DIR`, the same lines are written to `DIR/result.txt` to keep a record, and temporary
files go to `DIR/work/`.

Serial ports are tested only when given on the command line (same strings as for `ekit mon`):

| Command | Test |
| --- | --- |
| `ekit test` | no serial port |
| `ekit test /dev/ttyUSB0` | loop back: connect TX and RX of the port |
| `ekit test /dev/ttyUSB0 /dev/ttyUSB1` | two ports connected to each other (null modem cable); also XMODEM / YMODEM transfers from the first to the second |
| `ekit test COM3 COM4` | the same on Windows |

GPIO, I2C and SPI are tested with a device only when these environment variables are set
(without them, only the checks that do not touch a device are done):

| Variable | Test |
| --- | --- |
| `EKIT_TEST_GPIO=OUT[,IN]` | drive pin `OUT` 1 and 0; `IN`: a pin connected to `OUT` (levels and edges) |
| `EKIT_TEST_I2C=BUS,ADDR[,REG]` | scan and read the device at `ADDR`; `REG`: a register that may be written (the value read is written back) |
| `EKIT_TEST_SPI=DEV[,loop]` | transfers; `loop`: MOSI and MISO are connected (the data comes back) |

~~~text
EKIT_TEST_GPIO=23,24 EKIT_TEST_I2C=1,0x08,0x04 EKIT_TEST_SPI=0.0,loop ekit test
~~~

The test environment of this command (Raspberry Pi 5, a GreenPAK SLG46826V on I2C and two jumpers);
the [examples](examples/README.md) use the same wiring:

![Test setup: Raspberry Pi 5 with an SLG46826V on I2C-1, jumpers GPIO23-GPIO24 and MOSI-MISO](doc/test-setup.svg)

The jumpers can also be replaced by the GreenPAK: wire it as in the
[GreenPAK check environment](examples/README.md#sample-designs)
and load the sample design SLG46826V_nvm2 (MOSI -> MISO, GPIO24 -> GPIO23) into its registers.
GPIO23 is then an output of the GreenPAK, so GPIO24 is the pin driven:

~~~text
ekit run examples/greenpak.rb SLG46826 1 ram examples/SLG46826V_nvm2.txt
EKIT_TEST_GPIO=24,23 EKIT_TEST_I2C=1,0x08,0x04 EKIT_TEST_SPI=0.0,loop ekit test
~~~

The test scripts are `test/run.rb` (framework and summary) and `test/t_*.rb` (one file for each
area: ekit sub commands, bin2format, smon command line, Core, BinEdit, CppRegexp, WorkerThread, OpenXLSX, Smon,
GPIO / I2C / SPI, XMODEM / YMODEM, the register definitions of `examples/modbus_monitor.rb`).
`make` puts them into the binary (`tools/lz4pack -a`; `examples/modbus_monitor.rb` too, as
`examples/modbus_monitor.rb` in the archive). They can also be run from the source
tree: `build/linux/ekit run test/run.rb [PORT_A [PORT_B]]`.

## Development and test environment

The environment where embkit is built and tested (December 2026, Rev1.00.00).
Other versions may work; these are the ones known to work.

### Build PC (Linux)

Gentoo Linux amd64 (profile `default/linux/amd64/23.0/desktop/systemd`), kernel 6.18.65.
All four targets are built here (`make -j8`); the Linux self test runs here and the Windows
self test runs with wine.

| Package (Gentoo) | Version | Used for |
| --- | --- | --- |
| `sys-devel/gcc` | 16.2.1_p20260926 | `linux` target (C++17) |
| `sys-libs/glibc` | 2.43-r4 | `linux` target: static `libc.a` |
| `sys-devel/binutils` | 2.47 | |
| `dev-build/cmake` | 4.3.5 (3.28.1 also used) | OpenXLSX, libgit2 |
| `dev-lang/ruby` | 3.3.14 | the mruby build |
| `dev-build/make` | 4.4.1 | |
| `dev-vcs/git` | 2.56.1 | sources, `ekit gitdiff` on Linux |
| `net-misc/curl` | 8.23.0 | downloads libiconv |
| `sys-apps/util-linux` | 2.42.3 | `flock` |
| `sys-devel/crossdev` | 20260623 | the Raspberry Pi toolchain |
| `app-emulation/wine-proton` | 11.0.2e (USE `-abi_x86_32`) | Windows self test (optional) |
| `net-misc/socat` | 1.8.1.3 | a pair of virtual serial ports for tests (optional) |
| `app-text/doxygen` | 1.16.1 | `make doc` (optional) |

~~~text
emerge --ask sys-devel/crossdev dev-lang/ruby dev-build/cmake dev-vcs/git net-misc/curl
emerge --ask app-emulation/wine-proton net-misc/socat app-text/doxygen     # optional
~~~

Raspberry Pi toolchain (`crossdev`; a local overlay is needed for its packages):

~~~text
crossdev --target aarch64-unknown-linux-gnu
~~~

| Package | Version | USE (`/etc/portage/package.use`) |
| --- | --- | --- |
| `cross-aarch64-unknown-linux-gnu/gcc` | 16.2.1_p20260926 | `-sanitize -multilib` (and the other languages off) |
| `cross-aarch64-unknown-linux-gnu/glibc` | 2.44-r4 | `-multilib`: static `libc.a` is linked into `build/raspi/ekit` |
| `cross-aarch64-unknown-linux-gnu/binutils` | 2.47 | `-multilib` |
| `cross-aarch64-unknown-linux-gnu/linux-headers` | 7.1 | `-multilib` |

Windows toolchain: [MXE](https://mxe.cc/) in `/opt/mxe` (commit 53a0021a, 2025-05-22),
GCC 11.5.0, targets `x86_64-w64-mingw32.static` and `i686-w64-mingw32.static` (`winxp`). Only the compiler is needed from MXE
(libgit2, libiconv, OpenXLSX, lz4 and mruby are built by `make` from the sources in this repository):

~~~text
git clone https://github.com/mxe/mxe.git /opt/mxe
cd /opt/mxe && make MXE_TARGETS='x86_64-w64-mingw32.static i686-w64-mingw32.static' gcc
~~~

### Raspberry Pi

`build/raspi/ekit` is static: it needs no library on the Pi, only the kernel interfaces below.

| Item | Version / setting |
| --- | --- |
| Board | Raspberry Pi 5 Model B Rev 1.0 |
| OS | Gentoo Linux arm64 (profile `default/linux/arm64/23.0/systemd`), systemd 255.7 |
| Kernel | 6.6.21-v8-16k+ (Raspberry Pi kernel) |
| glibc | 2.39-r6 (not used by ekit: it is linked statically) |
| Packages | `sys-apps/raspberrypi-utils` 0_p20240203 (`pinctrl`), `dev-libs/libgpiod` 1.6.4 (not needed by ekit) |

`/boot/config.txt`:

~~~text
disable_overscan=1
dtparam=audio=on
dtparam=i2c_arm=on      # I2C-1 on J8 pin 3 (SDA) / 5 (SCL): /dev/i2c-1
dtparam=spi=on          # SPI0 on J8 pin 19 / 21 / 23 / 24 / 26: /dev/spidev0.0, /dev/spidev0.1
dtparam=uart0=on        # UART0 on J8 pin 8 (TXD, GPIO14) / 10 (RXD, GPIO15): /dev/ttyAMA0
~~~

Without `dtparam=uart0=on` the Pi 5 has only `/dev/ttyAMA10` (the debug connector), not the UART of J8.

| Device | Kernel interface used by ekit | Access (user in these groups) |
| --- | --- | --- |
| `/dev/gpiochip*` | GPIO character device, uAPI v2 (`GPIO_V2_GET_LINE_IOCTL`) | udev rule below |
| `/dev/i2c-*` | `i2c-dev` (`I2C_RDWR`) | udev rule below |
| `/dev/spidev*` | `spidev` (`SPI_IOC_MESSAGE`) | udev rule below |
| `/dev/ttyAMA0`, `/dev/ttyUSB*` | termios2 | `dialout` |

udev rule for the user's group (here `wheel`), e.g. `/etc/udev/rules.d/60-spi-i2c.rules`:

~~~text
SUBSYSTEM=="gpio", KERNEL=="gpiochip[0-9]", GROUP="wheel", MODE="0660"
SUBSYSTEM=="spidev", KERNEL=="spidev[0-9]*", GROUP="wheel", MODE="0660"
SUBSYSTEM=="i2c-dev", KERNEL=="i2c-[0-9]*", GROUP="wheel", MODE="0660"
~~~

Wiring of the self test: see [Self test](#self-test) (GreenPAK on I2C-1, GPIO23 / GPIO24, MOSI-MISO)
and, for the serial loop back, J8 pin 8 connected to pin 10:

~~~text
ekit test /dev/ttyAMA0
~~~

### Windows

`build/windows/ekit.exe` is static (no DLL). Copy `smon.exe` next to it too: the self test runs
both. The key mode and escape codes of the examples need Windows 10 / 11 (Windows Terminal or the
PowerShell console).

| Where | Self test |
| --- | --- |
| wine 11.0 (Proton) on the build PC | no serial port |
| Windows 11 (10.0.26100), Japanese (code page 932) | `ekit.exe test`, `.\ekit.exe test` and the full path, from cmd.exe and PowerShell; serial ports with [com0com](https://com0com.sourceforge.net/) (a pair of virtual ports): `ekit.exe test COM10 COM11` |

### Windows XP

`build/winxp/ekit.exe` is the same tool for 32-bit Windows, from Windows XP (SP3) on, with all
the features of the Windows binary (serial ports, mruby, OpenXLSX, `gitdiff` with libgit2).
Use the x86_64 binary on 64-bit Windows; this one is for the old PCs.

- mruby has 64-bit integers, as on the other targets.
- `Source/xp-compat.c` gives the functions of Vista and later that libgit2 and mruby use
  (`GetTickCount64`, `Fls*`, `qsort_s`, ...): the function of the system when it is there, a
  stand-in made with the functions of XP when it is not. On XP there are no symbolic links.
- The escape codes of the examples (colors, cursor) are not shown by the console of XP.

| Where | Self test |
| --- | --- |
| Windows XP SP3 (32 bit), Japanese, in qemu | `ekit.exe test`; serial ports with com0com 2.2.2.0: `ekit.exe test COM10 COM11`, `ekit.exe test COM12,9600 COM13,9600` |

## Usage

### Sub commands

| Sub command | Meaning | smon |
| --- | --- | --- |
| `ekit mon [-g ms] [-t ms] [--timer2 ms] [--timer3 ms] PORT...` | [serial monitor](#serial-monitor-mon) | `smon PORT...` |
| `ekit send [timer options] PORT [DATA...]` | [one shot send](#one-shot-send-send) | `smon -1` |
| `ekit xmodem send\|recv [options] PORT FILE` | [XMODEM file transfer](#file-transfer-xmodem-ymodem) | |
| `ekit ymodem send\|recv [options] PORT FILE...\|[DIR]` | [YMODEM file transfer](#file-transfer-xmodem-ymodem) | |
| `ekit edit` | [binary editor](#binary-editor-edit) | `smon -2`, `smon` |
| `ekit ports [--pipe \| -a \| --i2c \| --spi] [--open-list] [REGEX...]` (`comlist`) | serial ports (or named pipes, I2C buses, SPI devices) | `--comlist`, `--pipelist` |
| `ekit crc [-t crc16\|crc8\|crc32\|sum\|xsum] HEX...` | check code | `-c`, `--crc8`, `-s` |
| `ekit conv [-d] [-f FILE \| -x HEX] ARG...` | [hex data to values](#data-conversion-conv-csv-bin-hex2bin) | `-F`, `-f`; bin2format `-m conv` |
| `ekit csv [-f FILE] FORMAT` | values (CSV) to hex data | bin2format `-m csv` |
| `ekit bin [-a] FILE [ADDR:FORMAT[:COUNT]...]` | binary file as values | bin2format `-m bin` |
| `ekit hex2bin [-f FILE] OUTFILE` | hex data to a binary file | bin2format `-m out` |
| `ekit gpio [options] chips\|get\|set\|wait ...` | [GPIO](#gpio-i2c-spi-gpio-i2c-spi) (Linux) | |
| `ekit i2c BUS scan`, `ekit i2c BUS,ADDRESS DATA\|r:N...` | [I2C](#gpio-i2c-spi-gpio-i2c-spi) (Linux) | |
| `ekit spi [-s HZ] [-m MODE] DEVICE DATA [r:N]...` | [SPI](#gpio-i2c-spi-gpio-i2c-spi) (Linux) | |
| `ekit gitdiff [options] A B [REGEX...]` | [diff of git revisions as SVG](#diff-of-git-revisions-as-svg-gitdiff) | |
| `ekit qr TEXT` | QR code (SVG) | `-3` |
| `ekit run [timer options] [-k PASSWORD] SCRIPT[,SCRIPT...] [ARGS...]` | [mruby script](#mruby-scripting) (`SCRIPT`: a `.rb` file or a [pack](#script-pack-pack); `-k`: the password of an [encrypted pack](#encrypted-pack)) | `-m` |
| `ekit pack [-k PASSWORD \| -e] PACK.lz4 FILE\|DIR...`, `ekit pack [-k PASSWORD] -l\|-x DIR PACK` | [script pack](#script-pack-pack): scripts in one LZ4 file, [encrypted](#encrypted-pack) with `-k` / `-e` | |
| `ekit test [-l \| -x DIR \| -d DIR] [PORT_A [PORT_B]]` | [self test](#self-test) in the binary | |
| `ekit version` (`-v`) | versions | `-v` |
| `ekit license [-t]` | [license](#license) of ekit and of the software in it | |
| `ekit help [SUBCOMMAND \| misc]` (`-h`) | help; `misc`: examples and the mruby test script | `-h`, `--help-misc` |

- `ekit SUBCOMMAND -h` shows the options of the sub command.
- Without a sub command, `ekit` prints the help and the exit status is 1.
- `smon -F 3F800000` is `ekit conv -x 3F800000 F` (the value is printed with 7 digits:
  `1.0000000`).

### Serial monitor (`mon`)

~~~text
ekit mon [-g ms] [-t ms] [--timer2 ms] [--timer3 ms] PORT[,SETTING...] [PORT[,SETTING...]...]
~~~

~~~text
ekit mon /dev/ttyUSB0,9600,none,one /dev/ttyUSB1
ekit.exe mon COM10,1200,odd,one COM12,19200,none,two COM14,9600,odd,one,GAP=20,TO1=100,TO2=200,TO3=500
~~~

`PORT` is a device file (`/dev/ttyUSB0`, `/dev/pts/3`) on Linux and Raspberry Pi, or `COMn` on Windows.
On Linux it can also be an [I2C or SPI device](#i2c-and-spi-ports-linux).
`SETTING`s follow the port, separated by commas. Upper and lower case are the same.

| Setting | Meaning | Default |
| --- | --- | --- |
| a number (`9600`, `115200`, `250000`, ...) | baud rate. Linux / Raspberry Pi also accept rates that are not standard | `1200` |
| `none`, `even`, `odd` | parity | `odd` |
| `one`, `two` | stop bits | `one` |
| `rts`, `rts=true`, `rts=false` | RTS control: RTS is on while sending, and off while receiving | `rts=true` |
| `GAP=ms` | gap time out: end of a frame; ms with up to one decimal (0.1 ms steps, e.g. `GAP=1.2`; more decimals are rounded) | `30` (or `-g`) |
| `TO1=ms`, `TO2=ms`, `TO3=ms` | time out 1 / 2 / 3 after the last received byte (0.1 ms steps too) | `300`, `500`, `1000` (or `-t`, `--timer2`, `--timer3`) |
| `cpu=N` | Linux: the receiver thread of the port runs on CPU `N` only, with `SCHED_FIFO` (see [frame gaps and real time](#frame-gaps-and-real-time-linux-raspberry-pi)); a message if it cannot be done | none |
| `lowlat`, `lowlat=false` | Linux: sets the low latency flag of the port (`ASYNC_LOW_LATENCY`) when it is opened, left on at close (see USB serial converters): a USB serial converter with an FTDI chip gives the data every 1 ms instead of every 16 ms (its latency timer); a driver without it is not touched | `lowlat` |

The data bits are always 8, with no flow control.
A setting that is not given takes the value of the port before it in the list
(the first port takes the default).

#### Raspberry Pi models

Checked with `ekit test` and with a loop back on the UART (TX - RX), Rev1.00.19 (#26). OS: Gentoo;
Pi 2 / 3 with a 32 bit system (`build/raspi32/ekit`), Pi 4 / 5 with a 64 bit system (`build/raspi/ekit`;
`raspi32` runs on the Pi 4 as well).

| Model | Binary | UART used | `/boot/config.txt` | Loop back pins (J8) | Kernel |
| --- | --- | --- | --- | --- | --- |
| Raspberry Pi 2 Model B | `raspi32` | `/dev/ttyAMA0` (PL011) | `enable_uart=1` | 8 - 10 | 6.18.65 |
| Raspberry Pi 3 Model B | `raspi32` | `/dev/ttyAMA0` (PL011) | `enable_uart=1`, `dtoverlay=disable-bt` (no Bluetooth) | 8 - 10 | 6.18.65 |
| Raspberry Pi 3 Model B+ | `raspi32` | `/dev/ttyAMA0` (PL011) | `enable_uart=1`, `dtoverlay=miniuart-bt`, `core_freq=250` | 8 - 10 | 6.18.65 |
| Raspberry Pi 4 Model B | `raspi`, `raspi32` | `/dev/ttyAMA5` (PL011, UART5) | `dtoverlay=uart5` (or `sudo dtoverlay uart5` until the next boot) | 32 - 33 | 6.18.65 |
| Raspberry Pi 5 | `raspi` | `/dev/ttyAMA0` (RP1 PL011) | `dtparam=uart0=on` | 8 - 10 | 6.18.50 |

- The `raspi` binary is static: the CPU that it needs is the one of the libraries it is linked with.
  Libraries built for the Pi 5 (e.g. a native Pi 5 Gentoo with `-march=native`) give a binary that stops
  with `Illegal instruction` on a Pi 4.
- The mini UART (`/dev/ttyS0`) was not checked. GPIO, I2C and SPI were checked on the Raspberry Pi 5 only.

#### Frame gaps and real time (Linux, Raspberry Pi)

A frame ends when no byte comes for `GAP` ms (#7). How well the frames are cut depends on the
platform; the Raspberry Pi is the one to use for a protocol with short gaps such as MODBUS RTU
(at 38400 bps: 0.75 ms at most inside a frame (t1.5), 1.75 ms at least between frames (t3.5)).

| Platform | How the gap is found | Accuracy (measured, `tools/gapeval`) |
| --- | --- | --- |
| Linux, Raspberry Pi | the receiver thread waits for the data and the time out together (`ppoll`, us) and reads all the bytes that are there: data that is there is never taken for a gap | the GAP event comes +0.06 ms (median) after the gap; +0.01 ms with `cpu=N` below |
| Windows 10 / 11 | a timer thread (`Sleep`, about 15.6 ms steps) | up to about 16 ms late |
| Windows XP | the same; XP is left as it is | about +-15 ms: not for gaps under some 50 ms |

**How the UARTs give the data.** After the last byte a PL011 gives the rest 32 bit times later (38400:
+0.83 ms; 2.9 characters of 11 bits, between t1.5 and t3.5 at every speed). **While bytes keep coming, it
gives them in pieces** (`tools/gapeval/chunk.c`, 64 bytes at 38400, kernel 6.18):

| Model | Piece | Time between pieces |
| --- | --- | --- |
| Raspberry Pi 2, 3B, 3B+ | 8 bytes | 2.1 ms |
| Raspberry Pi 4, 5 | 16 bytes | 4.2 ms |

(On the Raspberry Pi 5 with kernel 6.6.21 a frame of 300 bytes came in one read, #7.) So with a `GAP`
shorter than the time between pieces, **a frame longer than one piece is cut inside**.

**The FIFO level (`tools/rxfifo`, #30).** The size of a piece is the receive FIFO level of the PL011, which the
Linux driver sets to 1/2. `rxfifo` sets it to 1/8: pieces of 2 bytes every 0.5 ms on the Pi 2 / 3, 4 bytes
every 1.0 ms on the Pi 4 / 5 (38400). It is a small program for the Raspberry Pi only, not a part of ekit and not
built by `make`; it needs root (`/dev/mem`), ekit does not:

~~~sh
gcc -O2 -o rxfifo tools/rxfifo/rxfifo.c          # on the Pi, or with the cross compiler and -static
sudo ./rxfifo --hold /dev/ttyAMA0                # keep the level (and the port open) until Ctrl-C
sudo ./rxfifo --wait 5 /dev/ttyAMA0              # set it once, after a program has opened the port (services)
sudo ./rxfifo --show /dev/ttyAMA0
~~~

When ekit is killed while the level is held, the port is free again after about 1 s (`rxfifo` clears the
exclusive flag that is left; in Rev1.00.20 the port stayed busy until `rxfifo` ended).

The driver sets 1/2 again when a closed port is opened, so set the level after the open, or hold the port
open. ekit can open a held port as usual (`ekit ports --open-list` shows it as in use only to root).

**MODBUS RTU at 38400 on the Raspberry Pi 2B, 3B, 3B+, 4B and 5** (#26, #30; `cpu=3` with the real time set up
below, TX - RX, frames of 8, 64 + 8, 64 + 5 and 256 + 8 bytes in turn, with and without load), `GAP=1.2`:

| FIFO level | merged frames (gap >= t3.5) | 64 and 256 byte frames cut inside |
| --- | --- | --- |
| 1/2 (the driver) | 3 / 23019 (Pi 2 / 3 under load) | always |
| 1/8 (`rxfifo`) | 0 / 11472 (2 / 2285 in an earlier run, Pi 3B+ under load) | never |

- On the Pi 4 / 5 use `GAP=1.7` (#33, #34): a rest of 3 bytes comes 1.6 ms after the last piece, so `GAP=1.2` cuts frames of 7,
  11, 15 .. bytes (the response with 1, 3, 5 .. registers), a length that is not in this table.
- On the Pi 2 / 3 use `GAP=1.2`: with 1/8, `GAP=1.5` merged frames after a 5 byte frame on the Pi 3B+ (44 / 2291).
- On the Pi 4 / 5 with 1/8, 14 .. 21 of 400 frames were cut inside with 64 + 5 bytes, all of them beside a gap
  under t1.5 (0.75 ms): a device that stops for a moment inside a frame may be cut there.
- Without `rxfifo`, join the pieces of a frame longer than 8 (Pi 2 / 3) or 16 bytes (Pi 4 / 5) in the script,
  by the length and the CRC. A larger `GAP` does not do it on the Pi 4 / 5: it merges short frames
  (`GAP=4.5`: 97 of 279 frames of 8 bytes).
- Other speeds were not measured with `rxfifo`.

**USB serial converters.** An FTDI chip (Linux `ftdi_sio`) keeps the received bytes for its latency
timer, 16 ms by default: the program gets them in pieces about 16 ms apart, so no gap under some
16 ms can be seen, and a long frame is cut inside. With the latency timer at 1 ms it gives them
every 1 ms (the USB frame), at most about 1 ms late. On Linux ekit sets the low latency flag
(`ASYNC_LOW_LATENCY`, any user may) when the port is opened, which makes the latency timer 1 ms
(`lowlat=false`: not touched). Since 1.00.18 the flag is left on at close, until the converter is
plugged in again or the system restarts: cleared on close (1.00.16, 1.00.17), the next open soon after
it (another program, such as the next ekit) got its first data about 250 ms late (ftdi_sio, Linux
6.6 and 6.18), so two frames 150 ms apart could come as one. `lowlat PORT off` of tools/gapeval clears
it by hand. The flag is shown by `setserial -g PORT` (`low_latency`), the latency timer that the
driver keeps for the flag off by `cat /sys/bus/usb-serial/devices/ttyUSB0/latency_timer`. With the data coming every 1 ms, `GAP` must be over 1 ms and under the gap of the
protocol: at 38400 `GAP=1.2` .. `GAP=1.5`. On Windows set the latency timer of the FTDI driver to 1 ms
by hand: Device Manager, the COM port, Properties, Port Settings, Advanced, Latency Timer (msec).

Measured with a RATOC USB-Serial Converter (FTDI, `0584:b026`) on the Raspberry Pi 5, TX and RX
connected, 38400, 8 byte frames, judged by t1.5 / t3.5 (ekit 1.00.16):

| Latency timer, GAP | split with a gap < t1.5 | merged with a gap >= t3.5 | split inside a frame |
| --- | --- | --- | --- |
| 16 ms (before 1.00.16), `GAP=2` .. `GAP=10` | 0 .. 1 / 20 | 109 .. 111 / 139 | about 25 / 200 |
| 16 ms, `GAP=20` | 0 / 20 | 139 / 139 | 0 / 200 |
| 1 ms, `GAP=1.2` or `GAP=1.5` | 0 / 20 | 0 / 139 | 0 / 200 |
| 1 ms, `GAP=1.2` or `GAP=1.5`, load | 0 / 17 .. 18 | 0 / 142 .. 150 | 0 / 200 |
| 1 ms, `GAP=2` | 0 / 20 | 47 / 139 | 0 / 200 |

**Real time set up (Raspberry Pi; root once).** It keeps the receiver on time when the other CPUs
are busy. The settings of the test Raspberry Pi 5 (Gentoo, kernel 6.6.21-v8-16k: `CONFIG_PREEMPT=y`,
`CONFIG_CPU_ISOLATION=y`, no `CONFIG_NO_HZ_FULL`, no `CONFIG_RCU_NOCB_CPU`):

| Step | Setting | Check |
| --- | --- | --- |
| 1. SCHED_FIFO without root | `/etc/security/limits.d/30-ekit-rtprio.conf`: `@dialout - rtprio 95` (the users that may open serial ports; PAM must use `pam_limits`, as `system-auth` of Gentoo does); a new login | `ulimit -r` gives `95` |
| 2. one CPU for the receiver | `/boot/cmdline.txt` (one line): add `isolcpus=3 irqaffinity=0-2`; reboot. The other programs and the interrupts stay on CPU 0 .. 2 | `cat /sys/devices/system/cpu/isolated` gives `3`; `nproc` gives `3` |
| 3. the port | `cpu=3` after the port: `ekit mon /dev/ttyAMA0,38400,none,one,GAP=1.2,cpu=3` | `ps -eLo tid,psr,cls,rtprio,comm \| grep ekit`: one thread `3 FF 95` |
| (4.) not needed | `echo f > /sys/devices/virtual/workqueue/cpumask` (kernel workers on CPU 3 too; lost at a reboot) | no effect was measured |

`cpu=N` alone (no isolation) also works: the thread is put on that CPU with SCHED_FIFO. If SCHED_FIFO
or the CPU is not allowed, a line says so on stderr and the port works as without it.
`nohz_full` and `rcu_nocbs` need a kernel built with them; they were not used.

Do not run a busy loop with SCHED_FIFO on the other CPUs: it keeps the kernel worker that gives
the received data to the programs from running (a test program did so: the data came only once a
second, when the RT throttling let the worker run).

Measured on the Raspberry Pi 5 (ttyAMA0 with TX and RX connected, 38400, 8 byte frames, the gaps
judged by t1.5 / t3.5; "load": a busy loop on every CPU that the other programs may use):

| ekit, set up | `GAP=1`: merged frames (gap >= t3.5) | `GAP=2`: merged frames | split inside a frame |
| --- | --- | --- | --- |
| 1.00.12, no set up, load | 3 / 145 | 1 / 149 | 0 |
| 1.00.14, no set up, load | 1 / 144 | 1 / 143 | 0 |
| 1.00.14, steps 1 .. 3, load | 0 / 144 | 0 / 152 | 0 |
| 1.00.14, steps 1 .. 4, load | 0 / 151 | 0 / 147 | 0 |
| any of them, no load | 0 / 139 | 0 / 139 | 0 |

`tools/gapeval` has the programs of these measurements (a sender with exact gaps, the receiver
script, the analysis); see its README.

#### I2C and SPI ports (Linux)

An I2C device or an SPI device can be a port too: it answers what is sent, so `mon`, `send` and
`Smon` show the data read as the data received, with the time.

| Port | Send | Settings |
| --- | --- | --- |
| `i2c:BUS,ADDRESS[,r=N]` | write the data to the device; `r=N`: then read `N` bytes after a repeated start | `BUS`: `1`, `i2c-1` or `/dev/i2c-1` |
| `spi:DEVICE[,HZ][,modeN][,r=N]` | full duplex transfer (as many bytes received as sent); `r=N`: write, then read `N` bytes (chip select kept active) | `DEVICE`: `0.0`, `spidev0.0` or `/dev/spidev0.0`; `HZ`: `1000000`, `500k`, `1M` (default 1 MHz); mode 0 to 3 (default 0) |

`GAP=` and `TO1=` .. `TO3=` work as for a serial port. A transfer that fails (no ACK) prints the
error and the monitor goes on.

~~~text
$ ekit send i2c:1,0x08,r=4 00 F0          # register 00, then F0: 4 bytes each
Date: 2026/12/18 00:04:11.105
        31[ms]: Send: 00 --  Rcv , TO1, TO2, TO3: (30[ms]) --> 03EC0006
      1030[ms]: Send: F0 --  Rcv , TO1, TO2, TO3: (30[ms]) --> 3E120E27
$ ekit mon i2c:1,0x08,r=2 spi:0.0         # then type 0:00 and 1:A55A (MOSI and MISO connected)
0:i2c:1,0x08,r=2:        997[ms]: Send: 00
0:i2c:1,0x08,r=2:       1026[ms]: 03EC
1:spi:0.0       :       1495[ms]: Send: A55A
1:spi:0.0       :       1525[ms]: A55A
~~~

Serial ports and these ports can be in one `mon` (e.g. `ekit mon i2c:1,0x50,r=16 /dev/ttyUSB0,9600`).

`ekit ports -a` (or `--i2c`, `--spi`) lists the I2C buses and SPI devices after the serial ports.
Only `/sys` is read: the devices on a bus are not looked for (`ekit i2c 1 scan` looks for them).

~~~text
$ ekit ports -a
/dev/ttyAMA0
/dev/ttyUSB0: FTDI_FT232R_USB_UART_A1B2C3
i2c:1: Synopsys DesignWare I2C adapter
spi:0.0
spi:0.1
spi:10.0
~~~

`--open-list` marks the ports in use with `*` (the REGEX is matched before the mark, so `^/dev/ttyUSB` still works):

~~~text
$ ekit ports -a --open-list
 /dev/ttyAMA0
*/dev/ttyUSB0: FTDI_FT232R_USB_UART_A1B2C3 (ekit 1234)
*i2c:1: Synopsys DesignWare I2C adapter (ekit 1240)
 spi:0.0

> ekit ports --open-list
*COM5: USB Serial Port (COM5)
 COM10: com0com - serial port emulator
~~~

| | Linux | Windows |
| --- | --- | --- |
| How | the processes that have the device open (`/proc/PID/fd`, as `fuser` / `lsof`); the port is not opened | the port is opened for a moment without sharing; in use if that is denied |
| Shown | `*` and the programs with their PIDs (ekit itself too) | `*` only |
| Note | the processes of other users are seen only by root | opening may change DTR / RTS (some boards reset); another program that opens the port in that moment fails |

#### Output

Each line shows the port index, the port, the time in ms, and the received data in hex or the event.
A `Date:` line is printed at the start and every minute.

~~~text
Date: 2026/12/17 14:07:44.826
0:/dev/ttyUSB1,115200:         31[ms]: GAP
0:/dev/ttyUSB1,115200:        300[ms]: TO1
0:/dev/ttyUSB1,115200:        499[ms]: TO2
0:/dev/ttyUSB1,115200:        999[ms]: TO3
0:/dev/ttyUSB1,115200:       1065[ms]: 0103000000010A
0:/dev/ttyUSB1,115200:       1335[ms]: TO1
~~~

#### Input while monitoring

Type a line and press Enter:

| Input | Action |
| --- | --- |
| `11223344`, `11 22 33 44` | send the hex data to port 0 (characters that are not hex are ignored) |
| `tx:text` | send the text as is |
| `1:11223344` | send to port 1 (the index in the port list) |
| `quit` | exit |

### One shot send (`send`)

Send each data to the port in turn and print what is received until the time outs.

~~~text
ekit send [-g ms] [-t ms] [--timer2 ms] [--timer3 ms] PORT[,SETTING...] DATA [DATA...]
~~~

~~~text
ekit send /dev/ttyUSB0,9600 0103000000010A
ekit.exe send COM11,9600,odd,one,GAP=80,TO1=100,TO2=200,TO3=500 tx:1234 11223344 01020304
~~~

`DATA` is hex (`11223344`, `'11 22 33'`) or text (`tx:text`).
Without `DATA`, the lines typed in are sent (`quit` to end).

### File transfer (`xmodem`, `ymodem`)

Send or receive a file with XMODEM, or several files with YMODEM (the receiver gets the names and
the sizes), e.g. to load firmware into a boot loader or to read a log from a device.

~~~text
ekit xmodem send [-b 128|256|1024] [-t MS] [-r N] [-q] PORT FILE
ekit xmodem recv [-s] [-t MS] [-r N] [-q] PORT FILE
ekit ymodem send [-b 128|256|1024] [-t MS] [-r N] [-q] PORT FILE...
ekit ymodem recv [-t MS] [-r N] [-q] PORT [DIR]
ekit xmodem -x DIR
~~~

~~~text
ekit xmodem send /dev/ttyUSB0,115200,none firmware.bin
ekit.exe ymodem send COM5,115200,none a.bin b.txt
ekit ymodem recv /dev/ttyUSB0,115200,none logs/
~~~

| Option | Meaning |
| --- | --- |
| `-b SIZE` | block size of send: `128` (XMODEM default), `1024` (XMODEM-1K, YMODEM default), `256` (not in the standard: the block starts with `0x03`, for a device with a 256 byte buffer) |
| `-s` | recv: checksum instead of CRC (the sender follows the receiver: it answers `C` for CRC, `NAK` for the checksum) |
| `-t MS` | time out of an answer [ms], default 10000. The first answer is waited for 60 s |
| `-r N` | retries of a block, default 10 |
| `-q` | no progress |
| `-x DIR` | write the script (`xymodem.rb`) to `DIR` |

- `PORT` is written as for [`mon`](#serial-monitor-mon). A transfer takes about the time of the
  data on the line (100 KB at 115200 bps: about 9 s).
- XMODEM pads the last block with `0x1A` (the receiver gets a multiple of the block size).
  YMODEM sends the size, and the receiver cuts the padding off.
- The receiver of XMODEM asks with `C` (CRC) and falls back to the checksum after 3 tries;
  with the checksum, the sender sends 128 byte blocks.
- A block left in the line from a stopped transfer is thrown away at the start: the receiver
  throws away what is in the line before its first `C` / `NAK` (an old `EOT` was taken for an empty file).
- Inside a block a gap of up to 5 s is taken (`BLOCK_GAP` in the script; XMODEM says 1 s): a virtual
  port such as com0com with `EmuBR=yes` gives the data in bursts about 1 s apart, sometimes 2-3 s.
- The exit status is 1 after an error (`error: ...`): no answer, too many retries, a cancel (`CAN`).
- The work is done by an mruby script in the binary (`ekit run ekit:xymodem.rb xmodem|ymodem ...`).
  `-x DIR` writes it out, to change it for a device: `ekit run DIR/xymodem.rb xmodem send ...`.

### HART frames (`hart`)

Shows the frames on a HART loop (a HART modem on a serial port), or those of a log:

~~~
ekit hart mon /dev/ttyUSB0                      # a HART modem: 1200 bps, odd parity, 1 stop bit (the defaults)
ekit hart mon -l loop.log /dev/ttyAMA3,9600     # the same frames on a UART without a modem, lines also to loop.log
ekit hart decode loop.log                       # the frames of a log
ekit hart decode -x "FF FF FF FF FF 02 80 00 00 82"
~~~

~~~
2027/01/01 10:00:00.250 request  primary short 3 cmd 200 len 2 data AA55: FFFFFFFFFF0283C802AA55B4
2027/01/01 10:00:00.480 response primary short 3 cmd 200 len 4 status 0102 data AA55: FFFFFFFFFF0683C8040102AA55B5
~~~

| Option | Meaning |
| --- | --- |
| `-c DEF` | show the data with the names of a definition file (below); more than one: a later line wins |
| `-l LOG` | `mon`: also add the lines to `LOG` |
| `-n COUNT` | stop after `COUNT` lines |
| `-p N` | a frame starts after `N` bytes `FF` or more (default 2) |
| `-x HEX` | `decode`: the frames of `HEX` in place of a file |
| `-x DIR` | without `mon` / `decode`: write the script (`hart.rb`) to `DIR` |

| A line starts with | Meaning |
| --- | --- |
| `request`, `response`, `burst` | a whole frame with the right check byte |
| `CHECK error (...)` | the check byte is wrong |
| `cut off (...)` | the frame ended before its byte count (`TO1`: 300 ms without a byte), or another one starts in it |
| `noise` | bytes that are not a frame |

- It only listens: it never sends, and RTS is off, so the modem does not switch its carrier on.
- A frame ends with its byte count, not with a gap. The time is that of the first byte received.
- `short` is the polling address, `long` the 5 byte address (without the bits of the master and of the burst mode).
  `status` are the two status bytes of a response or a burst.
- The commands, the data and the status are shown as hex: ekit does not know what they mean, see the definition files. The frame
  is written from public documents only (TI application report SLAAEH0, Wikipedia).
- `decode` reads the hex at the end of each line (after the last `: `), a frame may go on in the next line.
- In a script: `ekit run ekit:hart.rb,my.rb hart-library` gives the classes `HartParser`, `HartFrame` and `HartDefs`
  (`HartDefs.new.load(FILE)`, then `frame.line(defs)` or `defs.values(frame)`).

**Definition files.** What is in the data of a command is in the documents of HART and of the device. They are not free, so
ekit has nothing of them: write what you need into a file of your own, and keep it where only those who may read it can. All the numbers and names here are made up:

~~~
[format]                          # COMMAND and first bytes of the request data (hex): response data [ / request data]
C8: %u=unit F=level W/10=load
C901: F=low F=high  /  b=index    # command C9 when the request data starts with 01: the longest key that fits is taken
CA: %A6=tag %D=date bbb=a,b,c
[unit]                            # [CLASS:]CODE (hex): text, for %u
07: unitA
02:07: unitB                      # after a %c with the value 02
[status]                          # bit 7 .. 0: text, for the second status byte and for %S
7: flagA
[response]                        # [COMMAND:]CODE (hex): text, for the first status byte
05: errorA
[float]                           # the 4 bytes of a float (hex): text
7FA00000: none
~~~

~~~
$ ekit hart check made.def
ok: 3 formats, unit 2, status 1, response 1, float 1
$ ekit hart decode -c made.def loop.log
2027/01/01 10:00:00.480 response primary short 3 cmd 200 len 9 status 0080 (flagA) data unit=unitA level=23.5 load=12.5: FFFFFFFFFF0683C80900800741BC0000007D43
~~~

| Format | Value |
| --- | --- |
| `b` `c`, `W` `S`, `D` `I`, `Q` `J` | integers of 8, 16, 32, 64 bits, without and with sign; small letters (from 16 bits on): little endian |
| `F`, `V` | float, double (`f`, `v`: little endian) |
| `a8`, `h4` | 8 bytes as text, 4 bytes as hex |
| `%u`, `%c` | a unit code, looked up in `[unit]`; the class for the `%u` after it |
| `%S`, `%D` | 8 bits with the names of `[status]`; a date: day, month, year - 1900 |
| `%A6`, `%h3` | packed ASCII in 6 bytes (4 characters in 3 bytes); an unsigned integer of 3 bytes (1 to 4) |
| `W/10` | an integer divided by 10 |
| `F=level`, `bbb=a,b,c` | names, without blanks; a value without a name is `D0`, `D1` .. (its first byte in the data), `Q0` .. in a request |

- The format does not have the two status bytes. Data that is shorter than the format (an error, for instance) gives the values that
  are there; what is left over is shown as hex.
- A response is shown as hex when its request was not seen and the command has keys with request data. A burst takes the key with the command only.

### Utilities (`crc`, `qr`, `ports`, `version`)

| Command | Output | Meaning |
| --- | --- | --- |
| `ekit crc 010300000001` | `840A: 010300000001` | CRC16 for MODBUS RTU |
| `ekit crc -t crc8 0102` | `BB: 0102` | CRC8 |
| `ekit crc -t crc32 0102` | `XXXXXXXX: 0102` | CRC32 |
| `ekit crc -t xsum 010203` | `00: 010203` | XOR sum |
| `ekit crc -t sum 010203` | `FA: 010203` | checksum (two's complement of the byte sum) |
| `ekit crc 0102 0304` | one line each | several data |
| `ekit qr text > qr.svg` | SVG | QR code of the text |
| `ekit ports [REGEX...]` | port names | serial ports that match every REGEX (Linux: the ttys with a device in /sys/class/tty, such as ttyS, ttyAMA, ttyUSB and ttyACM, with the ID_SERIAL of udev; a UART that is not there is left out); `ekit comlist` is the same |
| `ekit ports --pipe [REGEX...]` | pipe names | named pipes (Windows) |
| `ekit ports -a [REGEX...]` | port names | serial ports, then I2C buses (`i2c:1: NAME`, NAME from /sys/class/i2c-dev) and SPI devices (`spi:0.0`, from /sys/class/spidev); Linux, nothing is added on Windows |
| `ekit ports --i2c`, `--spi` | port names | I2C buses / SPI devices only (both with `--i2c --spi`) |
| `ekit ports --open-list [REGEX...]` | port names with a mark | `*` in front of a port in use, a space in front of the others; can be used with `-a`, `--i2c`, `--spi` (see below) |
| `ekit version` | version | versions of ekit and the libraries |
| `ekit license` | license text | the license of ekit and of the software in it (`-t`: only those) |

### Data conversion (`conv`, `csv`, `bin`, `hex2bin`)

These are bin2format of [MyUtilities](https://github.com/IgarashiShouji/MyUtilities)
(`bin2format.cpp`, Revision 0.08.05) as sub commands, with the same arguments and output.

A `FORMAT` is a list of these letters. Lower case is little endian, upper case is big endian.

| Letter | Value | Letter | Value |
| --- | --- | --- | --- |
| `c` | 8 bit signed | `b` | 8 bit unsigned |
| `s` / `S` | 16 bit signed | `w` / `W` | 16 bit unsigned |
| `i` / `I` | 32 bit signed | `d` / `D` | 32 bit unsigned |
| `j` / `J` | 64 bit signed | `q` / `Q` | 64 bit unsigned |
| `f` / `F` | float | `v` / `V` | double |
| `aN` / `AN` | N bytes of text | `hN` / `HN` | N bytes as hex |

Bytes after the end of the data are read as 0.

#### conv: hex data to values

Each line of the input (the standard input, `-f FILE`, or `-x HEX`) is hex data,
printed as the values of the `FORMAT` separated by `, ` (`-d`: the hex data first).
The other arguments are applied to each line in order:

| Argument | Meaning |
| --- | --- |
| `FORMAT` | print the values |
| `/REGEX/` | only the lines that match |
| `s/REGEX/TEXT/` | replace (`$1` is a group) |
| `p/REGEX/TEXT/` | print the replaced line before the values |
| `/REGEX/:FORMAT` | print the values in `FORMAT` if the hex data matches |

~~~text
$ ekit conv -x 3F800000 F
1.0000000
$ echo 00010102 | ekit conv Wh2
1, 0102
$ ekit conv -d -x 0001010203040506 wWh4
0001010203040506, 256, 258, 03040506
$ cat modbus.log
Tx: 10:00:00.000 - 010400000001
Rx: 10:00:00.050 - 0104020A7A
$ ekit conv -f modbus.log '/[TR]x/' 's/^.* - //' '/^010400/:bbWW' '/^010402/:bbbW'
1, 4, 0, 1
1, 4, 2, 2682
$ ekit conv -f modbus.log '/[TR]x/' 'p/^(\w+):.* - .*/$1: /' 's/^.* - //' bbh2
Tx: 1, 4, 0000
Rx: 1, 4, 020A
~~~

#### csv: values to hex data

~~~text
$ echo '1, 7.0' | ekit csv bF
0140E00000
~~~

`/REGEX/` and `s/REGEX/TEXT/` can be given before the `FORMAT` as for `conv`.

#### bin: a binary file as values

~~~text
ekit bin [-a] FILE ADDR:FORMAT[:COUNT] ...
~~~

| Command | Meaning |
| --- | --- |
| `16:h8` | from address 16 (decimal) |
| `0010h:h8:4` | from address 0x10, 4 lines |
| `00.0h:h16` | addresses 0x000, 0x010, ..., 0x0F0 (`.` is any hex digit) |
| `00[01]0h:h16`, `00[0-4]0h:h16` | addresses 0x000 and 0x010, 0x000 to 0x040 |
| `10{3}h:h16` | address 0x1000 (`{3}`: the digit before it 3 times) |

`-a` prints the address of each line. Without commands, they are read from the standard input
until `end`.

~~~text
$ ekit bin -a test.bin 0000h:h8:2
00000000: 0102030405060708
00000008: 090A0B0C0D0E0F10
$ ekit bin test.bin 0:wW
513, 772
~~~

#### hex2bin: hex data to a binary file

~~~text
echo '1, 7.0' | ekit csv bF | ekit hex2bin test.bin
~~~

### GPIO, I2C, SPI (`gpio`, `i2c`, `spi`)

On Linux (Raspberry Pi), with the kernel devices: `/dev/gpiochipN` (GPIO character device),
`/dev/i2c-N` (i2c-dev) and `/dev/spidevB.C` (spidev). No library is needed. The user must be
able to open them (on Raspberry Pi OS the groups `gpio`, `i2c` and `spi`). On Windows they print
"not supported".

#### gpio

~~~text
$ ekit gpio chips                       # the GPIO chips; (header): the chip of the 40 pin header
/dev/gpiochip0 [gpio-brcmstb@107d508500] 32 lines
/dev/gpiochip4 [pinctrl-rp1] 54 lines (header)
$ ekit gpio get 17 22                   # read pins (they become inputs)
17: 0
22: 0
$ ekit gpio -b up get 27                # with the pull up (up, down or off)
27: 1
$ ekit gpio set 17=1 26=0               # drive pins
$ ekit gpio -t 200 -n 2 wait 27 both    # wait for 2 edges, time out 200 ms (exit status 1)
27: time out
~~~

`wait` prints a line for each edge: the pin, `rising` or `falling`, the time and, from the second
edge, the time from the edge before, e.g. `27: falling 5123.004211520 (+0.000150208)`.

A pin is the line number of the chip (on Raspberry Pi the GPIO number, not the pin of the header).
Without `-c CHIP`, the chip of the 40 pin header is used: `pinctrl-rp1` (Pi 5), `pinctrl-bcm2711`
(Pi 4) or `pinctrl-bcm2835` (Pi 3 and before), else `gpiochip0`. The time of `wait` is the kernel
time stamp of the edge (seconds of `CLOCK_MONOTONIC`). At the end the pins are given back to the
system; a driven pin keeps its level (`--hold ms` keeps the pins for a while before the end).

#### i2c

~~~text
$ ekit i2c 1 scan                       # the addresses that answer (a read of 1 byte, 0x08 to 0x77)
0x08
0x09
0x0A
0x0B
$ ekit i2c 1,0x08 00 r:16               # write 00, then read 16 bytes after a repeated start
03EC00060C0000000000000000000000
$ ekit i2c /dev/i2c-1,0x50 w:0000 r:16  # w: is optional
~~~

The arguments after `BUS,ADDRESS` are the messages of one transaction (`I2C_RDWR`): a repeated
start between them and one stop at the end. `HEX` or `w:HEX` writes, `r:N` reads `N` bytes and
prints them. `BUS` is `1`, `i2c-1` or `/dev/i2c-1`; `ADDRESS` is `0x50`, `50h` or `80`.

#### spi

~~~text
$ ekit spi 0.0 9F000000                 # full duplex: send 4 bytes, print the 4 bytes received
00000000
$ ekit spi 0.0,500k,mode3 9F r:3        # send 9F, then read 3 bytes (chip select kept active)
$ ekit spi -s 10M -m 1 /dev/spidev0.0 A55A r:2
~~~

`DEVICE` is `0.0`, `spidev0.0` or `/dev/spidev0.0`, optionally with the clock (`1000000`, `500k`,
`1M`; default 1 MHz) and `modeN` (default mode 0). `-s` and `-m` take the same values and win over them. Each `HEX` is one transfer; `HEX r:N` sends
`HEX` and reads `N` bytes in the same transfer; `r:N` alone reads `N` bytes (0x00 sent).

### Diff of git revisions as SVG (`gitdiff`)

`ekit gitdiff A B` writes the diff of the git revisions `A` and `B` as SVG files, one for each
file that differs: `diff.000.NAME.svg`, `diff.001.NAME.svg`, ... (from gitlogdiff). `A` is on the
left and `B` on the right, with the line numbers of both, and the changed lines are marked:

| Color | Meaning |
| --- | --- |
| yellow (A) / gray (B) | changed lines |
| green (A) / gray (B) | lines only in A |
| gray (A) / pink (B) | lines only in B |

```sh
ekit gitdiff HEAD^ HEAD                          # every file that differs
ekit gitdiff -t 'release: ' v1.0 v1.1 '\.c$'     # only the paths that match a REGEX, with a title
ekit gitdiff -r ../work -o svg -e CP932,UTF-8 HEAD~3 HEAD
ekit gitdiff -l HEAD^ HEAD                       # only list the files
ekit gitdiff -S 257 -c 8 v1 v2 'rom[.]bin$'      # 8 rows from byte 0x1000 (16 bytes per row)
```

If either revision of a file contains a NUL, both sides show the byte offset, the bytes in
hex and the printable ASCII characters (`.` for the other bytes). The rows are compared at
the same offset. Inserting a byte can therefore mark the following rows as changed too.
For a large file, use `-S` and `-c` to select the rows to dump. Only those rows are formatted.

| Option | Meaning |
| --- | --- |
| `-r REPO` | repository (default: the current directory) |
| `-e ENC,...` | encodings of the files, tried in this order (default `UTF-8,CP932`); any name that libiconv knows, e.g. `GB18030,UTF-8`, `CP1252` |
| `-t TITLE` | title line `TITLE PATH: A(ENC),B(ENC)`; an encoding that is not the first of `-e` is red (`binary`: not text, `none`: the revision does not have the file) |
| `-o DIR` | output directory (made if missing; default: the current directory) |
| `-w WIDTH[,RATIO]` | width of the text (`0`: auto); `RATIO`: % of A (default 60) |
| `-T N`, `-f FONT`, `-s N` | tab size (4), font family (`monospace`), font size (12) |
| `-S N`, `-c N` | the first line and the number of lines shown |
| `--hex` | show a hex dump even for files without a NUL |
| `--hex-width N` | bytes per row of a hex dump (1 to 256, default 16) |
| `--display-lineno`, `--disable-lineno` | line numbers of the display at the left; no line numbers of the files |

How the repository is read:

| Binary | Back end |
| --- | --- |
| Linux, Raspberry Pi | the `git` command (`git diff --no-renames -U0`, `git cat-file`) |
| Windows | libgit2 in the binary: no git command needed, e.g. in a batch file where git is not in `PATH` |

Both give the same files (renames are a deleted file and an added file). The text is converted
to UTF-8 with libiconv, which is in every binary. On Windows the command line arguments are taken
as UTF-16, so a title or a path in any language works. A repository owned by another user is
refused, as by git (`safe.directory`).

### Binary editor (`edit`)

`ekit edit` starts an interactive binary editor. Type a line and press Enter.
A line that is not a command is appended to the buffer as hex.

| Command | Meaning |
| --- | --- |
| `HEX` (`01 04 03E8`) | append the data |
| `dump` | print the buffer as hex |
| `dump N` | print N bytes per line with the address |
| `dump N sum` / `xsum` / `crc8` / `crc16` / `crc32` | ... and the check code of each line |
| `offset ADDR` | address printed by `dump N` (hex) |
| `len` | print the length |
| `clear` | clear the buffer |
| `sum`, `xsum`, `crc8`, `crc16`, `crc32` | print the check code of the buffer |
| `sum make`, `crc16 make`, ... | append the check code to the buffer |
| `text` (or `tx`) | print the buffer as text |
| `fmt:FORMAT:V1,V2,...` | append values in a format (see [`bin.set`](#binedit)), e.g. `fmt:wW:1,2` |
| `pfmt FORMAT` | print the buffer as values in a format, e.g. `pfmt wW` |
| `load FILE` | append the file |
| `save FILE` | save the buffer to the file |
| `compress`, `uncompress` | LZ4 compress / uncompress the buffer |
| `compress FILE` | load an LZ4 compressed file |
| `echo TEXT` | print the text |
| `# ...` | comment |
| `quit` | exit |

~~~text
01 04 03E8 001A F1B1
crc16
0000: CRC16
clear
01 04 03E8 001A
crc16 make
dump
dump: 010403E8001AF1B1
dump 16
00000000: 010403E8001AF1B1
offset 1000
dump 16 sum
00001000: 010403E8001AF1B1                 54
quit
~~~

Commands can also be given from a file: `ekit edit < commands.txt`.

### smon command line

Called as `smon` (`smon.exe`), the executable takes the command line of smon as before.

~~~text
smon [options] [port...]
~~~

~~~text
smon.exe [Options]:
  --comlist                 print com port list
  --pipelist                print pipe name list
  -g [ --gap ] arg          time out tick. Default   30 ( 30 [ms]; 0.1 ms steps, e.g. 1.2)
  -t [ --timer ] arg        time out tick. Default  300 (300 [ms])
  --timer2 arg              time out tick. Default  500 (500 [ms])
  --timer3 arg              time out tick. Default 1000 (  1 [s])
  -c [ --crc ] arg          calclate modbus RTU CRC
  --crc8 arg                calclate CRC8
  -s [ --sum ] arg          calclate checksum of XOR
  -F [ --FLOAT ] arg        hex to float value
  -f [ --float ] arg        litle endian hex to float value
  -1 [ --oneline ]          1 line command
  -2 [ --bin-edit ]         binary command editor
  -3 [ --makeQR ] arg       make QR code of svg
  -m [ --mruby-script ] arg execute mruby script
  -v [ --version ]          print version
  -h [ --help ]             help
  --help-misc               display of exsample and commet, ext class ...etc
~~~

- Options and ports can be given in any order.
- A long option can be shortened while it is unique: `--comli` is `--comlist`.
- With no port and no option, `smon` starts the binary editor.
- `smon -s '~:010203'` is the checksum (`ekit crc -t sum`), `smon -s 010203` the XOR sum.
- `smon -F 3F800000` prints `1.000000: 3F800000` (big endian float), `smon -f 0000803F` the same
  for little endian.

## mruby scripting

~~~text
ekit run script.rb [ARG...]
ekit run lib.rb,test.rb [ARG...]    # several files, run in order
ekit run app.lz4 [ARG...]           # a script pack (ekit pack): its .rb files in the order of the names
ekit run -k PASSWORD app.lz4        # an encrypted script pack (ekit pack -k)
ekit run -g 50 script.rb -x 1       # options of run before the script; -x 1 goes to the script
~~~

The script runs with [mruby 4.1](https://mruby.org/) and the classes below.
All targets have the same gems: the `default` gem box (with `Regexp` of mruby-regexp) and `exit`.
`ARG`s are given to the script by `Core.args`, options too: the script can have its own options.
`ekit:NAME` runs a script that is in the binary (`scripts/` of the source, e.g. `ekit:xymodem.rb`).
`smon -m script.rb [ARG...]` is the same.
Example scripts (I2C registers, SPI loop back, GPIO loop, GreenPAK NVM programming, I2C EEPROM, MODBUS RTU monitor) are in [examples/](examples/README.md).

If a script raises an error, ekit prints it to stderr with the file name and line number and
stops (the following files are not run). The exit status is 1 after an error, and the value
given to `exit` otherwise.

~~~text
$ ekit run lib.rb,main.rb
trace (most recent call last):
    [1] main.rb:2
lib.rb:2:in helper: undefined method 'no_such_method' (NoMethodError)
$ ekit run bad.rb
bad.rb:3:0: syntax error, unexpected end of file
~~~

### Test library (`ekit:test.rb`, `ekit:devices/`)

Two kinds of libraries are in the binary for test scripts of devices (#13); they are put in front of the script:

~~~text
$ ekit run ekit:test.rb,ekit:devices/greenpak_slg46826.rb,examples/greenpak_ram_test.rb 1 examples/SLG46826V_nvm.txt result.csv
GreenPAK SLG46826, registers
[PASS] the four addresses answer
...
8 PASS, 0 FAIL
saved: result.csv
~~~

| `ekit:test.rb` | Meaning |
| --- | --- |
| `Test.run(TITLE, csv: FILE) { ... }` | runs the checks, prints the counts, writes the CSV file (without `csv:` none) and ends ekit: status 0 with at least one PASS and no FAIL, else 1; an exception in the block is a FAIL and ends the block |
| `Test.expect(NAME, ACTUAL, EXPECTED)` | PASS or FAIL; `EXPECTED`: a value, a `Range` (limits), a `Regexp` or a `Proc`; returns `true` or `false` |
| `Test.record(NAME, VALUE, UNIT)` | a measured value, without a judgement |
| `Test.wait_until(MS) { ... }` | waits until the block is true, `MS` at most; returns the ms it took, `nil`: the time is over |

`ekit:devices/NAME` (`devices/` of the source) is the definition of a device, for use in any script; its methods are at the top of the file.
`greenpak_slg46826.rb`: reads the registers, the NVM and the EEPROM, and changes the circuit in the registers only. It has no
method that writes the NVM.
`eeprom_24xx.rb`: reads and writes an I2C EEPROM of the 24 series page by page and waits for the end of each write; tried on the chip
so far: none with this file, the AT24CM01 with `examples/eeprom.rb`, which makes the same writes.

### Script pack (`pack`)

Several scripts can be put into one LZ4 compressed file (a pack, `.lz4`) and run as one:
`ekit run` reads the pack in memory (nothing is written to the disk) and runs its `.rb` files
in the order of the names.

~~~text
$ ekit pack app.lz4 app/                # every file under app/, names relative to app/
app.lz4: 4 files (3 scripts), 168 bytes
$ ekit pack -l app.lz4                  # list
00_first.rb  44
lib/a.rb  34
main.rb  40
note.txt  5  (not run)
$ ekit run app.lz4 x -y                 # 00_first.rb, lib/a.rb, main.rb; Core.args is ["x", "-y"]
$ ekit run lib.rb,app.lz4               # a pack can be one of several scripts
$ smon -m app.lz4                       # the same with the smon command line
$ ekit pack -x DIR app.lz4              # write the files to DIR
~~~

| Point | Meaning |
| --- | --- |
| files | `ekit pack PACK.lz4 FILE\|DIR...`: a file with its name as given, a directory as its files (names relative to it, sub directories too); `PACK` ends with `.lz4` |
| order | the names, sorted: name the files for the order, e.g. `00_lib.rb`, `10_main.rb` (`lib/x.rb` comes before `main.rb`) |
| other files | only the `.rb` files run; the other files are kept in the pack (`-x` writes them) |
| errors | a script is shown as `app.lz4:main.rb:LINE` |
| help | `ekit pack -h` |

The [self test](#self-test) in the binary is a pack too (`ekit test -x DIR` writes it).

#### Encrypted pack

A pack can be encrypted with a password, so that the scripts in a file given to others cannot be read
without it. `ekit run` decrypts it in memory and runs it; nothing is written to the disk.
Only `-k` or `-e` encrypts: without them `ekit pack` makes a plain pack as before (`EKIT_PACK_KEY`
alone does not encrypt). `ekit run`, `pack -l` and `pack -x` see from the file whether it is
encrypted: a plain pack needs no password (`-k` is not used for it).

~~~text
$ ekit pack -k PASSWORD app.lz4 app/    # encrypt with the password
app.lz4: 4 files (3 scripts), 244 bytes, encrypted
$ ekit pack -e app.lz4 app/             # the password from EKIT_PACK_KEY, else asked twice (not shown)
$ ekit run -k PASSWORD app.lz4 x -y     # run it
$ ekit run app.lz4                      # the password from EKIT_PACK_KEY, else asked
password for app.lz4:
$ ekit pack -l -k PASSWORD app.lz4      # list and -x DIR need the password too
~~~

| Point | Meaning |
| --- | --- |
| password | `-k PASSWORD`, else the environment variable `EKIT_PACK_KEY` (a batch file need not have it on the command line), else asked on the terminal without echo; with no terminal (input redirected) and no password: an error. `smon -m app.lz4` takes `EKIT_PACK_KEY` or asks |
| wrong password | `app.lz4: wrong password, or the file is broken` (status 1); a changed byte anywhere in the file gives the same error |
| method | [Monocypher](https://monocypher.org/) 4.0.2: XChaCha20-Poly1305 (encryption and the check of the whole file); the key is Argon2id of the password (64 MiB, 3 passes) with a random salt; a new salt and nonce every time |
| format | `EKP2`, the Argon2id settings, salt, nonce and MAC, then the encrypted plain pack (`EKP1`); see [`Include/pack.hpp`](Include/pack.hpp) |
| platforms | the same file on all of them: a pack made on Linux runs on Windows (the password is taken as UTF-8) |

What it keeps from being read: the scripts in the file. What it does not: the scripts in the memory of
a running ekit (anyone who runs it with the password, or who can read its memory with a debugger, can
get them). Do not use it for secrets that must not be read by the users of the tool.

The built-in scripts are good examples:
[`Source/default_script.rb`](Source/default_script.rb) (the serial monitor) and
[`Source/default_options.rb`](Source/default_options.rb) (the options, `send` and the binary editor).

| Class | Overview |
| --- | --- |
| [Core](#core) | system functions |
| [BinEdit](#binedit) | binary data |
| [CppRegexp](#cppregexp) | regexp (C++ `std::regex`) |
| [WorkerThread](#workerthread) | worker thread |
| [Smon](#smon) | serial ports |
| [Gpio, I2c, Spi](#gpio-i2c-spi) | GPIO, I2C, SPI of Linux (Raspberry Pi) |
| [OpenXLSX](#openxlsx) | xlsx files |
| [SvgSequence](#svgsequence) | sequence chart in SVG |

### Core

| Method | Returns |
| --- | --- |
| `Core.args` | arguments of the command line (ports and `ARG`s) as an array |
| `Core.opts` | options as a hash with the names of the smon options, e.g. `{"gap"=>50, "mruby-script"=>"test.rb"}` (a time with a decimal is a Float: `-g 1.2` gives `1.2`) |
| `Core.prog` | path of the program |
| `Core.date`, `Core.date(sec)` | date and time, e.g. `"2026/12/17 14:50:03.975"`; of now, or of `sec` (seconds since 1970, as `Time.now.to_f` and `smon.time` give) |
| `Core.tick` | ms since the last call |
| `Core.exists(path)` | `true` if the file exists |
| `Core.timestamp(path)` | last write time of the file (`ctime()` format) |
| `Core.makeQR(text)` | QR code as SVG text |
| `Core.gets` | one line of the standard input (`nil` at the end) |
| `Core.gets(smon, bin) { \|idx, state\| ... }` | one line of the standard input, calling the block on each serial event (see [Smon](#smon)) |
| `Core.rawkey(true)` / `Core.rawkey(false)` | key mode on / off: `Core.gets` then returns each key as it is pressed, not echoed (arrow keys as escape codes, e.g. `"\e[A"`); `true` if the input is a terminal. The terminal is set back at the end of ekit and on Ctrl-C |
| `Core.term_size` | the size of the terminal as `[rows, columns]`, `nil` if there is none |
| `Core.opt_send`, `Core.bin_cmd_editor`, `Core.checkOptions` | the `-1` mode, the binary editor, and the option handling at start up |

### BinEdit

~~~ruby
bin = BinEdit.new                   # empty
bin = BinEdit.new(16)               # 16 bytes of 0
bin = BinEdit.new(16, 0xff)         # 16 bytes of 0xff
bin = BinEdit.new('010203')         # from hex
bin = BinEdit.new('file:test.bin')  # from a file
bin = BinEdit.new(src)              # copy of src
bin = BinEdit.new(src, 2)           # first 2 bytes of src
bin = BinEdit.new(src, 2, 3)        # 3 bytes of src from address 2
bin = BinEdit.new(['112233', src])  # '112233' followed by src

bin.save('test.bin')
bin.length
bin.resize(10)
bin.cat(src)                        # append src

bin = BinEdit.new('010203040506070809')
bin.dump                            # => "010203040506070809"
bin.dump(2)                         # => "0102"
bin.dump(2, 3)                      # => "030405"   (address 2, 3 bytes)

bin.write(2, '112233')              # write hex at address 2
bin.write(5, 'DDEEFF', 2)           # write 2 bytes at address 5
bin.memset(0xff)                    # fill all
bin.memset(0xAA, 3)                 # fill 3 bytes from address 0
bin.memset(5, 0x55, 2)              # fill 2 bytes from address 5
bin.memcpy(src)                     # copy src to address 0
bin.memcpy(4, src)                  # copy src to address 4
bin.memcpy(src, 2)                  # copy 2 bytes of src to address 0
bin.memcpy(4, 2, src)               # copy src from address 2 to address 4
bin.memcpy(4, src, 1)               # copy 1 byte of src to address 4
bin.memcpy(4, 1, src, 2)            # copy 2 bytes of src from address 1 to address 4
bin.memcmp(src)                     # 0 if equal (same arguments as memcpy)
~~~

#### Check codes

~~~ruby
bin = BinEdit.new('010203040506070809')
bin.crc32   # => "40EFAB9E"     CRC32 (zlib, the same as crc32 of Python / PHP / zip)
bin.crc32(2, 4)                     # CRC32 of 4 bytes from address 2
bin.crc32(6, 3, bin.crc32(2, 4))    # continued: the same as bin.crc32(2, 7)
bin.crc16   # => "0EB2"   CRC16 for MODBUS RTU
bin.crc8    # => "98"     x8 + x7 + x6 + x4 + x2 + 1
bin.sum     # => "D3"     two's complement of the byte sum (Intel HEX; S-record: one's complement, sum - 1)
bin.xsum    # => "01"     XOR of all bytes
~~~

#### Values in a format

~~~ruby
bin = BinEdit.new
bin.set(0, 'cbsSwWiIdDfFaAhH', [85, 85, -2, -2, 258, 258, -4, -4, 0x01020304, 0x01020304, 7.0, 7.0, '01234', '01234', 'aa55', 'aa55'])
bin.get(0, 'cbsSwWiIdDfFa5A5h2H2')
# => [85, 85, -2, -2, 258, 258, -4, -4, 16909060, 16909060, 7.0, 7.0, "01234", "01234", "AA55", "AA55"]
bin.get('bb')                       # from the current position (bin.pos)
bin.pos(0)                          # set the position

BinEdit.toArray('0102 FEFF FFFE', 'bb sS')     # => [1, 2, -2, -2]
BinEdit.toHexString([1, 2, -2, -2], 'bbsS')    # => "0102FEFFFFFE"

bin = BinEdit.new
bin.set(0, 'jQvV', [-2, 0x0102030405060708, 7.0, 0.1])
bin.get(0, 'jQvV')                  # => [-2, 72623859790382856, 7.0, 0.1]
bin.set(0, 'a4h3', ['AB', '0102'])  # "AB" and 2 bytes of 0, then 010200
~~~

The formats are the same as for [`ekit conv`](#data-conversion-conv-csv-bin-hex2bin): both use the
class `BinaryControl` of embkit. Spaces in the format are ignored.

- A number after `a`, `A`, `h`, `H` is the length. `get` needs it. In `set` the value is cut or
  filled with 0 to that length; without it the whole value is written.
- `get` reads the bytes after the end of the data as 0.
- `get` of `q` / `Q` over the mruby Integer (2^63 or more) gives a Float, as Integer overflow does;
  `set` of that Float gives the same bytes back.
- `set` takes Integer, Float or String (decimal) values; `get` of one value gives the value, not an Array.

| Format | Type | Format | Type |
| --- | --- | --- | --- |
| `c` | signed 8 bit | `b` | unsigned 8 bit |
| `s` | signed 16 bit, little endian | `S` | signed 16 bit, big endian |
| `w` | unsigned 16 bit, little endian | `W` | unsigned 16 bit, big endian |
| `i` | signed 32 bit, little endian | `I` | signed 32 bit, big endian |
| `d` | unsigned 32 bit, little endian | `D` | unsigned 32 bit, big endian |
| `j` | signed 64 bit, little endian | `J` | signed 64 bit, big endian |
| `q` | unsigned 64 bit, little endian | `Q` | unsigned 64 bit, big endian |
| `f` | float, little endian | `F` | float, big endian |
| `v` | double, little endian | `V` | double, big endian |
| `a` | text | `A` | text, reversed byte order |
| `h` | hex string | `H` | hex string, reversed byte order |

#### Intel HEX, S-record

The memory image of an Intel HEX or S-record file, and the image as one of them: what
`objcopy -I ihex -O binary --gap-fill=0xff --pad-to=...` and `objcopy -I binary -O ihex / srec` do,
without temporary files.

~~~ruby
app = BinEdit.hex('app.hex')                      # Intel HEX or S-record (found by the first character)
                                                  # from the lowest address to the last data, gaps 0xFF
BinEdit.hex_range('app.hex')                      # => [0x08000000, 0x08012345] (end: next to the last data)
app = BinEdit.hex('app.hex', 0x08000000, 0x80000) # 512 KiB from 0x08000000, 0xFF where no data
app = BinEdit.hex('app.mot', 0x08000000, 0x80000, 0x00)   # fill with 0x00

img.save_ihex('image.hex')                        # address 0
img.save_ihex('image.hex', 0x08000000)            # base address [, bytes in a line (16) [, start address (base)]]
img.save_srec('image.srec', 0x08000000)           # base address [, bytes in a line (16) [, start address (base) [, S0 text (file name)]]]
text = img.to_ihex(0x08000000)                    # the text, the same arguments without the file
text = img.to_srec(0x08000000)
~~~

- The output is the same as objcopy (line ends CRLF): Intel HEX has extended segment address
  records below 1 MiB and extended linear address records above, and the start address record
  if it is not 0; S-record is S1, S2 or S3 by the last address, with the file name in S0.
- `BinEdit.hex` with `base` and `size` raises an error if data is outside them
  (`file: data at 0x... is outside ...`). To take a part, read all and copy:
  `part = BinEdit.new(app, addr - BinEdit.hex_range('app.hex')[0], size)`.
- A record with a wrong checksum raises an error with the file name and the line.

A flash memory image made in memory (one script for the Makefile rule):

~~~ruby
# mkimage.rb: ekit run mkimage.rb OUT.bin
img = BinEdit.new(0x200000, 0xFF)                         # 2 MiB of 0xFF
img.memcpy(0x000000, BinEdit.hex('boot.hex', 0x00000000, 0x10000))
img.memcpy(0x010000, BinEdit.hex('app.hex',  0x08000000, 0x80000))
img.memcpy(0x090000, BinEdit.new('file:fpga.rbf'))
img.set(0x000000 + 0xFFF0, 'dd', [0x80000, img.crc32(0x010000, 0x80000).to_i(16)])   # size and CRC32 of app
out = Core.args[0]
img.save(out)
img.save_ihex(out.sub(/\.bin\z/, '.hex'))
img.save_srec(out.sub(/\.bin\z/, '.srec'))
~~~

~~~make
image.bin: boot.hex app.hex fpga.rbf mkimage.rb
	ekit run mkimage.rb $@
~~~

#### Compress

~~~ruby
bin.compress      # LZ4
bin.uncompress
~~~

### CppRegexp

A list of regular expressions. A string matches with `match` when any of them matches,
and with `grep` when all of them match.

~~~ruby
reg = CppRegexp.new('reg1', 'reg2')         # or CppRegexp.new(['reg1', 'reg2'])
reg.length                                  # => 2
reg.match('test reg1')                      # => true
reg.match(['test', 'test1 reg1', 'test2 reg1 reg2', 'test3 reg2'])
                                            # => ["test1 reg1", "test2 reg1 reg2", "test3 reg2"]
reg.grep(['test', 'test1 reg1', 'test2 reg1 reg2', 'test3 reg2'])
                                            # => ["test2 reg1 reg2"]
reg.replace('reg', ['test1 reg1', 'test2 reg1 reg2'])
                                            # => ["test1 reg", "test2 reg reg"]
reg.select('reg2')                          # => 1  (index of the first match; length if none)
CppRegexp.new([',', ':']).split('123,456:789')
                                            # => ["123", "456", "789"]
~~~

Class methods take the regular expressions as arguments (strings or arrays):

~~~ruby
CppRegexp.reg_match('test reg 123', ['A', 'B'], '2')        # => true  (any matches)
CppRegexp.reg_grep(['test', 'reg', '123'], ['e', 'g'])      # => ["reg"]  (all match)
CppRegexp.reg_replace('test', 'e', 'X')                     # => "tXst"   (three strings: text, regexp, replacement)
CppRegexp.reg_replace(['test', 'reg', '123'], '-', ['e', 's'], '1')
                                                            # => ["t--t", "r-g", "-23"]  (texts, replacement, regexp...)
CppRegexp.reg_split('123,456:789', ',', ':')                # => ["123", "456", "789"]
CppRegexp.reg_select('cmd2', ['cmd1', 'cmd2', 'cmd3'])      # => 1
CppRegexp.reg_select('cmd4', ['cmd1', 'cmd2'], 'cmd3')      # => 3  (no match)
~~~

### WorkerThread

~~~ruby
th = WorkerThread.run(count) { |th| ... }   # new thread that runs the block (count is given to th.start)
WorkerThread.ms_sleep(10)                   # sleep 10 ms
~~~

| Method | Overview |
| --- | --- |
| `WorkerThread.new`, `th.start(count) { ... }` | create, and start the block in the thread |
| `th.state` | `WorkerThread::STOP`, `WAKEUP`, `RUN`, `WAIT_JOIN` |
| `th.wait`, `th.notify` | wait / wake up |
| `th.synchronize { ... }` | run the block with the thread's mutex |
| `th.join`, `th.stop` | wait for the end / stop |
| `th.fifo_push(v)`, `th.fifo_pop`, `th.fifo_len`, `th.fifo_wait` | FIFO between threads |

A `BinEdit` is kept until ekit ends, also when the script does not use it any more. In a script that runs for hours, use
one again and again (`bin.resize(n)`, `bin.write(0, hex)`) in place of a `BinEdit.new` for each frame.

### Smon

~~~ruby
Smon.open(['/dev/ttyUSB0,9600', '/dev/ttyUSB1,9600']) do |smon|
  bin = BinEdit.new
  smon.send(0, '0103000000010A')          # send to port 0
  str = Core.gets(smon, bin) do |idx, state|
    case state
    when Smon::GAP then print idx, ': ', bin.dump, "\n"   # a frame is received in bin
    when Smon::TO1, Smon::TO2, Smon::TO3 then
    end
  end
end
~~~

| Method / constant | Overview |
| --- | --- |
| `Smon.open(ports) { \|smon\| ... }` | open the ports (same strings as the command line), run the block, and close |
| `Smon.new(ports)` | open the ports; close them with `smon.close` |
| `Smon.comlist`, `Smon.pipelist` | serial ports / named pipes; `Smon.comlist(:all)`: serial ports, I2C buses and SPI devices, `Smon.comlist(:i2c)`, `Smon.comlist(:spi)`: those only (Linux); `:open`: `*` or a space in front, as `ekit ports --open-list` (e.g. `Smon.comlist(:all, :open)`); strings after the symbols: regular expressions, as without them |
| `smon.send(idx, data)` | send hex or `tx:text` to the port |
| `smon.read_wait(bin)` | wait for an event and read the data into `bin` |
| `smon.time` | when the data read last (`read_wait`, `Core.gets`) was on the line: `[start, last]`, seconds since 1970; `nil` without data (below) |
| `smon.timer(Smon::CTIMER, ms)` | periodic timer event |
| `smon.close` | close the ports |
| `Smon::GAP`, `TO1`, `TO2`, `TO3` | events: gap and time outs |
| `Smon::CTIMER`, `UTIMER`, `CACHE_FULL`, `CLOSE`, `NONE` | events: timer, buffer full, closed, none |

`smon.time` is taken when the bytes are received, not when the script gets the frame, so frames of
several ports can be put in one order (#32). `start` is the first byte on the line: the time of the
read less the time of the bytes so far at the baud rate. `last` is the last read; the UART may give
the last bytes up to about 4 bytes late, so use `start` to compare. Both use the clock of the system:
a step of that clock (NTP) shows in them. Raspberry Pi 4B, one signal into UART3 and UART5
(38400, FIFO level 1/8, `cpu=3`, with and without load, 3418 frames each): the two `start` differ
0.06 ms at most (0.12 ms between two running monitors); the time in the script differs up to 10 ms under load.

A port that does not open raises `RuntimeError` (the message has the port and the OS error),
and the ports opened before it are closed again. A script can rescue it and go on:

~~~ruby
['/dev/ttyUSB0', '/dev/ttyUSB1'].each do |port|
  begin
    Smon.open(port) { |smon| smon.send(0, '0103000000010A') }
  rescue RuntimeError => e
    puts "skip: #{e.message}"
  end
end
~~~

A port in use by another program cannot be opened, so such a script goes on with the next port
(`open: /dev/ttyUSB0: Device or resource busy`; on Windows `アクセスが拒否されました` / `Access is denied`).
On Linux ekit locks the port (`flock`) and makes it exclusive (`TIOCEXCL`) while it is open:

- another ekit / smon cannot open it, whichever was first (a second open in the same ekit neither);
- any other program that opens it later gets `EBUSY` (except root);
- a program that opened it before ekit without a lock (`cat`, some terminal programs) is not found.

On Windows a write that the port does not take (a flow control that never lets it go, or
[com0com](https://com0com.sourceforge.net/) with `EmuBR=yes` and the paired port closed) is canceled
after twice its time on the line and 1 s, so `send` and a script go on (#25; it waited for ever before).
RTS stays on only for what is left of the time on the line after the write (a driver that completes
the write at the speed of the line, such as com0com with `EmuBR=yes`, made it wait twice the time).

Errors in the C++ code of the other classes (BinEdit, OpenXLSX, ...) are raised as `RuntimeError` too.

### Gpio, I2c, Spi

~~~ruby
Gpio.open do |gpio|                 # the chip of the 40 pin header (Gpio.open(4), Gpio.open('/dev/gpiochip4'))
  gpio.out(17, 1)                   # drive (0, 1, true, false); the first out makes the pin an output
  gpio.read(22)                     # => 0 or 1 (an output gives the level it drives)
  gpio.read([22, 23])               # => [0, 1]
  gpio.input(27, 'up')              # an input with the pull up ('up', 'down', 'off')
  gpio.wait(27, 'rising', 1000)     # => ['rising', time_ns] or nil (time out); 'falling', 'both'
  gpio.release(17)                  # give the pin back (it keeps its level)
end
Gpio.chips                          # => [['/dev/gpiochip4', 'pinctrl-rp1', 54], ...]
Gpio.header_chip                    # => '/dev/gpiochip4'

data = Raspi.gpio([22, 23, 24, 25]) # => [0, 1, 0, 0]
Raspi.gpio([17, 26]) do |gpio|      # the same as Gpio.open
  gpio.out(17, 1)
  gpio.out(26, 0)
end

I2c.scan('/dev/i2c-1')              # => [8, 9, 10, 11]
I2c.open('/dev/i2c-1', 0x50) do |eep|   # or I2c.open('1,0x50')
  eep.write('0000' + '0123456789ABCDEF')    # hex String, BinEdit or Array of Integer
  rd = eep.transfer('0000', 8)      # write, then read 8 bytes after a repeated start: BinEdit
  rd.dump                           # => "0123456789ABCDEF"
  eep.read(4)                       # read 4 bytes: BinEdit
  eep.ack?                          # => true if the device answers; ack?(0x51): another address
  eep.address = 0x51                # the address of the next accesses
end

Spi.open('/dev/spidev0.0', 1000000, 0) do |spi|  # or Spi.open('0.0', '1M', 0), Spi.open('0.0,1M,mode0')
  spi.transfer('9F000000')          # full duplex: BinEdit of the 4 bytes received
  spi.transfer('9F', 3)             # send 9F, then read 3 bytes (chip select kept active)
  [spi.device, spi.speed, spi.mode]
end
~~~

`open` with a block closes the device at the end of the block; without a block it is the same as
`new`, and `close` closes it. The `wait` of a pin keeps watching its edges until another use of the
pin, so the edges between two `wait`s are not lost. Errors (no device, no answer, ...) are raised
as `RuntimeError` with the device and the reason, e.g. `i2c: /dev/i2c-1 address 0x50: Remote I/O error`.
On Windows `new` raises "not supported".

### OpenXLSX

~~~ruby
OpenXLSX.openBook('book.xlsx') do |xls|
  xls.writeArray('Sheet1', 'A', 1, [1, 2, 3])        # A1..A3
  list = xls.readArray('Sheet1', 'A', 1, 3)
  xls.save
end
~~~

Also: `OpenXLSX.new`, `xls.create(file) { }`, `xls.open(file) { }`, `xls.sheet(name) { }`,
`xls.sheet_names` (array), `xls.setSheetName(name)`, `xls.set_value(cell, value)`, `xls.cell(cell)`, `xls.save`.

### SvgSequence

Makes a sequence chart of a communication log in SVG
(`setTitle`, `setPage`, `add_actor`, `act_life`, `log_data`, `inteval`, `hedder`, `prn_data`, `fotter`, `body`).
See [`Source/default_options.rb`](Source/default_options.rb).

## Known issues

- The static Linux / Raspberry Pi binaries need the glibc shared libraries at run time only for
  `File.expand_path('~user')` and host name lookup in sockets (`getpwnam`, `getaddrinfo`).

## A Raspberry Pi as a MODBUS RTU monitor

`tools/monitor` makes a Raspberry Pi a monitor that always listens to a bus (#31). It never sends. The program that
has the port open publishes what it receives, all others only show it:

~~~
RS-485 - UART - ekit (service, examples/modbus_monitor.rb --service)
                  |  /run/ekit/ttyAMA5.json (RAM): the registers, the last 200 frames, the settings in use
                  +- Apache - web page http://HOST/ekit/
                  +- ekit run modbus_monitor.rb /dev/ttyAMA5     (the same screen as without the service)
~~~

| The port is used by | web page | `ekit run modbus_monitor.rb PORT` |
| --- | --- | --- |
| the service | its data | its data (first line: `VIEW (service)`) |
| a monitor on the command line | its data | its data (`VIEW (ekit PID)`) |
| nobody | stopped | opens the port and monitors |
| another program (`ekit mon`, `ekit send`) | in use (with the service running) | error: busy |

- The service waits for a port in use and takes it when it is free. Stop it to use the port for something else:
  `sudo systemctl stop ekit-monitor@ttyAMA5`.
- A viewer shows the settings of the monitor that has the port; settings on its own command line that are not in
  use are named in the first line. The register definitions (`-d`, `-f`) are those of the viewer. The web page
  shows hex, unsigned and signed 16 bit values and the values of the definitions: those of `/etc/ekit/ttyAMA5.regs`
  (a file as for `-d`, for everyone), or others that a user writes or opens on the page (kept in that browser only).
- The first page, `http://HOST/ekit/` (time line, also `/ekit/timeline.html`), shows the frames of all the ports in one order of time, a column for each
  port: the time since the row before, the registers and values, those that changed marked; hex for what is not MODBUS
  (#32). It can be paused, and show only the frames with a changed value or an error. The page keeps the last 2000 frames
  of each port while it is open (reload: only the last 200); frames it could not take in, such as in a background tab,
  are told in a row. The order is that of the start of the frames (`smon.time`).
- At the top of it each port has a list with its protocol, MODBUS RTU, HART (#29) or "Unknown": any other one, its bytes up to a gap (`GAP`) as hex, nothing decoded
  (`PROTOCOL=unknown` in `/etc/ekit/PORT.conf`, `--raw` of the monitor), in the sequence chart as boxes without master and slave. The protocol does not depend on the line: MODBUS over a HART modem
  and HART on RS-485 or a bare UART can be chosen too. A change leaves baud rate, parity and stop bits as they are, is for all viewers, and needs
  `ekit-setting.socket` (below). Beside it the line settings, a link to the details of the port (the register page) (`/ekit/index.html?port=PORT`), where they can be changed.
- The same page has a sequence chart in place of the table: a life line of the master and of each slave for each port, an
  arrow for each frame, the changed values first (all of them when the mouse is on the arrow), errors in red; a frame
  without a direction (not MODBUS, CRC error) is a box over the lines of its port. The last 300 rows, or up to 1000 of the
  recording; it can be saved as SVG.
- The service also records all the frames of the last 60 minutes, 32 MB at most for each port, in RAM (`/run/ekit/rec`, a
  file a minute; `--rec`). The time line page shows any 10 s, 1 or 5 minutes of it, the times being those of the Raspberry
  Pi, and saves the rows as CSV. A line `REC=120,64` (minutes, MB) in `/etc/ekit/ttyAMA5.conf` changes it, `REC=0` turns it
  off. The recording outlives a restart of the service, not a reboot. At 48 frames/s of 32 bytes on average: 20 MB an hour.
- Nothing but changed settings is written to the SD card: the data and the recording are in RAM and gone after a reboot. Everyone who reaches the web server can read it.
- Only with the directory `/run/ekit` (made by `install.sh`) does the monitor publish; without it, and so on Windows
  and on a PC, it works as before.

### Set up of a Raspberry Pi only for monitoring

From a Raspberry Pi with Linux (systemd), a C compiler, network and ssh to a monitor that starts by itself. Used in this
way on the Pi 2B, 3B, 3B+, 4B and 5 with Gentoo; not tried with Raspberry Pi OS. `gentoo` below is the user that runs the
monitor. Do the steps as that user in the directory of this repository.

**1. Wiring.** The pins take 3.3 V only. RS-485 and RS-232 need a converter with a 3.3 V side; never connect them, or a 5 V
signal, to a pin. Connect the output of the receiver to the RX pin and GND to GND. Leave TX open: the monitor never sends.
Keep the driver of an RS-485 converter off (DE low).

| Model | in `/boot/config.txt` | Port: RX pin |
| --- | --- | --- |
| Pi 2B | `enable_uart=1` | `ttyAMA0`: 10 |
| Pi 3B, 3B+ | `enable_uart=1`, `dtoverlay=miniuart-bt`, `core_freq=250` (Bluetooth moves to the mini UART) | `ttyAMA0`: 10 |
| Pi 4B | `dtoverlay=uart3`, `dtoverlay=uart5` | `ttyAMA3`: 29, `ttyAMA5`: 33 |
| Pi 4B, pins of SPI0 | nothing (not `dtoverlay=uart4`), see [below](#which-ports-are-monitored) | `ttyAMA4`: 21 |
| Pi 5 | `dtparam=uart0=on`, `dtoverlay=uart2-pi5`, `dtoverlay=uart4-pi5` | `ttyAMA0`: 10, `ttyAMA2`: 29, `ttyAMA4`: 33 |
| Pi 5, not tried | `dtoverlay=uart3-pi5` (pins of SPI0), `dtoverlay=uart1-pi5` (pins of the HAT EEPROM) | `ttyAMA3`: 21, `ttyAMA1`: 28 |
| all | a USB serial converter (3.3 V for a 3.3 V signal) | `ttyUSB0`, better a fixed name (step 5) |

**2. Boot settings.** Make copies of both files first (`/boot/firmware/` in place of `/boot/` on newer Raspberry Pi OS).

- `config.txt`: the lines of the table.
- `cmdline.txt`, in its one line: add `isolcpus=3 irqaffinity=0-2`, which keeps CPU 3 free for the receivers; take out a
  `console=serial0,115200` or `console=ttyAMA0,...`, which would use the port.
- No login on the port: `sudo systemctl disable --now serial-getty@ttyAMA0` (when it is there).

Reboot, then check: `cat /sys/devices/system/cpu/isolated` gives `3`, and `ls /dev/ttyAMA*` shows the ports.

**3. Programs.** `ekit` is `build/raspi/ekit` (64 bit) or `build/raspi32/ekit` (32 bit), see [Install](#install). Build the two
small ones on the Pi itself: a static program built on a newer model may not run (illegal instruction).

~~~sh
sudo install -m 755 ekit /usr/local/bin/ekit
gcc -O2 -o rxfifo tools/rxfifo/rxfifo.c && sudo install -m 755 rxfifo /usr/local/sbin/rxfifo
gcc -O2 -o ekit-web tools/monitor/ekit-web.c && sudo install -m 755 ekit-web /usr/local/sbin/ekit-web
~~~

**4. Monitor and web page.** `install.sh` once for each port that may be used, with its first settings (`GAP` for other speeds:
the table below), then start those to use now, at most 4:

~~~sh
sudo tools/monitor/install.sh ttyAMA5 38400,none,one,GAP=1.7,cpu=3 gentoo    # Pi 4; Pi 5: ttyAMA0; Pi 2 / 3: ttyAMA0 and GAP=1.2
sudo systemctl start ekit-monitor@ttyAMA5            # the same port, up to the next boot; or choose it on the page ("Devices")
sudo systemctl enable --now ekit-web                # the page, port 80
sudo systemctl enable --now ekit-setting.socket     # only if the page may change the settings and the ports
~~~

The page is `http://ADDRESS/ekit/`. There is no password: everyone who reaches the Raspberry Pi can read the data and, with
the last line, change the settings and stop a monitor. Use it in a trusted network only.

**5. A fixed name for a USB converter** (`ttyUSB0`, `ttyUSB1` change with the order in which they are found). Read the serial number with
`udevadm info -q property -n /dev/ttyUSB0 | grep ID_SERIAL_SHORT` and write `/etc/udev/rules.d/61-ekit-usb.rules` (the number must be
over 60). Only letters, digits and `_` in the name:

~~~
SUBSYSTEM=="tty", ENV{ID_SERIAL_SHORT}=="FT00XXXX", SYMLINK+="usb_a"
~~~

~~~sh
sudo udevadm control --reload && sudo udevadm trigger --action=change --subsystem-match=tty
sudo tools/monitor/install.sh usb_a 9600,none,one,GAP=3.2,cpu=3 gentoo && sudo systemctl start ekit-monitor@usb_a
~~~

**6. Check.** Reboot once and look:

~~~sh
systemctl is-active ekit-monitor@ttyAMA5 ekit-rxfifo@ttyAMA5 ekit-web     # active, three times
cat /run/ekit/index.json                                                  # the ports
ps -eLo psr,cls,rtprio,comm | grep ekit                                   # a line "3 FF 95" for each port
~~~

| The page shows | Reason |
| --- | --- |
| no frames | wiring (RX, GND), the wrong port, no traffic |
| nearly all CRC errors, "other" or short frames | baud rate, parity or stop bits: try others on the page |
| requests, but no responses (or the reverse) | the receiver sees one direction only (RS-232, RS-422: a receiver for each) |
| single frames cut in two or joined | `GAP`, see the table below |
| "in use" | another program has the port: `sudo ekit ports --open-list` |
| "cannot open the port" | `ls -l /dev/PORT`; the overlay in `config.txt` |

**Names of the registers** (optional): `/etc/ekit/ttyAMA5.regs`, the format is at the top of `examples/modbus_monitor.rb`.

**Update**: copy the new `ekit` (stop the monitors before), build `ekit-web` again, run the `install.sh` line of one port again (the settings in
`/etc/ekit` stay), then `sudo systemctl restart ekit-web 'ekit-monitor@*'`.

**Apache in place of `ekit-web`** (when it is there already): leave out `systemctl enable --now ekit-web`, keep the program for the
settings (it runs as a CGI program, `mod_cgid`), and

~~~sh
sudo cp tools/monitor/ekit.apache.conf /etc/apache2/modules.d/99_ekit.conf   # Gentoo; Debian: conf-available, a2enconf
sudo systemctl restart apache2
~~~

While a monitor runs, its port is in use: stop it on the time line page ("Devices") before another program, such as `ekit test`, needs the port.

### Settings of the monitor

With `cpu=N`, `install.sh` also keeps the unbound workqueues of the kernel on that CPU (`/etc/tmpfiles.d/ekit.conf`): they
hand the received bytes to the programs, and on a loaded CPU this is late now and then. Measured on a Pi 4B with a
NUCLEO board as the bus, 38400, `GAP=1.2`, gaps of 1.8 ms (the limit of MODBUS is 1.75 ms), frames lost (merged with the next):

| | all CPUs loaded | no load |
| --- | --- | --- |
| workqueues on all CPUs but N | 13 of 6455 | 0 of 13270 |
| workqueues on CPU N (`install.sh`) | 0 of 28936 | 1 of 20499 |

With gaps of 5 ms no frame was lost in either case (2339 frames).

The settings are in `/etc/ekit/ttyAMA5.conf` (then `systemctl restart ekit-monitor@ttyAMA5`).

They can be changed on the page too (#33): 1200, 9600, 19200, 38400 or 115200, parity none, even or odd, 1 or 2 stop bits. This is
off until `ekit-setting.socket` is enabled, because everyone who reaches the page can then change them, for all viewers.

The web server only hands the request over; `ekit-setting` takes the values above and nothing else, writes them to
`/etc/ekit/PORT.conf` and restarts the monitor (its counters start again, the recording stays). `GAP` follows the baud rate and the length of a
character (10 bits; 11 or 12 with parity or 2 stop bits); a `GAP` set by hand stays as long as the baud rate is the same:

| `GAP` in ms | 1200 | 9600 | 19200 | 38400 | 115200 |
| --- | --- | --- | --- | --- | --- |
| `ttyAMAn` of a Pi 4 / 5 | 54.3 .. 59.6 | 6.8 .. 7.5 | 3.4 .. 3.8 | 1.7 .. 1.9 | 0.6 .. 0.7 |
| `ttyAMAn` of a Pi 2 / 3 | 36.8 .. 38.6 | 4.6 .. 4.9 | 2.3 .. 2.5 | 1.2 .. 1.3 | 0.4 .. 0.5 |
| others (USB converters) | 25.1 .. 30.1 | 3.2 .. 3.8 | 2.0 | 2.0 | 2.0 |

The PL011 gives pieces of 4 (Pi 2 / 3: 2) bytes, and what is left at the end of a frame 32 bits late. So at 1200 .. 19200
a frame needs a gap of about 6 characters behind it (9600: 6 ms); with the 3.5 characters of MODBUS alone two frames can become one. The page reads the data
every second: add `env=!ekit_data` to the `CustomLog` line of Apache to keep these requests out of the log.
`ekit-monitor@` starts `ekit-rxfifo@` for the FIFO level; it is for the PL011 UARTs (`ttyAMAn`) and does nothing for others.

Gaps near the limit of MODBUS (1.8 ms at 38400) on a Pi 4B, three UARTs with the same signal and no load, frames merged with the next
(`ondemand`: the CPU clock goes down when there is little to do; `performance`: always the highest):

| | `ondemand` | `performance` |
| --- | --- | --- |
| `GAP=1.8` | 18 of 9720 | 0 of 6210 |
| `GAP=1.7` | 5 of 18243 | 6 of 47337 |

With gaps of 5 ms and `GAP=1.8` `ondemand` lost nothing (41875 frames on each of the three, all the same). The 6 are two
moments within 2 s, at which all three ports were late together (reason not known): at such short gaps a joined frame now and then cannot be
ruled out. `performance` helps clearly at `GAP=1.8`; at `GAP=1.7` the difference is small.

`ekit-monitor@` starts `ekit-cpu`: the governor is `performance` while at least one monitor runs, and that of before (such as `ondemand`)
again when the last one has stopped. Not wanted: `sudo systemctl mask ekit-cpu`.

Both pages are in Japanese, English and Chinese (simplified): that of the browser, or the one chosen in the list at the top, which is
kept in that browser. Messages of `ekit-setting` and errors in the register definitions are in English.

#### Which ports are monitored

They are chosen on the time line page when they are used, with the button "Devices" (#34; the same socket): every port with
an `/etc/ekit/PORT.conf` (one `install.sh` for each) is in the list. At most 4 at the same time, 3 of them UARTs of the
Raspberry Pi (`MAX=4`, `UARTS=3`; other numbers in `/etc/ekit/limits`).

- After a boot nothing is monitored, and the ports are free for other programs, until they are chosen. The last choice is remembered and
  marked when the dialog is opened: one click starts it again.
- "Stop all" ends the monitors and keeps the choice. The recording stays in RAM and on the page until it is loaded again.
- "Start with these when the Raspberry Pi starts": the chosen ports are monitored after each boot too.
- The choice is in `/etc/ekit/devices` (`BOOT=0` or `1`, `PORTS=...`). Without this file, as after an update, the ports that run or are enabled
  count as chosen, and they go on starting at a boot if they did. By hand, without the page: `systemctl enable --now ekit-monitor@PORT`.

UART4 of a Pi 4 (`ttyAMA4`, GPIO8 / 9, pins 24 / 21) has the pins of SPI0. With `install.sh ttyAMA4 ...` the service
`ekit-uart4` gives them to UART4 while `ttyAMA4` is monitored and back to SPI0 when it is not, without a reboot: no `dtoverlay=uart4` in
`config.txt`, `dtparam=spi=on` stays. While a program or a driver of the kernel uses SPI0, `ttyAMA4` cannot be chosen.
**Never wire an SPI device and the bus to be monitored to these pins at the same time.** `dtoverlay uart4` by hand while SPI0 is on leaves
GPIO8 taken in the kernel until the next reboot.

#### Pictures of a camera around a problem

With a USB camera (UVC, MJPEG) the time line page shows what the device looked like when a problem came (#37). `ekit-cam` keeps the
pictures of the last seconds in RAM, follows the recordings of all the monitored ports, and saves the pictures from 5 s before to 5 s
after a CRC error, an exception, a request without an answer, a register value that meets a condition (`-R`), or a frame that matches a regular expression (`-P`). A "CRC error" that is only two or more whole frames joined is left out.

A request has no answer when the next request comes in its place, when the answer starts later than 1 s after the end of the request, or when nothing comes any more.
The time of the request on the line is taken from its length and the baud rate (#37): a write of 123 registers takes 2.3 s at 1200 bps. In recordings of a
monitor before 1.00.50, which do not have the baud rate, the 1 s counts from the start of the request.
Not counted: a broadcast (slave 0), a damaged or unknown frame in place of the answer, function codes other than 03, 04, 06 and 16. A
write FC06 that is sent again within 1 s looks like its echo and is not found. The time line marks these requests as well ("no answer", always with 1 s after the request; `-w` is for the pictures only).

```sh
gcc -O2 -o ekit-cam tools/monitor/ekit-cam.c && sudo install -m 755 ekit-cam /usr/local/sbin/ekit-cam
sudo tools/monitor/install.sh ttyAMA0 38400,none,one,GAP=1.7,cpu=3 gentoo      # the line of one port again: page and service (settings stay)
sudo systemctl enable --now ekit-cam
```

With `ekit-web`: build and install it again, then restart it. With Apache: copy `ekit.apache.conf` again, then reload it.

On the page: the button "Camera pictures" opens the last problem with the recording of the same time beside it; in a recording, the
button "picture" in the line of an error opens the picture of that moment. Step, play and slider move through the pictures, the line of
the same time is marked. The pictures of a problem are there about 7 s after it.

Options in `/etc/ekit/camera`, then `sudo systemctl restart ekit-cam`; for example `CAM=-s 1920x1080 -f 10 -t crc`:

| Option | Default | |
|---|---|---|
| `-d` | `/dev/video0` | camera |
| `-s` | `1280x720` | size of the pictures |
| `-f` | `15` | pictures kept in a second |
| `-b`, `-a` | `5`, `5` | seconds before and after the problem |
| `-i` | `30` | seconds from the end of an event to the next one at least; further problems within an event are counted |
| `-m` | `300` | MB of pictures kept, the oldest are deleted first |
| `-t` | `crc,exception,noanswer` | what is a problem |
| `-w` | `1` | seconds after which an answer is too late (`noanswer`) |
| `-R` | none | a register whose value starts to meet a condition is a problem too, see below; up to 32 times |
| `-P` | none | a frame that matches a regular expression is a problem too, see below; up to 32 times |

The button "Picture conditions" of the time line page adds and deletes conditions (limits, error bits, regular expressions) and chooses the
problems of `-t`; it shows the last value and how often each condition was met ("not read yet": nobody has read this register). It needs
`ekit-setting.socket`, and everyone who reaches the page can use it. The conditions are in `/etc/ekit/camera.rules`, which can be edited by hand
as well; `ekit-cam` reads it again when it changes, without a restart (another file: `-c FILE`):

```
# R: as -R, P: as -P, then a name if wanted; T: as -t, instead of it
R ttyAMA0,HR:S1:100,F,4..10 level
R ttyAMA0,IR:S1:0,&0x8001 device failure
P ttyAMA0,^0106012C
T crc,noanswer
```

The same as options: `-R PORT,REGISTER[,FORMAT[,swap]],CONDITION`, without blanks and quotes, for example

`CAM=-R ttyAMA0,HR:S1:100,F,>=25.5 -R ttyAMA0,IR:S2:256,change`

| Part | |
|---|---|
| `PORT` | the monitored port, as in the list of the page |
| `REGISTER` | `HR:S1:100`, `IR:S2:0x100`: holding or input register, slave, address (that of the frame, from 0) |
| `FORMAT` | `W` (16 bits without sign, when left out), `S` 16 bits with sign, `D` / `I` 32 bits without / with sign, `F` float, `Q` / `J` 64 bits, `V` double; small letters: the bytes the other way round (little endian); then `swap` or `swap2` as in the register definitions |
| `CONDITION` | `A..B` (outside of A to B; NaN is outside too), `>N` `>=N` `<N` `<=N` `==N` `!=N`, `&N` (one of these bits goes on, for error flags: `&0x8001`; formats `W` `S` `D` `I`), or `change` |

- The pictures are those around the frame with which the value starts to meet the condition (read, or written with FC06 or FC16). Not again
  before it was out of the condition once; `change`: every change. The first value after the start of `ekit-cam` is no problem.
- `&N`: every bit of N that goes on is one, also while others are on already, and those that are on in the first value.
- Only values that the master reads or writes are seen, at the time of that frame. One that was joined with another frame, or that came
  after a damaged one, is left out: the next reading counts.
- A value that changes all the time keeps the pictures of other problems away (`-i`). Only the conditions, no errors: `-t none -R ...`.
- On the page the line of that frame has the button "picture" too. A condition that is not understood stops `ekit-cam`:
  `journalctl -u ekit-cam` tells which one.

`-P PORT,REGEX`, without blanks and quotes, for devices that exchange error information in their own way, for example

`CAM=-P ttyAMA0,^0106012C -P *,^..10.*DEAD`

| Regular expression | The frame |
|---|---|
| `^0106012C` | slave 1, FC06, register 0x012C: any value written to it |
| `^010302..05$` | slave 1, a response FC03 with one register whose low byte is 05 |
| `^(01\|02)8[346]` | an exception of slave 1 or 2 to FC03, FC04 or FC06 |
| `^..41` | function code 0x41 (not a standard one) of any slave |
| `^..10.*DEAD` | FC16 with the bytes DE AD somewhere after the function code |

- An extended regular expression (POSIX, as `grep -E`) without `\`; write `|` alone, the `\` before it in the table is only for the table.
  It is compared with the frame as hex digits without blanks and without the CRC, e.g. `0106012C0005`; one digit is one character, so a
  byte is `..`. Small letters are the same as capital ones.
- Without `^` the match can be anywhere, but it starts at a whole byte. An expression that matches everything (`.*`) is refused.
- The port `*` is every monitored port.
- A response FC03 / FC04 does not tell its register: for the value or the error bits of one register `-R` is better. End the
  expression with `$`: a request for a register 0x02xx begins with `010302` too. A response that matches counts once, until the
  response to the same request does not match any more: an error that is polled again and again is one problem.
- Any other frame counts every time it matches (within `-i` after an event there are no new pictures); the echo of a write FC06 does not.
- Two whole frames that were joined are compared one by one, a damaged frame is not compared.

**On a HART port** (#29) the register is a place in the data of a command, for example

`CAM=-R hart_1,HART:A3:C200:D0,F,4..10 -R hart_1,HART:C*:S1,&0x80 -P hart_1,^0283C8`

| Part of `HART:A3:C200/01:D4` | |
|---|---|
| `A3:` | the device: its polling address, or the 5 byte address as on the page (`A2612345678:`); left out: every device |
| `C200` | the command; `C*`: every command |
| `/01` | only when the data of the request starts with these bytes (hex); may be left out |
| `D4` | the byte: `D0` .. data of a response or burst after the two status bytes, `S0` and `S1` the status bytes, `Q0` .. data of a request |

- `FORMAT` also has `B` (8 bits, when left out) and `C` (8 bits with sign). Which command has what at which byte, and what the bits mean,
  is not known to ekit: take it from the documents of the device.
- Each device and command is compared with its own last value (`S1`: each device), so devices that answer in turn do not disturb each other.
- `-P`: the hex digits without the preamble and the check byte, e.g. `0283C802AA55`. A response that matches counts once, as above.
- `crc` is also a wrong check byte or a frame that was cut off; `noanswer`: after 4 s (`-w` if it is longer) or with the next request.
  `exception` does not exist there: use a condition on a status byte.

- **Everyone who can open the page can see the pictures** (it has no password): aim the camera at the device only.
- The pictures are in `/run/ekit-cam` (RAM, nothing on the SD card) and are lost at a reboot. An event at 1280x720 with 150 pictures
  was about 24 MB, at 1920x1080 about 33 MB: set `-m` to what the Raspberry Pi has free.
- The time of a picture is that of the camera driver. Measured with one camera and an LED that changes at the start of a frame (640x480,
  1280x720, 1920x1080): a picture already showed the LED going on up to about 19 ms after its time, and still showed it on when it went off
  up to about 13 ms before. No correction is made.
  Another camera or a darker place can differ. With 15 pictures a second there is one every 67 ms.
- In a dark place the automatic exposure of many cameras lowers the rate: one gave 4 pictures a second instead of 20 (`-f` cannot raise
  it). More light on the device is best; `v4l2-ctl -d /dev/video0 -c exposure_dynamic_framerate=0` keeps the rate, but the pictures are
  dark (not every camera has it; to be set again when the camera was plugged in again).
- Influence on the reception, Pi 4B with three UARTs at 38400 and a USB converter at 9600, no pause between the frames (gaps of 1.8 ms),
  1280x720 at 15 a second, pictures saved nearly all the time: no byte lost; frames joined with the next 0 to 3 of 9051 in 70 s on a UART
  (without the camera 0), with all CPUs busy 1 to 8 of 9047 (without 0 to 5). `ekit-cam` took 1.4 % of a CPU and 77 MB.
- A camera that drops off the USB bus (`error -71` in `dmesg`) does not stop the monitors: try another port or cable.
- Tried on a Pi 5 and a Pi 4B, one camera each. Not for Windows.

#### A HART loop as a port

A HART modem on a serial port is monitored like the other ports, and its frames are in the same time line and recording (#29):

~~~sh
sudo tools/monitor/install.sh ttyUSB0 1200,odd,one,GAP=27.6,cpu=3 gentoo
echo PROTOCOL=hart | sudo tee -a /etc/ekit/ttyUSB0.conf      # or "HART" on the page
sudo systemctl start ekit-monitor@ttyUSB0
~~~

- `PROTOCOL=hart` in `/etc/ekit/PORT.conf`, or the list of the port on the time line page (also on the register page); without it: MODBUS RTU. Baud rate, parity and stop bits stay: set them to those of the line.
  A UART without a modem works the same way with its own baud rate (`9600,odd,one`).
- The time line shows `A3` (polling address) or `A2612345678` (5 byte address), the command, and status and data as hex; a data
  field that is not that of the same command before is marked as changed. What they mean is not known to ekit.
- **Names and values instead of hex**: a [definition file](#hart-frames-hart) as `/etc/ekit/PORT.regs` (e.g. `ttyUSB0.regs`; for all who open the page),
  or "HART definitions" on the register page (kept in that browser only). Everyone who can open the page can read `/etc/ekit/*.regs`:
  what others may not read does not belong there. Conditions of the camera go on with the place of the byte (`D1`; the page shows it when the mouse is on a value).
- A request without a response within 4 s, or before the next request, is marked "no answer".
- The modem only listens. It does not hear itself: the master or the device needs a modem of its own.
- Two modems with the same serial number: name them after the USB port in a udev rule, e.g.
  `SUBSYSTEM=="tty", ENV{ID_VENDOR_ID}=="10c4", KERNELS=="1-1.1", SYMLINK+="hart_1"`.
- The pictures of a camera work for HART ports too, with conditions of their own (see above). On the register page a HART port has the commands it has seen (address, command, and the request data that
  selects the format) in place of the register ranges, and the last values of the chosen one: name, value, hex, place of the byte; those that changed are marked.

#### USB serial converters as a port

A USB serial converter can be a port too: `install.sh ttyUSB0 9600,none,one,GAP=3,cpu=3 gentoo`. It gives the data every
1 ms at best (`lowlat`), so the gaps between the frames must be a few ms. Pi 4B, FT232B, TX - RX, frames received right:

| | gap of 1.8 ms | 3 ms | 5 ms | 8 ms |
| --- | --- | --- | --- | --- |
| 9600, `GAP=3` | - | - | 217 of 217 | - |
| 9600, `GAP=4` | - | - | - | 203 of 203 |
| 38400, `GAP=1.2` | 694 of 700 | 616 of 616 | - | - |
| 38400, `GAP=2` | - | 616 of 616 | 511 of 511 | - |

The start of a frame (`smon.time`) was 0.3 .. 1.2 ms after the call that sent it (9600, 546 frames), so the order against a
UART of the Pi is right to about 1 ms.

## Repository layout

| Path | Contents |
| --- | --- |
| `Makefile` | build of all targets |
| `Source/` | C++ sources and the built-in mruby scripts |
| `Source/main.cpp` | application, `Core` class, program main |
| `Source/ekit.cpp` | ekit sub commands |
| `Source/bin2format.cpp` | `conv`, `csv`, `bin`, `hex2bin` (bin2format of MyUtilities, on the classes of embkit) |
| `Include/embkit.hpp`, `ClsValue.hpp` | the classes of embkit; `BinaryControl` (data and formats), `CppRegexp` and `ClsValue` (a typed value) are the PC side classes that came from MyUtilities |
| `Source/binedit.cpp`, `hexfile.cpp` (Intel HEX, S-record), `regexp.cpp`, `thread.cpp`, `serial.cpp`, `xlsx.cpp` | mruby classes `BinEdit`, `CppRegexp`, `WorkerThread`, `Smon`, `OpenXLSX` |
| `Source/device.cpp` | mruby classes `Gpio`, `I2c`, `Spi` |
| `Source/linux-api.cpp`, `linux-termios2.c` | serial port and console for Linux / Raspberry Pi |
| `Source/linux-device.cpp`, `mingw-device.cpp` | GPIO, I2C, SPI for Linux / Raspberry Pi (Windows: not supported) |
| `Source/gitdiff.cpp` | `gitdiff`: encodings and SVG |
| `Source/linux-git.cpp`, `mingw-git.cpp` | `gitdiff` back ends: the git command (Linux / Raspberry Pi), libgit2 (Windows) |
| `Source/device-port.cpp` | `i2c:` and `spi:` ports of `mon`, `send` and `Smon` |
| `Source/mingw-api.cpp`, `mingw-SerialControl.cpp` | serial port and console for Windows |
| `Source/xp-compat.c` | Windows XP: the functions of Vista and later that libgit2 and mruby use |
| `Source/default_options.rb` | option handling, `-1`, binary editor, script classes |
| `Source/default_script.rb` | serial monitor |
| `Source/help.txt`, `help.s` | text of `--help-misc` and the self test (LZ4 compressed into the binary) |
| `scripts/` | mruby scripts in the binary, run as `ekit:NAME` (`xymodem.rb`: `xmodem`, `ymodem`; `hart.rb`: `hart`; `test.rb`: [Test library](#test-library-ekittestrb-ekitdevices)) |
| `devices/` | definitions of devices for test scripts, in the binary as `ekit:devices/NAME` |
| `Include/` | headers (`embkit.hpp`: classes shared by the sources, `bin2format.hpp`: `conv`, `csv`, `bin`, `hex2bin`, `device.hpp`: GPIO, I2C, SPI, `pack.hpp`: script pack, `gitdiff.hpp`: `gitdiff`, `SerialControl.hpp`: serial port interface, `CmdOptions.hpp`: option parser) |
| `mruby-config/` | mruby build settings for each target |
| `patches/` | fixes applied to the third party sources |
| `cmake/` | cmake toolchain files for the cross builds |
| `Source/pack.cpp` | script pack (`pack`, `run PACK.lz4`, the self test in the binary) |
| `tools/gapeval/` | the measurement of the GAP timer (#7): `gapsend.c` (packets with exact gaps), `gaprecv.rb` (ekit cuts them), `gapana.py`, `chunk.c` (how a UART gives the bytes) |
| `tools/monitor/` | a Raspberry Pi as a MODBUS RTU monitor (#31): systemd units, web page, Apache configuration or `ekit-web.c` (a small web server), `ekit-cam.c` (camera pictures around a problem, #37), `install.sh` |
| `tools/rxfifo/` | the receive FIFO level of a Raspberry Pi UART, for frames longer than 8 / 16 bytes (#30; root, Raspberry Pi only) |
| `tools/lz4pack.c` | build tool for the `--help-misc` text, the self test and the license text (LZ4; `-a`: a script pack, `NAME=PATH`: a file under another name) |
| `doc/test-setup.svg` | wiring of the test environment (Raspberry Pi 5) |
| `examples/` | example mruby scripts for `ekit run` ([examples/README.md](examples/README.md)) |
| `LICENSE`, `THIRD-PARTY-NOTICES.txt` | license of ekit, licenses of the third party software (shown by `ekit license`) |
| `test/` | self test (`run.rb`, `t_*.rb`, `data/`; `data/gitrepo`: a small repository for `gitdiff`): LZ4 compressed into the binary (`ekit test`) |
| `test-script/` | mruby script samples |
| `build/` | build outputs (not committed) |

## License

ekit is released under the [MIT License](LICENSE). Copyright (c) 2018-2026 Shouji Igarashi.

The binaries contain third party software (mruby, OpenXLSX with pugixml, miniz and nowide,
QR Code generator library, LZ4, GNU libiconv, and libgit2 in the Windows binary) and the C/C++ runtime of the tool chain (statically linked).
Their licenses are in [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt), and `ekit license`
prints them from the binary, so a copy of the binary carries them.
