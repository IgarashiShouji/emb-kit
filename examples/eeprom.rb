# I2C EEPROM: read, write and check a serial EEPROM (24 series) from the Raspberry Pi
#
#   ekit run eeprom.rb CHIP BUS[,ADDR] read [ADDRESS [LENGTH]]      hex dump (default 256 bytes from 0)
#   ekit run eeprom.rb CHIP BUS[,ADDR] save ADDRESS LENGTH FILE     read into a binary file
#   ekit run eeprom.rb CHIP BUS[,ADDR] write ADDRESS HEX            write hex data
#   ekit run eeprom.rb CHIP BUS[,ADDR] load ADDRESS FILE            write a binary file
#   ekit run eeprom.rb CHIP BUS[,ADDR] verify ADDRESS FILE          compare with a binary file
#   ekit run eeprom.rb CHIP BUS[,ADDR] fill ADDRESS LENGTH [BYTE]   fill (default FF: the blank value)
#   ekit run eeprom.rb CHIP BUS[,ADDR] check [ADDRESS [LENGTH]]     write test: save the data, write a
#                                                                   pattern, compare, write the data back
#
# CHIP: the part number; what follows a '-' is ignored (AT24CM01-SSHM-T is AT24CM01).
#   Supported (tested on the chip): AT24CM01. The table CHIPS below gives the size and the page.
# BUS: the I2C bus (1: /dev/i2c-1). ADDR: the I2C address of the chip with its pins A2 A1
#   (default 0x50: A2 = A1 = 0; 0x56: A2 = A1 = 1).
# ADDRESS, LENGTH: decimal or 0x hex. The default LENGTH of check is one page.
#
# AT24CM01 (1 Mbit, 131072 bytes): the device address is 1 0 1 0 A2 A1 A16, so the chip answers at
# ADDR (0x00000-0x0FFFF) and ADDR + 1 (0x10000-0x1FFFF); the memory address is 2 bytes (A15-A0).
# The write is done page by page (256 bytes, never across a page), then the chip programs the page
# (up to 5 ms) and does not answer until it is done: the script polls the ACK. Pages that are
# already the same are not written (the EEPROM has a limited number of write cycles).
# WP (pin 7) high protects the whole memory: the chip still answers, but the data does not change
# (verify shows it). WP low or open: write enabled.
#
# Not in the table yet: M24M01E (ST, 1 Mbit, the same addressing; to be added when tested).

CHIPS = {
  'AT24CM01' => { :size => 0x20000, :page => 256, :addr => 0x50, :bank => 0x10000 },
}
READ_CHUNK = 4096                   # bytes in one I2C read
WRITE_TIMEOUT_MS = 50               # ACK polling after a page write

def chip_name(arg)
  (arg || '').upcase.split('-')[0]
end

def num(s, name)
  raise "#{name} is missing" if nil == s
  raise "#{name}: not a number: #{s}" unless s =~ /\A(0[xX][0-9A-Fa-f]+|[0-9]+)\z/
  s.to_i(0)
end

def now_ms
  Time.now.to_f * 1000.0
end

class Eeprom
  attr_reader :size, :page

  def initialize(dev, spec)
    @dev  = dev
    @addr = spec[:addr]
    @size = spec[:size]
    @page = spec[:page]
    @bank = spec[:bank]
  end

  def check_range(address, length)
    raise sprintf('range %05X + %d is outside the chip (%d bytes)', address, length, @size) if address < 0 || length < 0 || @size < address + length
  end

  # the I2C address and the 2 byte memory address of a byte
  def select(address)
    @dev.address = @addr + address / @bank
    sprintf('%04X', address % @bank)
  end

  # read: hex text, never across a bank (one I2C address)
  def read(address, length)
    check_range(address, length)
    out = ''
    while 0 < length
      n = [length, READ_CHUNK, @bank - address % @bank].min
      out += @dev.transfer(select(address), n).dump
      address += n
      length  -= n
    end
    out
  end

  # write hex text page by page; returns [pages written, pages the same, max ms of a page]
  def write(address, hex)
    length = hex.length / 2
    check_range(address, length)
    written = 0
    same    = 0
    max_ms  = 0.0
    pos = 0
    while pos < length
      n    = [length - pos, @page - (address + pos) % @page].min
      data = hex[pos * 2, n * 2]
      if read(address + pos, n) == data.upcase
        same += 1
      else
        @dev.write(select(address + pos) + data)
        t = now_ms
        loop do
          break if @dev.ack?
          raise sprintf('%05X: no answer %d ms after the write', address + pos, WRITE_TIMEOUT_MS) if WRITE_TIMEOUT_MS < now_ms - t
        end
        max_ms = [max_ms, now_ms - t].max
        written += 1
      end
      pos += n
    end
    [written, same, max_ms]
  end
end

# hex dump, 16 bytes a line; the lines that repeat the one before are shown as *
def dump(address, hex)
  last = nil
  star = false
  (0...hex.length / 32 + (0 == hex.length % 32 ? 0 : 1)).each do |i|
    line = hex[i * 32, 32]
    if line == last
      print "*\n" unless star
      star = true
      next
    end
    star = false
    last = line
    printf("%05X: %s\n", address + i * 16, line.scan(/../).join(' '))
  end
end

# the addresses (from address) where a differs from b, as ranges of text
def differences(address, a, b)
  bad = []
  (0...a.length / 2).each { |i| bad.push(address + i) if a[i * 2, 2] != b[i * 2, 2] }
  ranges = []
  bad.each do |x|
    if !ranges.empty? && ranges[-1][1] + 1 == x then ranges[-1][1] = x
    else ranges.push([x, x])
    end
  end
  ranges.map { |r| r[0] == r[1] ? sprintf('%05X', r[0]) : sprintf('%05X-%05X', r[0], r[1]) }
end

def report_write(result)
  printf("%d pages written, %d pages already the same (max %.1f ms a page)\n", result[0], result[1], result[2])
end

def usage
  print "usage: ekit run eeprom.rb CHIP BUS[,ADDR] COMMAND [ARGS]\n"
  print "  commands: read [ADDRESS [LENGTH]], save ADDRESS LENGTH FILE, write ADDRESS HEX,\n"
  print "            load ADDRESS FILE, verify ADDRESS FILE, fill ADDRESS LENGTH [BYTE], check [ADDRESS [LENGTH]]\n"
  print "  chips: #{CHIPS.keys.join(', ')}\n"
end

args = Core.args
chip = chip_name(args[0])
cmd  = args[2]
if nil == cmd
  usage
  exit(1)
end
unless CHIPS.key?(chip)
  print "unsupported chip: #{args[0]} (supported: #{CHIPS.keys.join(', ')})\n"
  exit(1)
end
unless %w(read save write load verify fill check).include?(cmd)
  print "unknown command: #{cmd}\n"
  usage
  exit(1)
end

ok = true
begin
  bus, addr = args[1].split(',')
  spec = CHIPS[chip].dup
  spec[:addr] = num(addr, 'ADDR') if addr
  I2c.open(sprintf('%s,0x%02X', bus, spec[:addr])) do |dev|
    eep = Eeprom.new(dev, spec)
    raise sprintf('no answer at 0x%02X: check the wiring and ADDR (the pins A2 A1)', spec[:addr]) unless dev.ack?
    case cmd
    when 'read'
      address = args[3] ? num(args[3], 'ADDRESS') : 0
      length  = args[4] ? num(args[4], 'LENGTH') : 256
      dump(address, eep.read(address, length))
    when 'save'
      address = num(args[3], 'ADDRESS')
      length  = num(args[4], 'LENGTH')
      raise 'FILE is missing' if nil == args[5]
      BinEdit.new(eep.read(address, length)).save(args[5])
      printf("%d bytes from %05X saved to %s\n", length, address, args[5])
    when 'write'
      address = num(args[3], 'ADDRESS')
      hex = (args[4] || '').gsub(' ', '')
      raise "HEX: not hex data: #{args[4]}" unless hex =~ /\A([0-9A-Fa-f]{2})+\z/
      report_write(eep.write(address, hex))
      diff = differences(address, eep.read(address, hex.length / 2), hex.upcase)
      raise "verify NG at: #{diff.join(' ')} (WP high?)" unless diff.empty?
      print "verify OK\n"
    when 'load', 'verify'
      address = num(args[3], 'ADDRESS')
      raise 'FILE is missing' if nil == args[4]
      raise "no file: #{args[4]}" unless Core.exists(args[4])
      hex = BinEdit.new('file:' + args[4]).dump
      report_write(eep.write(address, hex)) if 'load' == cmd
      diff = differences(address, eep.read(address, hex.length / 2), hex)
      raise "verify NG at: #{diff.join(' ')}" unless diff.empty?
      printf("verify OK: %d bytes from %05X\n", hex.length / 2, address)
    when 'fill'
      address = num(args[3], 'ADDRESS')
      length  = num(args[4], 'LENGTH')
      byte    = args[5] ? num(args[5], 'BYTE') : 0xFF
      hex = sprintf('%02X', byte) * length
      report_write(eep.write(address, hex))
      diff = differences(address, eep.read(address, length), hex)
      raise "verify NG at: #{diff.join(' ')} (WP high?)" unless diff.empty?
      print "verify OK\n"
    when 'check'
      address = args[3] ? num(args[3], 'ADDRESS') : 0
      length  = args[4] ? num(args[4], 'LENGTH') : eep.page
      saved   = eep.read(address, length)
      # a pattern that differs on each byte and each page, and from the data
      pattern = (0...length).map { |i| a = address + i; sprintf('%02X', ((a ^ (a >> 8) ^ (a >> 16)) & 0xFF) ^ 0x5A) }.join
      pattern = (0...length).map { |i| sprintf('%02X', 0xFF ^ pattern[i * 2, 2].to_i(16)) }.join if pattern == saved
      printf("check %05X-%05X (%d bytes)\n", address, address + length - 1, length)
      print 'write the pattern: '
      report_write(eep.write(address, pattern))
      diff = differences(address, eep.read(address, length), pattern)
      if diff.empty? then print "compare: OK\n"
      else print "compare: NG at #{diff.join(' ')} (WP high?)\n"; ok = false
      end
      print 'write the data back: '
      report_write(eep.write(address, saved))
      diff = differences(address, eep.read(address, length), saved)
      if diff.empty? then print "compare: OK (the data is as before)\n"
      else print "compare: NG at #{diff.join(' ')}\n"; ok = false
      end
    end
  end
rescue => e
  print e.message, "\n"
  ok = false
end
exit(1) unless ok
