# Test library and devices/*.rb in the binary (#13); the GreenPAK is made here, no I2C is used

t_group('testlib')

LIBT = 'run ekit:test.rb,'

a = t_write('tl_a.rb', <<~'EOS')
  Test.run('title', csv: Core.args[0]) do
    Test.expect('value', 'AA55', 'AA55')
    Test.expect('range', 7.5, 0..9)
    Test.expect('regexp', 'abc', /b/)
    Test.expect('proc', 4, ->(v) { v.even? })
    Test.expect('nil', nil, nil)
    Test.record('speed, "x"', 12.5, 'ms')
    n = 0
    Test.expect('wait', Test.wait_until(1000) { 3 == (n += 1) }, 0..1000)
    Test.expect('wait: time over', Test.wait_until(20, 5) { false }, nil)
    Test.expect('wait 0: one call', Test.wait_until(0) { true }, 0..100)
  end
EOS
csv = t_work('tl_a.csv')
out = t_ekit("#{LIBT}#{a} #{csv}")
test('all PASS: status 0', ->(r) { r[1] == 0 && r[0].include?("8 PASS, 0 FAIL\n") }) { out }
test('CSV: columns and 9 lines', ->(r) { r.size == 10 && r[0] == 'time,result,name,value,expected,unit' }) { File.open(csv) { |f| f.read }.split("\n") }
test('CSV: a field with a comma and quotes', /,DATA,"speed, ""x""",12.5,,ms$/) { File.open(csv) { |f| f.read } }

b = t_write('tl_b.rb', <<~'EOS')
  Test.run do
    Test.expect('value', 1, 2)
    Test.expect('range', 10, 0..9)
    Test.expect('range, NaN', Float::NAN, 0..9)
    Test.expect('range, nil', nil, 0..9)
    Test.expect('regexp, no String', 5, /5/)
    Test.expect('good', 1, 1)
    raise 'broken'
  end
EOS
test('FAIL and an exception: status 1', ->(r) { r[1] == 1 && r[0].include?('[FAIL] value: 1 (expected: 2)') && r[0].include?('[FAIL] exception: RuntimeError: broken') && r[0].include?("1 PASS, 6 FAIL\n") }) { t_ekit("#{LIBT}#{b}") }
test('no check at all: status 1', ->(r) { r[1] == 1 && r[0].include?('0 PASS, 0 FAIL') }) { t_ekit("#{LIBT}#{t_write('tl_c.rb', "Test.run { }\n")}") }
test('CSV that cannot be written: status 1', ->(r) { r[1] == 1 && r[0].include?('not saved') }) { t_ekit("#{LIBT}#{a} #{t_work('no_such_dir/x.csv')}") }

# a GreenPAK in memory: I2c.open gives it, each write is kept
fake = t_write('tl_fake.rb', <<~'EOS')
  class FakeI2c
    attr_accessor :address
    attr_reader :mem, :log
    def initialize
      @nvm = (0...256).map { |i| (i * 7 + 3) & 0xFF }
      @nvm[0xC8] = 0
      @mem = { 8 => @nvm.dup, 9 => [0] * 256, 10 => @nvm, 11 => [0] * 256 }
      @log = []
    end
    def ack?(address = @address)
      @mem.key?(address)
    end
    def transfer(data, size)
      BinEdit.new(@mem[@address][data.to_i(16), size].map { |b| sprintf('%02X', b) }.join)
    end
    def write(data)
      b = data.scan(/../).map { |s| s.to_i(16) }
      @log.push([@address, b[0], b.size - 1])
      b[1..-1].each_with_index { |v, i| @mem[@address][b[0] + i] = v }
      @mem[8] = @nvm.dup if 8 == @address && 0xC8 == b[0]
      b.size
    end
  end
  FAKE = FakeI2c.new
  class I2c
    def self.open(bus, address = nil)
      yield FAKE
    end
  end
EOS
design = t_write('tl_design.txt', (0...16).map { |r| (0...16).map { |i| sprintf('%02X', 255 - r * 16 - i) }.join(' ') }.join("\n") + "\n")
dev = "#{LIBT}ekit:devices/greenpak_slg46826.rb,#{fake},"

c = t_write('tl_gp.rb', <<~'EOS')
  GreenpakSlg46826.open(1) do |gp|
    before = gp.nvm
    data = GreenpakSlg46826.load(Core.args[0])
    print "ack #{gp.ack?}\n"
    print "ram #{gp.ram(data).inspect}\n"
    print "only registers #{FAKE.log.all? { |a, r, n| 8 == a && r + n <= 0xC0 && r % 16 + n <= 16 }}\n"
    print "status bytes #{[0x74, 0x79, 0x7B, 0x7F].all? { |i| gp.registers[i] == before[i] }}\n"
    n = FAKE.log.size
    bad = [[0x73, [0, 0]], [0x74, 0], [0x7F, [0, 0]], [0xBF, [0, 0]], [0xC8, 2], [0xE3, 0x80], [-1, 0], [0x10, []], [0x10, 256]]
    r = bad.map { |reg, v| begin; gp.write_reg(reg, v); 'written'; rescue ArgumentError; 'refused'; end }
    print "#{r.uniq.join(' ')}, #{FAKE.log.size - n} writes\n"
    gp.write_reg(0x1E, [1, 2, 3, 4])
    print "read_reg #{gp.read_reg(0x1E, 4).inspect}\n"
    gp.reset
    print "reset #{GreenpakSlg46826.differences(gp.registers, before).inspect}\n"
    print "nvm #{gp.nvm == before}\n"
    print "no NVM method #{(gp.methods - Object.new.methods).none? { |m| m.to_s =~ /erase|program|write_(nvm|eeprom|page)/ }}\n"
  end
EOS
test('devices/greenpak_slg46826.rb: registers only', ['ack true', 'ram []', 'only registers true', 'status bytes true', 'refused, 0 writes', 'read_reg [1, 2, 3, 4]', 'reset []', 'nvm true', 'no NVM method true']) { t_ekit("#{dev}#{c} #{design}")[0].split("\n") }
test('a design that is cut off is refused', /256 bytes of hex text/) { t_ekit("#{dev}#{c} #{t_write('tl_short.txt', "00 11 22\n")}")[0] }
test('examples/greenpak_ram_test.rb', ->(r) { r[1] == 0 && r[0].include?("8 PASS, 0 FAIL\n") }) { t_ekit("#{dev}examples/greenpak_ram_test.rb 1 #{design}") }

# an EEPROM in memory: it wraps at the end of a page, does not answer while it writes; WP: keeps its data
eep = t_write('tl_eeprom.rb', <<~'EOS')
  class FakeEeprom
    attr_accessor :address, :wp, :dead
    attr_reader :mem, :log
    def initialize(size, page, word)
      @size, @page, @word = size, page, word
      @mem  = (0...size).map { |i| (i * 5 + (i >> 8)) & 0xFF }
      @log  = []
      @busy = 0
    end
    def ack?(address = @address)
      return false unless (0x50..0x50 + ((@size - 1) >> (8 * @word))).include?(address)
      @busy -= 1 if 0 < @busy
      0 == @busy
    end
    def start(hex)
      raise 'no answer' if 0 < @busy || !ack?
      ((@address - 0x50) << (8 * @word)) + hex[0, 2 * @word].to_i(16)
    end
    def transfer(hex, size)
      a = start(hex)
      raise 'read over the end of an I2C address' if a >> (8 * @word) != (a + size - 1) >> (8 * @word)
      BinEdit.new(@mem[a, size].map { |b| sprintf('%02X', b) }.join)
    end
    def write(hex)
      a = start(hex)
      b = hex[2 * @word..-1].scan(/../).map { |s| s.to_i(16) }
      @log.push([a, b.size])
      b.each_with_index { |v, i| @mem[a / @page * @page + (a + i) % @page] = v } unless @wp
      @busy = @dead ? 1000000000 : 4
    end
  end
  FAKE = FakeEeprom.new(*SPEC)
  BEFORE = FAKE.mem.dup
  class I2c
    def self.open(bus, address = nil)
      FAKE.address = address || bus.split(',')[1].to_i(0)
      FAKE.wp = WP
      yield FAKE
    ensure
      print "log #{FAKE.log.inspect}\nsame #{FAKE.mem == BEFORE}\n" if SHOW
    end
  end
EOS
spec = lambda { |name, spec, show, wp| t_write(name, "SPEC = #{spec.inspect}\nSHOW = #{show}\nWP = #{wp}\n") }
big  = spec.call('tl_big.rb',  [131072, 256, 2], false, false)
bigs = spec.call('tl_bigs.rb', [131072, 256, 2], true, false)
bigw = spec.call('tl_bigw.rb', [131072, 256, 2], true, true)
old  = spec.call('tl_old.rb',  [2048, 16, 1], false, false)
lib24 = 'ekit:devices/eeprom_24xx.rb'

e = t_write('tl_eep1.rb', <<~'EOS')
  Eeprom24xx.open(1, 'AT24CM01-SSHM-T') do |eep|
    print "#{eep.size} #{eep.page} #{eep.ack?}\n"
    all = BEFORE.map { |b| sprintf('%02X', b) }.join
    print "read #{eep.read(0, 131072) == all} #{eep.read(0xFFF8, 16) == all[0xFFF8 * 2, 32]}\n"
    data = (0...600).map { |i| sprintf('%02x', (i * 3 + 1) & 0xFF) }.join
    print "write #{eep.write(0xFF80, data)} #{FAKE.log.inspect} #{eep.read(0xFF80, 600) == data.upcase}\n"
    rest = (0...131072).all? { |i| (0xFF80...0xFF80 + 600).include?(i) || FAKE.mem[i] == BEFORE[i] }
    print "others #{rest}, again #{eep.write(0xFF80, data)}\n"
    print "BinEdit #{eep.write(0, BinEdit.new('A55A'))} #{eep.read(0, 2)}\n"
    n = FAKE.log.size
    bad = [[131071, '0000'], [-1, '00'], [0, ''], [0, '0'], [0, 'XX']]
    r = bad.map { |a, d| begin; eep.write(a, d); 'written'; rescue ArgumentError; 'refused'; end }
    print "#{r.uniq.join(' ')} #{FAKE.log.size - n}\n"
    FAKE.dead = true
    begin; eep.write(0, '1122'); rescue => x; print x.message, "\n"; end
  end
EOS
test('devices/eeprom_24xx.rb: AT24CM01', ['131072 256 true', 'read true true', 'write 3 [[65408, 128], [65536, 256], [65792, 216]] true', 'others true, again 0', 'BinEdit 1 A55A', 'refused 0', '0: no answer 50 ms after the write']) { t_ekit("run #{lib24},#{big},#{eep},#{e}")[0].split("\n") }
e = t_write('tl_eep2.rb', <<~'EOS')
  Eeprom24xx.open(1, { :size => 2048, :page => 16, :word => 1 }) do |eep|
    print "#{eep.write(0xF8, '11' * 40)} #{FAKE.log.inspect} #{eep.read(0xF8, 40) == '11' * 40} #{eep.ack?}\n"
  end
  ['24XX', nil, { :size => 2048 }].each { |c| begin; Eeprom24xx.open(1, c) { }; print "opened\n"; rescue ArgumentError; print "refused\n"; end }
EOS
test('devices/eeprom_24xx.rb: 1 byte memory address, 8 I2C addresses', ['3 [[248, 8], [256, 16], [272, 16]] true true', 'refused', 'refused', 'refused']) { t_ekit("run #{lib24},#{old},#{eep},#{e}")[0].split("\n") }
tail = lambda { |r| r[0].split("\n").select { |l| l =~ /\A(log|same)/ } }
new = t_ekit("run ekit:test.rb,#{lib24},#{bigs},#{eep},examples/eeprom_test.rb AT24CM01 1 0xFF80 0x200")
test('examples/eeprom_test.rb: 4 PASS, the old data is back', ->(r) { r[1] == 0 && r[0].include?("4 PASS, 0 FAIL\n") && r[0].include?("same true\n") }) { new }
test('the same writes as examples/eeprom.rb check', ->(r) { r.size == 2 && r == tail.call(new) }) { tail.call(t_ekit("run #{bigs},#{eep},examples/eeprom.rb AT24CM01 1 check 0xFF80 0x200")) }
test('examples/eeprom_test.rb: write protected, 1 FAIL', ->(r) { r[1] == 1 && r[0].include?('[FAIL] the pattern is there') && r[0].include?("3 PASS, 1 FAIL\n") && r[0].include?("same true\n") }) { t_ekit("run ekit:test.rb,#{lib24},#{bigw},#{eep},examples/eeprom_test.rb AT24CM01 1 0x100 0x100") }
