# GreenPAK: read and write the NVM (configuration), the EEPROM and the registers over I2C
#
#   ekit run greenpak.rb CHIP BUS[,CODE] read [FILE]          dump the NVM (SLG46582: the registers) (and save it)
#   ekit run greenpak.rb CHIP BUS[,CODE] write FILE           program the NVM from FILE, verify, reset
#   ekit run greenpak.rb CHIP BUS[,CODE] verify FILE          compare the NVM with FILE (pages 0-14)
#   ekit run greenpak.rb CHIP BUS[,CODE] eeprom-read [FILE]   dump the EEPROM
#   ekit run greenpak.rb CHIP BUS[,CODE] eeprom-write FILE    program the EEPROM from FILE
#   ekit run greenpak.rb CHIP BUS[,CODE] eeprom-verify FILE   compare the EEPROM with FILE
#   ekit run greenpak.rb CHIP BUS[,CODE] reset                soft reset: load the registers from the NVM
#   ekit run greenpak.rb CHIP BUS[,CODE] ram FILE             load the circuit into the registers only (no NVM)
#
# CHIP: the part number; the package letter may follow (SLG46826 or SLG46826V).
#   Supported (tested on the chip): SLG46826 and SLG46582. The table CHIPS below gives the commands
#   of each chip; another chip or a command it does not have stops before any I2C access.
#   SLG46826: all the commands (NVM, EEPROM, registers).
#   SLG46582: read (the registers) and ram only. Its NVM is OTP (one time): this script never writes it.
# BUS: the I2C bus (1: /dev/i2c-1). CODE: the I2C control code (default: SLG46826 1, addresses
#   0x08-0x0B; SLG46582 0, address 0x00: the control code of a blank chip).
# FILE: the "NVM data" export of Go Configure Software Hub (index / value per bit, 2048 lines),
#       its "EEPROM data" export, or hex text (16 bytes a line, as "read FILE" saves it).
#
# SLG46826: the steps follow the In-System Programming Guide of SLG46824/6 (Renesas):
# - The NVM is written page by page (16 bytes): erase the page (register 0xE3 = 0x80 + page),
#   wait 20 ms, write the page to the NVM block, wait 20 ms, read it back.
# - Only the pages 0-13 (0x00-0xDF) are written: page 14 is the protection page, page 15 the
#   service page (factory data, read only). Pages that are already the same are skipped.
# - The erase gets a non compliant ACK (errata): its I2C error is ignored.
# - The bits that change while the chip runs (counters, matrix inputs, ...) are not compared,
#   nor the service page. verify shows each other difference (file and chip) and exits with 1.
# - The new NVM is used after a reset (register 0xC8 bit 1) or a power cycle. Byte 0xCA has the
#   control code: if the new data changes it, the chip answers at the new address after the reset.
#
# ram writes the circuit (0x00-0xBF) to the registers: the chip runs it at once, the NVM does not
# wear, and a reset or a power cycle loads the NVM again. 0xC0-0xFF (I2C address, reset, erase,
# lock) and the status bytes 0x74-0x79, 0x7B-0x7F are not written.
#
# The NVM has a limited number of erase/write cycles (see the datasheet).
# Do not program a protection page you do not mean: it can lock the chip.
#
# SLG46582: one I2C address (registers 0x00-0xFF, Datasheet SLG46580/82/83 21.4). ram writes the
# connection matrix (0x00-0x67) and the macrocell configuration (0x80-0xBF) only; the LDO, ACMP,
# counter and RTC settings, the reset (0xCF), the control code and the protection (0xE4-) are not
# written, so the LDOs stay as they are. A blank chip answers at 0x00, the I2C general call address:
# keep it alone on the bus. The writes start at 16 byte boundaries, never with 0x04 or 0x06 (the
# general call reset / latch commands).

# SLG46826
BLOCK_REG    = 0                    # I2C block address (A10..A8): registers
BLOCK_NVM    = 2                    # NVM configuration
BLOCK_EEPROM = 3                    # emulated EEPROM
REG_ERASE    = 0xE3                 # ERSR: b7 erase, b4 0: NVM / 1: EEPROM, b3-0 page
REG_RESET    = 0xC8                 # bit 1: soft reset (POR sequence)
RAM_RANGES   = [(0x00..0x73), (0x7A..0x7A), (0x80..0xBF)]  # ram: circuit bytes written to the registers
STATUS_BYTES = (0x74..0x7F).to_a - [0x7A]                  # status (read only) in 0x00-0xBF
NVM_PAGES    = 14                   # pages 0-13 are written
VERIFY_PAGES = 15                   # pages 0-14 are compared (14: protection, 15: service)

# bits not compared (Table 4 of the programming guide): byte => mask of the ignored bits
IGNORE = { 0x68 => 0x01, 0x69 => 0x01, 0x6A => 0x03, 0x6B => 0x03, 0x73 => 0x80,
           0x74 => 0xFF, 0x75 => 0xFF, 0x76 => 0xFF, 0x77 => 0xFF, 0x78 => 0xFF, 0x79 => 0xFF,
           0x7B => 0xFF, 0x7C => 0xFF, 0x7D => 0xFF, 0x7E => 0xFF, 0x7F => 0xFF,
           0x83 => 0x01, 0x8D => 0x40, 0x9D => 0x80, 0xC0 => 0x80, 0xC9 => 0xFF,
           0xCC => 0xFF, 0xCD => 0xFF, 0xCE => 0xFF, 0xCF => 0xFF, 0xE3 => 0xFF, 0xE5 => 0xFF }

# SLG46826V, slg46826 -> SLG46826 (the package letter is dropped)
def chip_name(arg)
  name = arg.to_s.upcase
  name = name[0...-1] if !CHIPS.key?(name) && CHIPS.key?(name[0...-1])
  name
end

def wait_ms(ms)
  t = Time.now.to_f + ms / 1000.0
  while Time.now.to_f < t; end
end

def hex(bytes)
  bytes.map { |b| sprintf('%02X', b) }.join
end

# FILE -> 256 bytes
def load(file)
  text  = File.open(file, 'r') { |f| f.read }
  lines = text.split("\n").map { |l| l.strip }
  if lines[0] =~ /^index\s+value/
    bits = Array.new(2048, 0)
    lines[1..-1].each do |l|
      w = l.split
      bits[w[0].to_i] = w[1].to_i if 2 <= w.size
    end
    (0...256).map { |i| (0...8).inject(0) { |v, k| v | (bits[i * 8 + k] << k) } }
  else
    words = lines.reject { |l| l =~ /[g-zG-Z]/ }.join(' ').split
    raise "#{file}: #{words.size} bytes (256 expected)" if 256 != words.size
    words.map { |w| w.to_i(16) }
  end
end

def save(file, bytes)
  File.open(file, 'w') do |f|
    (0...16).each { |r| f.write(bytes[r * 16, 16].map { |b| sprintf('%02X', b) }.join(' ') + "\n") }
  end
  print "saved: #{file}\n"
end

def dump(bytes)
  print '    ', (0...16).map { |i| sprintf('%02X', i) }.join(' '), "\n"
  (0...16).each { |r| printf("%02X: %s\n", r * 16, bytes[r * 16, 16].map { |b| sprintf('%02X', b) }.join(' ')) }
end

# SLG46826 (I2C: one address for each block, 8 bit word address)
class SLG46826
  def initialize(dev, code)
    @dev  = dev
    @code = code
  end

  def addr(block)
    (@code << 3) | block
  end

  def read(block)
    @dev.address = addr(block)
    (0...16).map { |p| @dev.transfer(sprintf('%02X', p * 16), 16).dump.scan(/../).map { |s| s.to_i(16) } }.flatten
  end

  def erase(page, eeprom)
    @dev.address = addr(BLOCK_REG)
    begin
      @dev.write(sprintf('%02X%02X', REG_ERASE, 0x80 | (eeprom ? 0x10 : 0) | page))
    rescue => e
      # the non compliant ACK of the erase (errata): the erase runs
    end
    wait_ms(20)
  end

  def write_page(block, page, bytes)
    @dev.address = addr(block)
    @dev.write(sprintf('%02X', page * 16) + hex(bytes))
    wait_ms(20)
  end

  def reset
    @dev.address = addr(BLOCK_REG)
    value = @dev.transfer(sprintf('%02X', REG_RESET), 1).dump.to_i(16) | 0x02
    begin
      @dev.write(sprintf('%02X%02X', REG_RESET, value))
    rescue => e
      # the chip may not acknowledge while it resets
    end
    wait_ms(50)
  end

  # load the circuit into the registers (no NVM); returns the addresses that differ after it
  def ram(data)
    @dev.address = addr(BLOCK_REG)
    ram_ranges.each do |r|
      a = r.first
      while a <= r.last
        n = [16 - (a % 16), r.last - a + 1].min
        @dev.write(sprintf('%02X', a) + hex(data[a, n]))
        a += n
      end
    end
    regs = read(BLOCK_REG)
    ram_ranges.map { |r| r.to_a }.flatten.select { |i| !STATUS_BYTES.include?(i) && regs[i] != data[i] }
  end

  def ram_ranges
    RAM_RANGES
  end

  # program the pages; returns the number of pages written
  def program(block, data, pages, mask)
    current = read(block)
    written = 0
    (0...pages).each do |page|
      range = (page * 16)...(page * 16 + 16)
      next if range.all? { |i| current[i] == data[i] }
      erase(page, BLOCK_EEPROM == block)
      write_page(block, page, data[range])
      now = read_page(block, page)
      bad = range.select { |i| (now[i - page * 16] ^ data[i]) & ~(mask[i] || 0) & 0xFF != 0 }
      raise sprintf('page %d (%02X): verify NG at %s', page, page * 16, bad.map { |i| sprintf('%02X', i) }.join(' ')) unless bad.empty?
      printf("page %2d (%02X): written\n", page, page * 16)
      written += 1
    end
    written
  end

  def read_page(block, page)
    @dev.address = addr(block)
    @dev.transfer(sprintf('%02X', page * 16), 16).dump.scan(/../).map { |s| s.to_i(16) }
  end
end

# SLG46582 (OTP: only the registers are read and written)
SLG46582_RAM_RANGES = [(0x00..0x67), (0x80..0xBF)]   # connection matrix, macrocell configuration

class SLG46582 < SLG46826
  def ram_ranges
    SLG46582_RAM_RANGES
  end
end

def differences(a, b, pages, mask)
  (0...(pages * 16)).select { |i| (a[i] ^ b[i]) & ~(mask[i] || 0) & 0xFF != 0 }
end

# compare the chip with the file: print the differences, return true if none
def verify(chip, file, pages, mask, name)
  diff = differences(chip, file, pages, mask)
  diff.each { |i| printf("  %02X: file %02X chip %02X\n", i, file[i], chip[i]) }
  ignored = (0...(pages * 16)).count { |i| chip[i] != file[i] } - diff.size
  rest    = ((pages * 16)...256).count { |i| chip[i] != file[i] }
  notes = []
  notes.push("#{ignored} bytes differ only in the bits that change while running") if 0 < ignored
  notes.push("#{rest} bytes of the service page differ (factory data, not compared)") if 0 < rest
  notes.each { |n| print "  (#{n})\n" }
  if diff.empty?
    printf("verify OK (%s)\n", name)
  else
    printf("verify NG (%s): %d bytes differ\n", name, diff.size)
  end
  diff.empty?
end

# the chips: part number => the I2C class, the default control code, the block read and the commands
CHIPS = {
  'SLG46826' => { :class => SLG46826, :code => 1, :read => BLOCK_NVM,
                  :commands => %w(read write verify eeprom-read eeprom-write eeprom-verify reset ram) },
  'SLG46582' => { :class => SLG46582, :code => 0, :read => BLOCK_REG,
                  :commands => %w(read ram) },
}
COMMANDS_WITH_FILE = %w(write verify eeprom-write eeprom-verify ram)

def usage
  print "usage: ekit run greenpak.rb CHIP BUS[,CODE] COMMAND [FILE]\n"
  CHIPS.each { |name, c| print "  #{name}: #{c[:commands].join(' ')}\n" }
end

args = Core.args
chip = chip_name(args[0])
spec = args[1]
cmd  = args[2]
file = args[3]
if nil == cmd
  usage
  exit(1)
elsif !CHIPS.key?(chip)
  print "unsupported chip: #{args[0]} (supported: #{CHIPS.keys.join(', ')})\n"
  exit(1)
elsif !CHIPS[chip][:commands].include?(cmd)
  print "#{chip} has no command #{cmd} (commands: #{CHIPS[chip][:commands].join(' ')})\n"
  exit(1)
elsif COMMANDS_WITH_FILE.include?(cmd) && nil == file
  print "#{cmd}: FILE is missing\n"
  exit(1)
else
  bus, code = spec.split(',')
  code = code ? code.to_i(0) : CHIPS[chip][:code]
  ok = true
  begin
    I2c.open(sprintf('%s,0x%02X', bus, code << 3)) do |dev|
      gp = CHIPS[chip][:class].new(dev, code)
      case cmd
      when 'read'
        data = gp.read(CHIPS[chip][:read])
        dump(data)
        save(file, data) if file
      when 'eeprom-read'
        data = gp.read(BLOCK_EEPROM)
        dump(data)
        save(file, data) if file
      when 'verify'
        ok = verify(gp.read(BLOCK_NVM), load(file), VERIFY_PAGES, IGNORE, 'NVM pages 0-14')
      when 'eeprom-verify'
        ok = verify(gp.read(BLOCK_EEPROM), load(file), 16, {}, 'EEPROM')
      when 'write'
        data    = load(file)
        current = gp.read(BLOCK_NVM)
        if (0xE0...0xF0).any? { |i| data[i] != current[i] }
          print "note: the protection page (page 14) of the file differs from the chip; it is not written\n"
        end
        if (data[0xCA] & 0x0F) != (current[0xCA] & 0x0F)
          printf("note: byte CA (control code) changes %02X -> %02X: the I2C address changes after the reset\n", current[0xCA], data[0xCA])
        end
        n = gp.program(BLOCK_NVM, data, NVM_PAGES, IGNORE)
        diff = differences(gp.read(BLOCK_NVM), data, NVM_PAGES, IGNORE)
        raise "verify NG at: #{diff.map { |i| sprintf('%02X', i) }.join(' ')}" unless diff.empty?
        print "#{n} pages written, verify OK\n"
        gp.reset if 0 < n
        print "reset: the registers are loaded from the NVM\n" if 0 < n
      when 'eeprom-write'
        n = gp.program(BLOCK_EEPROM, load(file), 16, {})
        print "#{n} pages written, verify OK\n"
      when 'ram'
        diff = gp.ram(load(file))
        raise "ram: the registers differ at: #{diff.map { |i| sprintf('%02X', i) }.join(' ')}" unless diff.empty?
        print "loaded into the registers (#{gp.ram_ranges.map { |r| sprintf('%02X-%02X', r.first, r.last) }.join(', ')}; the NVM is not changed)\n"
      when 'reset'
        gp.reset
        print "reset\n"
      end
    end
  rescue => e
    print e.message, "\n"
    ok = false
  end
  exit(1) unless ok
end
