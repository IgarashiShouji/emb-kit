# GreenPAK SLG46826 over I2C (#13): read the registers, the NVM and the EEPROM, change the registers
#
#   ekit run ekit:devices/greenpak_slg46826.rb,my.rb
#
#   GreenpakSlg46826.open(1) do |gp|              # the bus; a second argument: the control code (1)
#     gp.ack?                                     # all four addresses answer (0x08-0x0B)
#     gp.registers, gp.nvm, gp.eeprom             # 256 bytes each, an Array
#     gp.read_reg(0x20, 4)                        # [b, b, b, b]
#     gp.write_reg(0x20, [0x12, 0x34])            # the circuit bytes of the registers only
#     gp.ram(GreenpakSlg46826.load('design.txt')) # a whole circuit; the addresses that differ after it
#     gp.reset                                    # the registers are loaded from the NVM again
#   end
#
# This file never writes the NVM or the EEPROM (limited number of write cycles; a wrong protection
# page locks the chip): there is no method for it, and write_reg refuses every register outside
# CIRCUIT, the erase register (E3) too. To program the NVM: examples/greenpak.rb.

class GreenpakSlg46826
  CODE      = 1                         # control code of a blank chip: the addresses 0x08-0x0B
  REGISTERS = 0                         # I2C block address (A10..A8)
  NVM       = 2
  EEPROM    = 3
  RESET     = 0xC8                      # bit 1: soft reset (POR sequence)
  # the circuit in the registers; 0x74-0x79, 0x7B-0x7F: status; 0xC0-0xFF: I2C address, reset, erase, lock
  CIRCUIT   = [(0x00..0x73), (0x7A..0x7A), (0x80..0xBF)]
  # bits that change while the chip runs (In-System Programming Guide of SLG46824/6, Table 4)
  RUNNING   = { 0x68 => 0x01, 0x69 => 0x01, 0x6A => 0x03, 0x6B => 0x03, 0x73 => 0x80,
                0x83 => 0x01, 0x8D => 0x40, 0x9D => 0x80 }

  def self.open(bus, code = CODE)
    I2c.open(bus, code << 3) { |dev| yield new(dev, code) }
  end

  # FILE -> 256 bytes: the "NVM data" export of Go Configure (index / value per bit) or hex text
  def self.load(file)
    lines = File.open(file, 'r') { |f| f.read }.split("\n").map { |l| l.strip }
    if lines[0] =~ /^index\s+value/
      bits = {}
      lines[1..-1].each do |l|
        w = l.split
        bits[w[0].to_i] = w[1].to_i if 2 <= w.size
      end
      raise "#{file}: #{bits.size} bits (2048 expected)" unless 2048 == bits.size && (0...2048).all? { |i| bits.key?(i) }
      (0...256).map { |i| (0...8).inject(0) { |v, k| v | (bits[i * 8 + k] << k) } }
    else
      words = lines.join(' ').split
      unless 256 == words.size && words.all? { |w| w =~ /\A[0-9A-Fa-f]{2}\z/ }
        raise "#{file}: no export of Go Configure and not 256 bytes of hex text"
      end
      words.map { |w| w.to_i(16) }
    end
  end

  # the addresses of the circuit where a and b (256 bytes each) differ
  def self.differences(a, b)
    CIRCUIT.map { |r| r.to_a }.flatten.select { |i| 0 != (a[i] ^ b[i]) & ~(RUNNING[i] || 0) & 0xFF }
  end

  def initialize(dev, code = CODE)
    @dev  = dev
    @code = code
  end

  def address(block)
    (@code << 3) | block
  end

  def ack?
    (0..3).all? { |block| @dev.ack?(address(block)) }
  end

  def registers
    read_block(REGISTERS)
  end

  def nvm
    read_block(NVM)
  end

  def eeprom
    read_block(EEPROM)
  end

  def read_reg(reg, size = 1)
    raise ArgumentError, sprintf('registers %02X + %d: outside 00-FF', reg, size) if reg < 0 || size < 1 || 256 < reg + size
    read(REGISTERS, reg, size)
  end

  def write_reg(reg, bytes)
    bytes = [bytes] unless bytes.is_a?(Array)
    last  = reg + bytes.size - 1
    unless !bytes.empty? && CIRCUIT.any? { |r| r.first <= reg && last <= r.last }
      raise ArgumentError, sprintf('registers %02X-%02X: not a part of the circuit, not written', reg, last)
    end
    raise ArgumentError, 'a byte is 0..255' unless bytes.all? { |b| b.is_a?(Integer) && 0 <= b && b <= 255 }
    @dev.address = address(REGISTERS)
    pos = 0
    while pos < bytes.size                # 16 bytes at most, not over a 16 byte boundary
      n = [16 - (reg + pos) % 16, bytes.size - pos].min
      @dev.write(sprintf('%02X', reg + pos) + bytes[pos, n].map { |b| sprintf('%02X', b) }.join)
      pos += n
    end
    nil
  end

  def ram(data)
    raise ArgumentError, "#{data.size} bytes (256 expected)" if 256 != data.size
    CIRCUIT.each { |r| write_reg(r.first, data[r.first, r.last - r.first + 1]) }
    self.class.differences(registers, data)
  end

  def reset
    value = read_reg(RESET)[0] | 0x02
    @dev.address = address(REGISTERS)
    begin
      @dev.write(sprintf('%02X%02X', RESET, value))
    rescue
      # the chip may not acknowledge while it resets
    end
    t = Time.now.to_f + 0.05
    while Time.now.to_f < t; end
    nil
  end

  private

  def read(block, reg, size)
    @dev.address = address(block)
    @dev.transfer(sprintf('%02X', reg), size).dump.scan(/../).map { |s| s.to_i(16) }
  end

  def read_block(block)
    (0...16).map { |page| read(block, page * 16, 16) }.flatten
  end
end
