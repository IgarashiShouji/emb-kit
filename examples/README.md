# Examples

mruby scripts for `ekit run`. Copy one and change it for your board.
Each script prints its usage when it is run without arguments.

| Script | What it does | Run |
| --- | --- | --- |
| [i2c_regs.rb](i2c_regs.rb) | dump, read and write the registers of an I2C device; `-i`: type the commands in | `ekit run i2c_regs.rb 1,0x08` |
| [spi_loopback.rb](spi_loopback.rb) | SPI loop back check (MOSI and MISO wired): random data at 100k/1M/10M Hz in the modes 0-3 | `ekit run spi_loopback.rb 0.0` |
| [gpio_loop.rb](gpio_loop.rb) | drive one GPIO and check the level and the edge of another GPIO wired to it | `ekit run gpio_loop.rb 23 24` |
| [greenpak_nvm.rb](greenpak_nvm.rb) | GreenPAK SLG46826/SLG46824: read, write and verify the NVM (configuration) and the EEPROM, from a Go Configure export | `ekit run greenpak_nvm.rb 1 write design.txt` |
| [greenpak_nvm_check.rb](greenpak_nvm_check.rb) | check a GreenPAK programmed with the sample design [greenpak_nvm.gp6](greenpak_nvm.gp6) (SPI data inverted by a DFF) | `ekit run greenpak_nvm_check.rb` |

They use the [Gpio, I2c, Spi](../README.md#gpio-i2c-spi) classes, so they run on Linux
(Raspberry Pi) only.
The outputs below are from the [test environment](../doc/test-setup.svg): a Raspberry Pi 5 with an
SLG46826V on I2C-1 and the jumpers GPIO23-GPIO24 and MOSI-MISO.
The sample design of the GreenPAK uses another wiring: see
[its check environment](#sample-design-greenpak_nvmgp6-and-greenpak_nvm_checkrb).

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

## greenpak_nvm.rb

Changes the circuit of a GreenPAK (SLG46826, SLG46824) from the Raspberry Pi, with the
"NVM data" export of Go Configure Software Hub (a text file of 2048 bits) or its "EEPROM data" export.

~~~
$ ekit run greenpak_nvm.rb 1 read backup.txt         # save the NVM first
$ ekit run greenpak_nvm.rb 1 write design.txt
page  0 (00): written
page  1 (10): written
...
page 12 (C0): written
12 pages written, verify OK
reset: the registers are loaded from the NVM
$ ekit run greenpak_nvm.rb 1 verify design.txt
  (10 bytes of the service page differ (factory data, not compared))
verify OK (NVM pages 0-14)
$ ekit run greenpak_nvm.rb 1 verify backup.txt         # the old circuit: each difference
  00: file 03 chip 00
  ...
  C6: file 01 chip 7F
verify NG (NVM pages 0-14): 88 bytes differ
$ ekit run greenpak_nvm.rb 1 write design.txt         # nothing to do
0 pages written, verify OK
$ ekit run greenpak_nvm.rb 1 eeprom-write data.txt
$ ekit run greenpak_nvm.rb 1 eeprom-verify data.txt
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

## Sample design: greenpak_nvm.gp6 and greenpak_nvm_check.rb

A small SLG46826V design to check a GreenPAK after a write: one DFF inverts the SPI data.

| File | What it is |
| --- | --- |
| [greenpak_nvm.gp6](greenpak_nvm.gp6) | the project of Go Configure Software Hub |
| [greenpak_nvm.txt](greenpak_nvm.txt) | its "NVM data" export, the input of `greenpak_nvm.rb` |
| [greenpak_nvm.pdf](greenpak_nvm.pdf) | the circuit and the settings, printed from the project |
| [greenpak_nvm_check.rb](greenpak_nvm_check.rb) | the check from the Raspberry Pi |
| [greenpak_nvm_setup.svg](greenpak_nvm_setup.svg) | the wiring of this check environment (below) |

![GreenPAK check: Raspberry Pi 5 J8 and SLG46826V; MOSI to Pin.2, SCLK to Pin.3, MISO from Pin.6, GPIO24 to Pin.4, GPIO23 from Pin.5](greenpak_nvm_setup.svg)

| Raspberry Pi (J8) | SLG46826V | |
| --- | --- | --- |
| pin 1 (3.3V) | VDD | |
| pin 3 (SDA), pin 5 (SCL) | SDA, SCL | I2C-1 (`greenpak_nvm.rb`) |
| pin 9 (GND) | GND | |
| pin 19 (MOSI) | Pin.2 | DFF D |
| pin 23 (SCLK) | Pin.3 | DFF CLK |
| pin 21 (MISO) | Pin.6 | DFF nQ |
| pin 18 (GPIO24) | Pin.4 | DFF nRESET (active low) |
| pin 16 (GPIO23) | Pin.5 | DFF nQ |

The DFF takes MOSI at the rising edge of SCLK and the Pi reads MISO at the same edge, so MISO is
the inverted MOSI one bit late (`00FF55AA` gives `FF80552A`). While GPIO24 is 0, nQ stays 1.
GPIO23 is an output of the GreenPAK: the script only reads it.

~~~
$ ekit run greenpak_nvm.rb 1 read backup.txt                # save the NVM first
$ ekit run greenpak_nvm.rb 1 write greenpak_nvm.txt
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
takes is not the last bit sent. This wiring replaces the jumpers GPIO23-GPIO24 and MOSI-MISO of
`gpio_loop.rb` and `spi_loopback.rb`: do not drive GPIO23 while the GreenPAK drives Pin.5.
