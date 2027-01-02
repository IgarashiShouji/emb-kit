# Examples

mruby scripts for `ekit run`. Copy one and change it for your board.
Each script prints its usage when it is run without arguments.

| Script | What it does | Run |
| --- | --- | --- |
| [i2c_regs.rb](i2c_regs.rb) | dump, read and write the registers of an I2C device; `-i`: type the commands in | `ekit run i2c_regs.rb 1,0x08` |
| [spi_loopback.rb](spi_loopback.rb) | SPI loop back check (MOSI and MISO wired): random data at 100k/1M/10M Hz in the modes 0-3 | `ekit run spi_loopback.rb 0.0` |
| [gpio_loop.rb](gpio_loop.rb) | drive one GPIO and check the level and the edge of another GPIO wired to it | `ekit run gpio_loop.rb 23 24` |
| [modbus_monitor.rb](modbus_monitor.rb) | MODBUS RTU monitor (listen only): the register ranges in use, the values of the one selected and the frames on the bus, on one screen (escape codes, keys); float, uint32, ... of 2 or 4 registers from a definition file | `ekit run modbus_monitor.rb /dev/ttyUSB0,9600,none,one,GAP=5 -d modbus_regs.txt` |
| [modbus_traffic.rb](modbus_traffic.rb) | MODBUS RTU requests and responses of a master and two slaves on one port, to test the monitor | `ekit run modbus_traffic.rb /dev/ttyUSB1,9600,none,one` |
| [greenpak.rb](greenpak.rb) | GreenPAK (CHIP: SLG46826): read, write and verify the NVM (configuration) and the EEPROM, from a Go Configure export; `ram`: load a circuit into the registers only | `ekit run greenpak.rb SLG46826 1 write design.txt` |
| [greenpak_ram_test.rb](greenpak_ram_test.rb) | check a GreenPAK SLG46826 over I2C only, with the Test library: load a circuit into the registers, compare, reset; the NVM is not written | `ekit run ekit:test.rb,ekit:devices/greenpak_slg46826.rb,greenpak_ram_test.rb 1 SLG46826V_nvm.txt` |
| [greenpak_nvm_check.rb](greenpak_nvm_check.rb) | check a GreenPAK running the [sample design](#sample-designs) SLG46826V_nvm (SPI data inverted by a DFF) | `ekit run greenpak_nvm_check.rb` |
| [eeprom.rb](eeprom.rb) | I2C serial EEPROM (CHIP: AT24CM01): hex dump, save to / write from a binary file, verify, fill, and a write check that puts the data back | `ekit run eeprom.rb AT24CM01 1 read 0 64` |
| [eeprom_test.rb](eeprom_test.rb) | write test of an I2C EEPROM with the Test library; the old data is written back | `ekit run ekit:test.rb,ekit:devices/eeprom_24xx.rb,eeprom_test.rb AT24CM01 1 0 256` |

The GPIO, I2C and SPI scripts use the [Gpio, I2c, Spi](../README.md#gpio-i2c-spi) classes, so they run
on Linux (Raspberry Pi) only. The MODBUS scripts use [Smon](../README.md#smon) (serial ports): Linux and Windows.
The outputs below are from the [test environment](../doc/test-setup.svg): a Raspberry Pi 5 with an
SLG46826V on I2C-1 and the jumpers GPIO23-GPIO24 and MOSI-MISO.
The [sample designs](#sample-designs) of the GreenPAK use another
wiring: with SLG46826V_nvm2 the GreenPAK takes the place of the jumpers (GPIO24 -> GPIO23).

## i2c_regs.rb

~~~
$ ekit run i2c_regs.rb 1,0x08 r 00 4
00: 03 EC 00 06
$ ekit run i2c_regs.rb 1,0x08 -i
> r F0 2
F0: 3E 12
> d 00 32
      00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F
00: 03 EC 00 06 0C 00 00 00 00 00 00 00 00 00 00 00
10: 00 00 00 00 00 00 80 A2 F6 1D FA 7E 07 00 00 00
> q
$ ekit run i2c_regs.rb 1,0x30 r 00
i2c: /dev/i2c-1 address 0x30: Remote I/O error
~~~

`w REG HEX` writes and reads the data back. Write only to registers that may be written;
some devices have a non volatile memory behind a register address.
For a device with a 2 byte register address (EEPROM), set `REG_SIZE = 2` in the script.

## spi_loopback.rb

~~~
$ ekit run spi_loopback.rb 0.0 32 5
100k mode0: OK (5 x 32 bytes)
...
10M  mode3: OK (5 x 32 bytes)
all OK
~~~

## gpio_loop.rb

~~~
$ ekit run gpio_loop.rb 23 24 4
 1: GPIO23=1 -> GPIO24=1, rising edge in 0.068 ms OK
 2: GPIO23=0 -> GPIO24=0, falling edge in 0.020 ms OK
 3: GPIO23=1 -> GPIO24=1, rising edge in 0.092 ms OK
 4: GPIO23=0 -> GPIO24=0, falling edge in 0.020 ms OK
all OK
~~~

The first pin is driven: use free pins only. The script waits for `both` edges every time,
because a new edge type (`rising` after `falling`) restarts the watch and an edge that came just
before it is lost.

## modbus_monitor.rb

A terminal version of a MODBUS RTU poll window, for a bus with its own master: it only listens.
Each frame is checked (CRC) and decoded. The screen has three parts and is drawn again after each
frame and each key:

- top left: the register ranges used on the bus, input registers and holding registers
  (`first .. last (count)`, decimal; `S1`, `S2` ... the slave, when there is more than one).
  `*` marks the range shown on the right.
- top right: the range at `*`: the data as it came (`bin:`), then each register (address: value).
  The values that changed in the last frame are shown in reverse video.
- bottom: every frame on the bus, IR or HR, the last at the bottom (time, kind, hex). Exceptions
  and CRC errors are red, writes yellow.

~~~
$ ekit run modbus_monitor.rb /dev/ttyUSB0,9600,none,one,GAP=5
 MODBUS RTU monitor  /dev/ttyUSB0,9600,none,one,GAP=5  frames 93  req 42  resp 44  write 4  exception 2  CRC error 1  (q: quit)
Input Register                  | Holding Register 0 .. 7 (8)  slave 2  00:01:17.033
  S1 256 .. 259 (4)             | bin: 03E803E903EA03EB0004000503EE03EF
  S2 256 .. 259 (4)             |     0: 03E8       1: 03E9       2: 03EA       3: 03EB
Holding Register                |     4: 0004       5: 0005       6: 03EE       7: 03EF
  S1 0 .. 7 (8)                 |
  S1 2 .. 2 (1)                 |
  S1 512 .. 512 (1)             |
* S2 0 .. 7 (8)                 |
  S2 4 .. 5 (2)                 |
--------------------------------+---------------------------------------------------------------
00:01:16.945 request  FC03  020300000008443F
00:01:17.033 response FC03  02031003E803E903EA03EB0004000503EE03EFF820
00:01:17.136 request  FC04  020401000004F006
00:01:17.225 response FC04  020408006600CA012E01925497
00:01:17.318 write    FC06  010600020009E80C
00:01:17.407 response FC06  010600020009E80C
00:01:17.495 request  FC03  01030200000185B2
00:01:17.584 exception FC03 code 02 018302C0F1
00:01:17.669 CRC error      010300000008FFFF
~~~

| Frame | What the monitor does |
| --- | --- |
| FC03 / FC04 request | adds the range (slave, first address, count) to the list |
| FC03 / FC04 response | stores the values of the range of its request: holding registers / input registers |
| FC06, FC16 (0x10) request | adds the range written and stores its values (holding registers) |
| exception (FC + 0x80), CRC error | counted and shown in red; a range with no response stays empty |

| Key | |
| --- | --- |
| up / down (or k / j) | move `*` |
| PageUp / PageDown | move `*` by a page |
| q | end (Ctrl-C ends too; the terminal is set back either way) |

- `GAP=` (ms) splits the frames: shorter than the time between a request and its response, longer
  than a pause inside a frame.
- `-l LOG`: each frame also to a file. `-c N`: no screen, stop after N frames and print the ranges
  and their values (a test without a terminal). `-r LOG`: no port and no screen: read the frames of
  a log of `-l` (or a file with one hex frame on each line) and print the ranges as `-c` does.
- The screen needs escape codes and a key mode: a Linux terminal (also over ssh), or on Windows
  Windows Terminal or the PowerShell console of Windows 10 / 11. The size of the terminal is read
  each time the screen is drawn.
- To try it without a device, connect two serial ports (TX to RX both ways, GND) and run
  `modbus_traffic.rb` on the other port: FC03 / FC04 of slave 1 and 2, FC03 of the holding
  registers 100-113 of slave 1 (float, uint32, double, uint64: see below) and of 101-102 (the middle
  of two values), every 5th cycle FC06, FC16 and an exception, every 10th cycle a wrong CRC. On Linux a pair of virtual ports works too:
  `socat pty,raw,echo=0,link=/tmp/ptyA pty,raw,echo=0,link=/tmp/ptyB`.

~~~
$ ekit run modbus_traffic.rb /dev/ttyUSB1,9600,none,one 10 80     # 10 cycles, 80 ms between frames
~~~

### More than one monitor on a port

On a Raspberry Pi set up as a monitor ([tools/monitor](../README.md#a-raspberry-pi-as-a-modbus-rtu-monitor)) the
monitor that has the port open publishes its data in `/run/ekit`, and a second one shows them (`VIEW` in the
first line) in place of the error "busy". `--view`: never open the port, only show; `--service`: no screen, publish and
wait for the port; `-p DIR`: another directory. Without `/run/ekit` nothing of this is done.

### Values of more than 16 bits: the register definitions

A register has 16 bits; a device keeps a float or a uint32 in 2 registers and a double or a uint64
in 4. Which registers hold which values is written in a definition file (the register map of the
device: the user writes it from its manual), given with `-d FILE` (more than one: a later one wins
where they overlap). `-f LINE` gives one line on the command line (read after the files; on Windows
in double quotes: `-f "HR:0 FF"`).

~~~
# KIND[:SLAVE]:ADDRESS  FORMAT  [NAME, ...]  [swap | swap2]          (# to the end of a line: a comment)
[register]                       # optional: the lines of other [sections] are not read
HR:S1:100  F      temperature    # holding registers 100-101 of slave 1: float
HR:S1:102  F      offset   swap  # 102-103: float, the low word first
HR:S1:104  D      counter        # uint32
HR:S1:106  V      total    swap  # double, the registers in the reverse order (4 3 2 1)
HR:S1:110  Q      serial   swap2 # uint64, the registers of each 32 bit part swapped (2 1 4 3)
IR:256     WWWW   in1, in2, in3, in4   # no slave: every slave
~~~

| Item | |
| --- | --- |
| KIND | `IR` input registers (FC04), `HR` holding registers (FC03, FC06, FC16) |
| SLAVE | `S1`, `S2`, ...; none: the line is for every slave (a line with the slave can take its place) |
| ADDRESS | as in the frame: 0 is the first register (`HR:0`, not `40001`); decimal, or hex with `0x` |
| FORMAT | the letters of bin2format ([ekit conv](../README.md#data-conversion-conv-csv-bin-hex2bin)), one value after the other from ADDRESS: `W` / `S` 16 bit, `D` / `I` / `F` 32 bit (2 registers), `Q` / `J` / `V` 64 bit (4 registers), `AN` text and `HN` hex of N bytes, `bb` two bytes. The registers are big endian: use the upper case letters (lower case reads the bytes in reverse) |
| NAME | the names of the values, in order, separated by `,` (UTF-8 may be used); a value without a name shows its address only |
| swap | the registers of each value in the reverse order: the low word first (32 bit: 2 1; 64 bit: 4 3 2 1). Most devices that do not send the high word first do this |
| swap2 | the two registers of each 32 bit part swapped (64 bit: 2 1 4 3; 32 bit: the same as swap) |

A value is shown when a frame (a response, FC06 or FC16) has all its registers from its first one.
A read from the middle of a value, or one that ends inside it, shows those registers as hex, as do
the registers with no definition. The values are shown at the top right (one value on a row, the
format at the end; a value that changed in reverse video), under each frame at the bottom, under
each frame of `-l LOG`, and under each range of `-c` / `-r`. [modbus_regs.txt](modbus_regs.txt)
is the definition file of the frames of `modbus_traffic.rb` (slave 1 sends the values above):

~~~
$ ekit run modbus_monitor.rb /dev/ttyUSB0,9600,none,one,GAP=5 -d modbus_regs.txt -c 40
...
Holding Register
  S1 0 .. 7 (8): 0000 0100 0200 0300 0400 0500 0600 0700
  S1 100 .. 113 (14): 41B0 0000 0000 BFA0 0001 86A4 999A 9999 9999 3FB9 0304 0102 0708 0506
    100-101 temperature: 22 (F)
    102-103 offset: -1.25 (F swap)
    104-105 counter: 100004 (D)
    106-109 total: 0.1 (V swap)
    110-113 serial: 72623859790382856 (Q swap2)
  S1 101 .. 102 (2): 0000 0000
$ ekit run modbus_monitor.rb /dev/ttyUSB0,9600,none,one,GAP=5 -f 'HR:S1:100 FF t1, t2' -f 'HR:S1:104 D'
~~~

## eeprom.rb

Reads and writes an I2C serial EEPROM (24 series) from the Raspberry Pi. The first argument is the
part number (what follows a `-` is ignored: `AT24CM01-SSHM-T` is `AT24CM01`); the table `CHIPS` of
the script gives the size and the page of each chip.

| Chip | Size | Page | I2C address (`ADDR`: A2 A1 = 0 0) |
| --- | --- | --- | --- |
| AT24CM01 | 1 Mbit (131072 bytes) | 256 bytes | 0x50 (0x00000-0x0FFFF), 0x51 (0x10000-0x1FFFF) |

| Command | |
| --- | --- |
| `read [ADDRESS [LENGTH]]` | hex dump (256 bytes from 0 by default); lines that repeat the one before are shown as `*` |
| `save ADDRESS LENGTH FILE` | read into a binary file |
| `write ADDRESS HEX` | write hex data, then compare |
| `load ADDRESS FILE` | write a binary file, then compare |
| `verify ADDRESS FILE` | compare with a binary file |
| `fill ADDRESS LENGTH [BYTE]` | fill (FF by default: the blank value), then compare |
| `check [ADDRESS [LENGTH]]` | write test: save the data, write a pattern, compare, write the data back and compare (one page by default) |

ADDRESS and LENGTH are decimal or `0x` hex. The writes are page by page (never across a page) and
wait for the end of the programming by polling the ACK; pages that already have the data are not
written, to save the write cycles of the EEPROM. The bank (A16) is the lowest bit of the I2C
address, so an access across 0x10000 uses both addresses.

Wiring (AT24CM01, SOIC-8): VCC (8) 3.3 V, GND (4), SDA (5) J8 pin 3, SCL (6) J8 pin 5, WP (7) GND
(write enabled; high protects the whole memory), A1 (2) and A2 (3) give the I2C address
(GND or open: 0x50; 3.3 V: `1,0x56`). The pull up resistors of the Raspberry Pi (1.8 kOhm) are enough.

~~~
$ ekit run eeprom.rb AT24CM01 1 read 0xFFF8 16
0FFF8: FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF
$ ekit run eeprom.rb AT24CM01 1 check 0xFF80 0x100
check 0FF80-1007F (256 bytes)
write the pattern: 2 pages written, 0 pages already the same (max 2.7 ms a page)
compare: OK
write the data back: 2 pages written, 0 pages already the same (max 2.7 ms a page)
compare: OK (the data is as before)
$ ekit run eeprom.rb AT24CM01 1 save 0 0x20000 backup.bin
131072 bytes from 00000 saved to backup.bin
$ ekit run eeprom.rb AT24CM01 1 load 0 backup.bin
0 pages written, 512 pages already the same (max 0.0 ms a page)
verify OK: 131072 bytes from 00000
$ ekit run eeprom.rb AT24CM01 1,0x56 read
no answer at 0x56: check the wiring and ADDR (the pins A2 A1)
~~~

With WP high the chip still answers and takes the data, but does not program it (the page is
"written" in 0.3 ms instead of 2.7 ms); the compare after the write shows it and the exit status is 1:

~~~
$ ekit run eeprom.rb AT24CM01 1 write 0 A5C3
1 pages written, 0 pages already the same (max 0.3 ms a page)
verify NG at: 00000-00001 (WP high?)
~~~

## greenpak.rb

Changes the circuit of a GreenPAK (SLG46826) from the Raspberry Pi, with the
"NVM data" export of Go Configure Software Hub (a text file of 2048 bits) or its "EEPROM data" export.
The first argument is the part number of the chip (`SLG46826`; `SLG46826V` with the package letter
is the same). The script has a table of the chips and their commands: another chip, or a command
the chip does not have, stops before any I2C access. The table has (both tested on the chip):

| Chip | Commands | I2C address (default control code) | Note |
| --- | --- | --- | --- |
| SLG46826 | read, write, verify, eeprom-read, eeprom-write, eeprom-verify, reset, ram | 0x08-0x0B (1) | NVM: erase and write again |
| SLG46582 | read (the registers), ram | 0x00 (0: a blank chip) | OTP: never written by the script |

~~~
$ ekit run greenpak.rb SLG46826 1 read backup.txt         # save the NVM first
$ ekit run greenpak.rb SLG46826 1 write design.txt
page  0 (00): written
page  1 (10): written
...
page 12 (C0): written
12 pages written, verify OK
reset: the registers are loaded from the NVM
$ ekit run greenpak.rb SLG46826 1 verify design.txt
  (10 bytes of the service page differ (factory data, not compared))
verify OK (NVM pages 0-14)
$ ekit run greenpak.rb SLG46826 1 verify backup.txt         # the old circuit: each difference
  00: file 03 chip 00
  ...
  C6: file 01 chip 7F
verify NG (NVM pages 0-14): 88 bytes differ
$ ekit run greenpak.rb SLG46826 1 write design.txt         # nothing to do
0 pages written, verify OK
$ ekit run greenpak.rb SLG46826 1 eeprom-write data.txt
$ ekit run greenpak.rb SLG46826 1 eeprom-verify data.txt
verify OK (EEPROM)
~~~

`verify` compares the pages 0-14 (page 14: protection) and prints each difference with the value
in the file and in the chip; NG exits with the status 1. A plain diff of a saved file (`read FILE`)
and the export differs in the service page (page 15, factory data) and in the bits that change
while the chip runs: `verify` leaves them out and only tells how many there are.

`1` is the I2C bus; `1,2` uses the control code 2 (addresses 0x10-0x13) instead of the default 1
(0x08-0x0B). The steps follow the In-System Programming Guide of SLG46824/6:

- Only the pages 0-13 are written; page 14 (protection) and page 15 (service, factory data) are not.
  Pages that are already the same are skipped: the NVM has a limited number of erase/write cycles.
- Each page: erase (register 0xE3), write the 16 bytes, read back and compare. The bits that
  change while the chip runs (counters, matrix inputs) are not compared.
- After the write, a soft reset (register 0xC8) loads the new circuit. If the new data has
  another control code (byte 0xCA), the chip answers at the new address after the reset.
- Check the protection settings of the design before writing: a protection page can lock the chip.

`ram FILE` writes the circuit (0x00-0xBF) to the registers only: the chip runs it at once and the
NVM does not wear, so it is the way to try a design. A reset or a power cycle loads the NVM again.
The bytes 0xC0-0xFF (I2C address, reset, erase, lock) and the status bytes are not written.

## Sample designs

Small designs to check a GreenPAK and the Raspberry Pi: two for the SLG46826V (one wiring;
`greenpak.rb SLG46826 1 ram FILE` switches between them without writing the NVM) and one for the
[SLG46582V](#slg46582v_nvm-the-same-check-on-an-slg46582v) (OTP: loaded into the registers only).

| Design | Circuit | Check |
| --- | --- | --- |
| SLG46826V_nvm | one DFF: D = Pin.2, CLK = Pin.3, nRESET = Pin.4, nQ -> Pin.5 and Pin.6 (SPI data inverted) | `greenpak_nvm_check.rb` |
| SLG46826V_nvm2 | Pin.2 -> Pin.6 and Pin.4 -> Pin.5: the jumpers MOSI-MISO and GPIO24-GPIO23 | `gpio_loop.rb 24 23`, `spi_loopback.rb 0.0`, `ekit test` |

| File | What it is |
| --- | --- |
| [SLG46826V_nvm.gp6](SLG46826V_nvm.gp6), [SLG46826V_nvm2.gp6](SLG46826V_nvm2.gp6) | the projects of Go Configure Software Hub |
| [SLG46826V_nvm.txt](SLG46826V_nvm.txt), [SLG46826V_nvm2.txt](SLG46826V_nvm2.txt) | their "NVM data" exports, the input of `greenpak.rb` |
| [SLG46826V_nvm.pdf](SLG46826V_nvm.pdf), [SLG46826V_nvm2.pdf](SLG46826V_nvm2.pdf) | the circuits and the settings, printed from the projects |
| [greenpak_nvm_check.rb](greenpak_nvm_check.rb) | the check of SLG46826V_nvm from the Raspberry Pi |
| [greenpak_nvm_setup.svg](greenpak_nvm_setup.svg) | the wiring of this check environment (below) |

![GreenPAK check: Raspberry Pi 5 J8 and SLG46826V; MOSI to Pin.2, SCLK to Pin.3, MISO from Pin.6, GPIO24 to Pin.4, GPIO23 from Pin.5](greenpak_nvm_setup.svg)

| Raspberry Pi (J8) | SLG46826V | SLG46826V_nvm | SLG46826V_nvm2 |
| --- | --- | --- | --- |
| pin 1 (3.3V) | VDD | | |
| pin 3 (SDA), pin 5 (SCL) | SDA, SCL | I2C-1 (`greenpak.rb`) | I2C-1 |
| pin 9 (GND) | GND | | |
| pin 19 (MOSI) | Pin.2 | DFF D | -> Pin.6 |
| pin 23 (SCLK) | Pin.3 | DFF CLK | not used |
| pin 21 (MISO) | Pin.6 | DFF nQ | <- Pin.2 |
| pin 18 (GPIO24) | Pin.4 | DFF nRESET (active low) | -> Pin.5 |
| pin 16 (GPIO23) | Pin.5 | DFF nQ | <- Pin.4 |

GPIO23 is an output of the GreenPAK in both designs: only read it from the Pi.

### SLG46826V_nvm: SPI data inverted

The DFF takes MOSI at the rising edge of SCLK and the Pi reads MISO at the same edge, so MISO is
the inverted MOSI one bit late (`00FF55AA` gives `FF80552A`). While GPIO24 is 0, nQ stays 1.

~~~
$ ekit run greenpak.rb SLG46826 1 ram SLG46826V_nvm.txt           # registers only
loaded into the registers (0x00-0xBF; the NVM is not changed)
$ ekit run greenpak_nvm_check.rb                            # 0.0, GPIO24 (reset), GPIO23 (nQ)
reset   : tx 00FF55AA rx FFFFFFFF GPIO23=1 OK
100k mode0: OK (20 x 16 bytes)
100k mode1: OK (20 x 16 bytes)
...
10M  mode3: OK (20 x 16 bytes)
all OK
~~~

The check runs at 100k, 1M and 10M Hz in the SPI modes 0-3. GPIO23 is compared in the modes 0
and 3 only: in the modes 1 and 2 MOSI changes at the rising edge of SCLK, so the last bit the DFF
takes is not the last bit sent.

### SLG46826V_nvm2: the jumpers

The GreenPAK connects MOSI to MISO and GPIO24 to GPIO23, so the loop back scripts and the
self test run as with the jumpers; GPIO24 drives and GPIO23 reads.

~~~
$ ekit run greenpak.rb SLG46826 1 ram SLG46826V_nvm2.txt
loaded into the registers (0x00-0xBF; the NVM is not changed)
$ ekit run gpio_loop.rb 24 23 4
 1: GPIO24=1 -> GPIO23=1, rising edge in 0.068 ms OK
 2: GPIO24=0 -> GPIO23=0, falling edge in 0.021 ms OK
 3: GPIO24=1 -> GPIO23=1, rising edge in 0.132 ms OK
 4: GPIO24=0 -> GPIO23=0, falling edge in 0.028 ms OK
all OK
$ ekit run spi_loopback.rb 0.0
...
all OK
$ EKIT_TEST_GPIO=24,23 EKIT_TEST_I2C=1,0x08,0x04 EKIT_TEST_SPI=0.0,loop ekit test
...
summary: 213 OK, 0 NG, 1 SKIP
~~~

`ram` is lost at a reset or a power cycle: the chip loads its NVM again. To keep a design, write it
to the NVM (`greenpak.rb SLG46826 1 write SLG46826V_nvm2.txt`; save the old NVM first with `read`).

### SLG46582V_nvm: the same check on an SLG46582V

The SLG46582V (GreenPAK with two LDOs) has an OTP: its circuit can be written once only, so the
script loads the design into the registers (`ram`) and never writes the OTP. The design is the
DFF of SLG46826V_nvm on other pins; `greenpak_nvm_check.rb` checks it with the same wiring of the Pi.

| File | What it is |
| --- | --- |
| [SLG46582V_nvm.gp5](SLG46582V_nvm.gp5) | the project of GreenPAK Designer |
| [SLG46582V_nvm.txt](SLG46582V_nvm.txt) | its "NVM data" export, the input of `greenpak.rb SLG46582 ... ram` |
| [SLG46582V_nvm.pdf](SLG46582V_nvm.pdf) | the circuit and the settings, printed from the project |

| Raspberry Pi (J8) | SLG46582V | SLG46582V_nvm |
| --- | --- | --- |
| pin 1 (3.3V), pin 9 (GND) | VDD (Pin.7), GND (Pin.20) | |
| pin 3 (SDA), pin 5 (SCL) | SDA (Pin.9), SCL (Pin.8) | I2C-1, address 0x00 |
| pin 19 (MOSI) | Pin.1 | DFF D |
| pin 23 (SCLK) | Pin.2 | DFF CLK |
| pin 18 (GPIO24) | Pin.3 | DFF nRESET (active low) |
| pin 21 (MISO) | Pin.4 | DFF nQ |
| pin 16 (GPIO23) | Pin.5 | DFF nQ |

~~~
$ ekit run greenpak.rb SLG46582 1 read                     # the registers (address 0x00)
$ ekit run greenpak.rb SLG46582 1 ram SLG46582V_nvm.txt
loaded into the registers (00-67, 80-BF; the NVM is not changed)
$ ekit run greenpak_nvm_check.rb
reset   : tx 00FF55AA rx FFFFFFFF GPIO23=1 OK
100k mode0: OK (20 x 16 bytes)
...
10M  mode3: OK (20 x 16 bytes)
all OK
~~~

- A blank SLG46582V answers at the I2C address 0x00 (control code 0), the general call address:
  keep it alone on the bus. The control code of the design (byte 0xE9) is not written, so the
  address stays 0x00.
- `ram` writes the connection matrix (0x00-0x67) and the macrocell configuration (0x80-0xBF) only.
  The LDO, ACMP, counter and RTC settings are not written: the LDOs stay off.
- A power cycle loads the OTP again (blank: no circuit): load the design after each power on.
