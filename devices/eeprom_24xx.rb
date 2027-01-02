# I2C serial EEPROM of the 24 series (#13): read, write page by page, wait for the end of the write
#
#   ekit run ekit:devices/eeprom_24xx.rb,my.rb
#
#   Eeprom24xx.open(1, 'AT24CM01') do |eep|       # the bus, the chip; a third argument: the I2C address
#     eep.ack?
#     eep.read(0x1FF0, 32)                        # hex text
#     eep.write(0x1FF0, '0123ABCD')               # hex text or BinEdit; returns the number of pages written
#   end
#
# The chip: a name of CHIPS (what follows a '-' is ignored), or its data as a Hash, for a type that is
# not in the table: { :size => bytes, :page => bytes, :word => 1 or 2 (bytes of the memory address) }.
# The writes of this file are the same as those of examples/eeprom.rb, which was tried on the AT24CM01. A chip with more bytes than its memory address
# can count has them at the next I2C addresses (AT24CM01: 0x50 and 0x51).
#
# write: pages that are the same already are not written (limited number of write cycles). It does not
# compare: with WP (write protect) active the chip answers, but keeps its data, so read it again.

class Eeprom24xx
  CHIPS = {
    'AT24CM01' => { :size => 0x20000, :page => 256, :word => 2 },
  }
  ADDRESS  = 0x50
  CHUNK    = 4096                       # bytes in one I2C read
  WRITE_MS = 50                         # the chip must answer again after a page (data sheets: 5 ms, old types 10 ms)

  attr_reader :size, :page, :write_ms   # write_ms: the longest time of a page in the last write

  def self.open(bus, chip, address = ADDRESS)
    I2c.open(bus, address) { |dev| yield new(dev, chip, address) }
  end

  def initialize(dev, chip, address = ADDRESS)
    unless chip.is_a?(Hash)
      name = chip.to_s.upcase.split('-')[0]
      raise ArgumentError, "unknown EEPROM: #{chip} (known: #{CHIPS.keys.join(', ')})" unless CHIPS.key?(name)
      chip = CHIPS[name]
    end
    @dev  = dev
    @addr = address
    @size = chip[:size]
    @page = chip[:page]
    @word = chip[:word]
    unless [@size, @page].all? { |v| v.is_a?(Integer) && 0 < v } && [1, 2].include?(@word)
      raise ArgumentError, 'EEPROM: :size, :page and :word (1 or 2) are needed'
    end
    @bank = 1 << (8 * @word)
    @write_ms = 0.0
  end

  # every I2C address of the chip answers
  def ack?
    (0..(@size - 1) / @bank).all? { |i| @dev.ack?(@addr + i) }
  end

  def read(address, length)
    check(address, length)
    out = ''
    while 0 < length                    # never over the end of an I2C address
      n = [length, CHUNK, @bank - address % @bank].min
      out += @dev.transfer(select(address), n).dump
      address += n
      length  -= n
    end
    out
  end

  def write(address, data)
    hex = (data.is_a?(String) ? data : data.dump).upcase
    raise ArgumentError, 'not hex text' unless hex =~ /\A([0-9A-F]{2})+\z/
    length = hex.length / 2
    check(address, length)
    pages = 0
    pos   = 0
    @write_ms = 0.0
    while pos < length                  # never over the end of a page: the chip would go on at its start
      n    = [length - pos, @page - (address + pos) % @page].min
      part = hex[pos * 2, n * 2]
      if read(address + pos, n) != part
        @dev.write(select(address + pos) + part)
        wait(address + pos)
        pages += 1
      end
      pos += n
    end
    pages
  end

  private

  def check(address, length)
    if address < 0 || length < 1 || @size < address + length
      raise ArgumentError, sprintf('%X + %d: outside the EEPROM (%d bytes)', address, length, @size)
    end
  end

  # the I2C address of a byte; returns its memory address as hex text
  def select(address)
    @dev.address = @addr + address / @bank
    sprintf("%0#{2 * @word}X", address % @bank)
  end

  # the chip does not answer while it writes
  def wait(address)
    start = Time.now.to_f
    until @dev.ack?
      raise sprintf('%X: no answer %d ms after the write', address, WRITE_MS) if WRITE_MS < (Time.now.to_f - start) * 1000.0
    end
    @write_ms = [@write_ms, (Time.now.to_f - start) * 1000.0].max
  end
end
