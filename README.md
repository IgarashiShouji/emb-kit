# smon (embkit)

`smon` is a command line tool for embedded development on the PC side.
It monitors half duplex serial lines, sends test data, calculates checksums,
converts data, and runs test sequences written in mruby.

It runs on Linux (x86_64), Windows (x86_64) and Raspberry Pi (aarch64).
Each one is a single statically linked executable: copy the file and run it.

## Contents

- [Features](#features)
- [Build](#build)
- [Install](#install)
- [Self test](#self-test)
- [Usage](#usage)
  - [Command line options](#command-line-options)
  - [Serial monitor](#serial-monitor)
  - [One shot send (`-1`)](#one-shot-send--1)
  - [Utility options](#utility-options)
  - [Binary edit mode](#binary-edit-mode)
- [mruby scripting](#mruby-scripting)
- [Known issues](#known-issues)
- [Repository layout](#repository-layout)

## Features

- Monitor several serial ports at the same time, with a time stamp and gap / time out events
- Send data from the keyboard while monitoring, or as a one shot command
- RTS control for RS-485 style half duplex lines
- CRC32 / CRC16 (MODBUS) / CRC8 / checksum / XOR sum, float conversion
- Binary editor (interactive) and QR code (SVG) generator
- mruby scripting for test sequences, with binary, regexp, thread, serial and xlsx classes

## Build

All targets are built on a Linux PC. Windows and Raspberry Pi are cross builds.

### Requirements

| Target | Toolchain | Notes |
| --- | --- | --- |
| all | `make`, `cmake`, `git`, `ruby`, `flock`, `gcc` / `g++` (C++17) | `ruby` runs the mruby build |
| `linux` | host `gcc` / `g++` | static glibc and libstdc++ (`libc.a`, `libstdc++.a`) |
| `windows` | [MXE](https://mxe.cc/) `x86_64-w64-mingw32.static` (in `/opt/mxe`) | |
| `raspi` | `aarch64-unknown-linux-gnu-gcc` / `g++` (e.g. Gentoo `crossdev`) with static glibc | |

On Gentoo, the Raspberry Pi toolchain can be made with `crossdev --target aarch64-unknown-linux-gnu`.

### Make targets

~~~text
make                # linux, windows and raspi
make -j8            # the same, in parallel
make linux          # one target
make windows raspi  # some targets
make help           # all targets and options
~~~

| Target | Output |
| --- | --- |
| `linux` | `build/linux/smon` |
| `windows` | `build/windows/smon.exe` |
| `raspi` | `build/raspi/smon` |
| `deps` | download the third party sources only |
| `doc` | Doxygen document (`doxygen Doxyfile`) |
| `clean` | remove `build/` |
| `clean-linux`, `clean-windows`, `clean-raspi` | remove one target |

| Option | Default | Meaning |
| --- | --- | --- |
| `LINUX_MARCH` | (none) | CPU specific optimization for `linux`, e.g. `LINUX_MARCH=-march=native` |
| `RASPI_MARCH` | (none) | CPU specific optimization for `raspi`, e.g. `RASPI_MARCH=-mcpu=cortex-a76` (Raspberry Pi 5 only) |
| `MXE_DIR` | `/opt/mxe` | MXE install directory |
| `WINDOWS_PREFIX` | `x86_64-w64-mingw32.static-` | Windows toolchain prefix |
| `RASPI_PREFIX` | `aarch64-unknown-linux-gnu-` | Raspberry Pi toolchain prefix |

Without the `*_MARCH` options, the binaries run on any CPU of the architecture.

### Third party sources

`make` downloads these into the repository directory on the first build (they are not committed):

| Directory | Source | Version |
| --- | --- | --- |
| `mruby/` | <https://github.com/mruby/mruby> | 4.1.1 (with its submodule Prism) |
| `OpenXLSX/` | <https://github.com/troldal/OpenXLSX> | v0.5.1 |
| `QR-Code-generator/` | <https://github.com/nayuki/QR-Code-generator> | v1.8.0 |
| `lz4/` | <https://github.com/lz4/lz4> | v1.11.1 |
| `MyUtilities/` | <https://github.com/IgarashiShouji/MyUtilities> | master |

The versions are set at the top of the `Makefile` (`MRUBY_VERSION`, `OPENXLSX_VERSION`, ...).
After changing one, `make` checks out that version in the existing clone and rebuilds what uses it
(`<directory>/.embkit-version` records the version that is checked out).

Fixes for a third party version are kept in `patches/<directory>/<version>-*.patch` and are
applied after the checkout (now: mruby 4.1.1, writing to `NUL` on Windows).

mruby is built for each target in `mruby/build/` with the settings in `mruby-config/`.
OpenXLSX is built in `build/<target>/OpenXLSX/` as one static library together with its
dependencies pugixml and miniz, which cmake downloads in the versions that OpenXLSX pins
(and nowide for Windows).

## Install

Copy the one file to the target machine. No other files are needed.

~~~text
scp build/raspi/smon pi@raspberrypi:~/bin/
~~~

- Linux / Raspberry Pi: the user needs read/write access to the serial device,
  e.g. add the user to the `dialout` (or `uucp`) group, or `sudo chmod a+rw /dev/ttyUSB0`.
- Raspberry Pi: the binary needs Linux kernel 6.1 or later.
- Windows: give the port as `COMn` (`COM10` and above are opened as `\\.\COM10` automatically).

## Self test

`make` also copies the self test next to each binary, in `build/<target>/test/`.
Copy the whole `build/<target>/` folder to the target machine and run the test there:
it lists which features work in that environment.

~~~text
scp -r build/raspi pi@raspberrypi:~/embkit     # smon and test/
ssh pi@raspberrypi ~/embkit/test/run.sh        # Linux / Raspberry Pi
test\run.bat                                   # Windows (in the copied windows folder)
~~~

Each check prints one line, and the summary lists the checks that did not pass:

~~~text
[INFO] env      platform  (Linux aarch64 (Raspberry Pi 5 Model B Rev 1.0))
[OK  ] binedit  set / get
[OK  ] serial   open (no port): RuntimeError  (RuntimeError: open: /dev/ttyEMBKIT-NONE: No such file or directory)
[SKIP] serial   send / receive  (no port given: ...)

summary: 82 OK, 0 NG, 1 SKIP
~~~

| Mark | Meaning |
| --- | --- |
| `OK` | works |
| `NG` | does not work (the exit status is 1) |
| `SKIP` | not tested here (e.g. no serial port given) |
| `INFO` | environment: version, platform, serial ports |

The same lines are written to `test/result.txt` to keep a record. Temporary files go to `test/work/`.

Serial ports are tested only when given on the command line (same strings as for `smon`):

| Command | Test |
| --- | --- |
| `run.sh` | no serial port |
| `run.sh /dev/ttyUSB0` | loop back: connect TX and RX of the port |
| `run.sh /dev/ttyUSB0 /dev/ttyUSB1` | two ports connected to each other (null modem cable) |
| `run.bat COM3 COM4` | the same on Windows |

The test scripts are `test/run.rb` (framework and summary) and `test/t_*.rb` (one file for each
area: command line, Core, BinEdit, CppRegexp, WorkerThread, OpenXLSX, Smon).
They can also be run from the source tree: `build/linux/smon -m test/run.rb [PORT_A [PORT_B]]`.

## Usage

### Command line options

~~~text
smon [options] [port...]
~~~

~~~text
smon.exe [Options]:
  --comlist                 print com port list
  --pipelist                print pipe name list
  -g [ --gap ] arg          time out tick. Default   30 ( 30 [ms])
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
- With no port and no option, `smon` starts the [binary edit mode](#binary-edit-mode).

### Serial monitor

~~~text
smon PORT[,SETTING...] [PORT[,SETTING...]...]
~~~

~~~text
smon /dev/ttyUSB0,9600,none,one /dev/ttyUSB1
smon.exe COM10,1200,odd,one COM12,19200,none,two COM14,9600,odd,one,GAP=20,TO1=100,TO2=200,TO3=500
~~~

`PORT` is a device file (`/dev/ttyUSB0`, `/dev/pts/3`) on Linux and Raspberry Pi, or `COMn` on Windows.
`SETTING`s follow the port, separated by commas. Upper and lower case are the same.

| Setting | Meaning | Default |
| --- | --- | --- |
| a number (`9600`, `115200`, `250000`, ...) | baud rate. Linux / Raspberry Pi also accept rates that are not standard | `1200` |
| `none`, `even`, `odd` | parity | `odd` |
| `one`, `two` | stop bits | `one` |
| `rts`, `rts=true`, `rts=false` | RTS control: RTS is on while sending, and off while receiving | `rts=true` |
| `GAP=ms` | gap time out: end of a frame | `30` (or `-g`) |
| `TO1=ms`, `TO2=ms`, `TO3=ms` | time out 1 / 2 / 3 after the last received byte | `300`, `500`, `1000` (or `-t`, `--timer2`, `--timer3`) |

The data bits are always 8, with no flow control.
A setting that is not given takes the value of the port before it in the list
(the first port takes the default).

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

### One shot send (`-1`)

Send each data to the port in turn and print what is received until the time outs.

~~~text
smon -1 PORT[,SETTING...] DATA [DATA...]
~~~

~~~text
smon -1 /dev/ttyUSB0,9600 0103000000010A
smon.exe -1 COM11,9600,odd,one,GAP=80,TO1=100,TO2=200,TO3=500 tx:1234 11223344 01020304
~~~

`DATA` is hex (`11223344`, `'11 22 33'`) or text (`tx:text`).

### Utility options

| Command | Output | Meaning |
| --- | --- | --- |
| `smon -c 010300000001` | `840A: 010300000001` | CRC16 for MODBUS RTU |
| `smon --crc8 0102` | `BB: 0102` | CRC8 |
| `smon -s 010203` | `00: 010203` | XOR sum |
| `smon -s '~:010203'` | `FA: 010203` | checksum (two's complement of the byte sum) |
| `smon -F 3F800000` | `1.000000: 3F800000` | big endian float (8 hex digits) |
| `smon -f 0000803F` | `1.000000: 0000803F` | little endian float (8 hex digits) |
| `smon -3 text > qr.svg` | SVG | QR code of the text |
| `smon --comlist [regexp]` | port names | serial ports (with the USB serial ID on Linux), filtered by the regexp |
| `smon --pipelist [regexp]` | pipe names | named pipes (Windows) |
| `smon -v` | version | versions of smon and the libraries |
| `smon --help-misc` | text | options and examples |

### Binary edit mode

`smon` or `smon -2` starts an interactive binary editor. Type a line and press Enter.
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

Commands can also be given from a file: `smon < commands.txt`.

## mruby scripting

~~~text
smon -m script.rb [ARG...]
smon -m lib.rb,test.rb [ARG...]     # several files, run in order
~~~

The script runs with [mruby 4.1](https://mruby.org/) and the classes below.
All targets have the same gems: the `default` gem box (with `Regexp` of mruby-regexp) and `exit`.
`ARG`s are given to the script by `Core.args`.

If a script raises an error, smon prints it to stderr with the file name and line number and
stops (the following files are not run). The exit status is 1 after an error, and the value
given to `exit` otherwise.

~~~text
$ smon -m lib.rb,main.rb
trace (most recent call last):
    [1] main.rb:2
lib.rb:2:in helper: undefined method 'no_such_method' (NoMethodError)
$ smon -m bad.rb
bad.rb:3:0: syntax error, unexpected end of file
~~~

The built-in scripts are good examples:
[`Source/default_script.rb`](Source/default_script.rb) (the serial monitor) and
[`Source/default_options.rb`](Source/default_options.rb) (the options, `-1` and the binary editor).

| Class | Overview |
| --- | --- |
| [Core](#core) | system functions |
| [BinEdit](#binedit) | binary data |
| [CppRegexp](#cppregexp) | regexp (C++ `std::regex`) |
| [WorkerThread](#workerthread) | worker thread |
| [Smon](#smon) | serial ports |
| [OpenXLSX](#openxlsx) | xlsx files |
| [SvgSequence](#svgsequence) | sequence chart in SVG |

### Core

| Method | Returns |
| --- | --- |
| `Core.args` | arguments of the command line (ports and `ARG`s) as an array |
| `Core.opts` | options of the command line as a hash, e.g. `{"gap"=>50}` |
| `Core.prog` | path of the program |
| `Core.date` | date and time, e.g. `"2026/12/17 14:50:03.975"` |
| `Core.tick` | ms since the last call |
| `Core.exists(path)` | `true` if the file exists |
| `Core.timestamp(path)` | last write time of the file (`ctime()` format) |
| `Core.makeQR(text)` | QR code as SVG text |
| `Core.gets` | one line of the standard input (`nil` at the end) |
| `Core.gets(smon, bin) { \|idx, state\| ... }` | one line of the standard input, calling the block on each serial event (see [Smon](#smon)) |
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
bin.crc32   # => "40EFAB9E"
bin.crc16   # => "0EB2"   CRC16 for MODBUS RTU
bin.crc8    # => "98"     x8 + x7 + x6 + x4 + x2 + 1
bin.sum     # => "D3"     two's complement of the byte sum (S-record, Intel HEX)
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
~~~

A number after `a`, `A`, `h`, `H` is the length. Spaces in the format are ignored.

| Format | Type | Format | Type |
| --- | --- | --- | --- |
| `c` | signed 8 bit | `b` | unsigned 8 bit |
| `s` | signed 16 bit, little endian | `S` | signed 16 bit, big endian |
| `w` | unsigned 16 bit, little endian | `W` | unsigned 16 bit, big endian |
| `i` | signed 32 bit, little endian | `I` | signed 32 bit, big endian |
| `d` | unsigned 32 bit, little endian | `D` | unsigned 32 bit, big endian |
| `f` | float, little endian | `F` | float, big endian |
| `a` | text | `A` | text, reversed byte order |
| `h` | hex string | `H` | hex string, reversed byte order |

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
| `Smon.comlist`, `Smon.pipelist` | serial ports / named pipes |
| `smon.send(idx, data)` | send hex or `tx:text` to the port |
| `smon.read_wait(bin)` | wait for an event and read the data into `bin` |
| `smon.timer(Smon::CTIMER, ms)` | periodic timer event |
| `smon.close` | close the ports |
| `Smon::GAP`, `TO1`, `TO2`, `TO3` | events: gap and time outs |
| `Smon::CTIMER`, `UTIMER`, `CACHE_FULL`, `CLOSE`, `NONE` | events: timer, buffer full, closed, none |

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

Errors in the C++ code of the other classes (BinEdit, OpenXLSX, ...) are raised as `RuntimeError` too.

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

## Repository layout

| Path | Contents |
| --- | --- |
| `Makefile` | build of all targets |
| `Source/` | C++ sources and the built-in mruby scripts |
| `Source/main.cpp` | application, `Core` class, program main |
| `Source/binedit.cpp`, `regexp.cpp`, `thread.cpp`, `serial.cpp`, `xlsx.cpp` | mruby classes `BinEdit`, `CppRegexp`, `WorkerThread`, `Smon`, `OpenXLSX` |
| `Source/linux-api.cpp`, `linux-termios2.c` | serial port and console for Linux / Raspberry Pi |
| `Source/mingw-api.cpp`, `mingw-SerialControl.cpp` | serial port and console for Windows |
| `Source/default_options.rb` | option handling, `-1`, binary editor, script classes |
| `Source/default_script.rb` | serial monitor |
| `Source/help.txt`, `help.s` | text of `--help-misc` (LZ4 compressed into the binary) |
| `Include/` | headers (`embkit.hpp`: classes shared by the sources, `SerialControl.hpp`: serial port interface, `CmdOptions.hpp`: option parser) |
| `mruby-config/` | mruby build settings for each target |
| `patches/` | fixes applied to the third party sources |
| `cmake/` | cmake toolchain files for the cross builds |
| `tools/lz4pack.c` | build tool for the `--help-misc` text |
| `test/` | self test (`run.rb`, `t_*.rb`, `run.sh`, `run.bat`): copied to `build/<target>/test/` |
| `test-script/` | mruby script samples |
| `build/` | build outputs (not committed) |
