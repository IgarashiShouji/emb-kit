# Gpio, I2c, Spi classes and the gpio, i2c, spi sub commands
#
# Without settings only the checks that do not touch a device are done. To test with the devices:
#   EKIT_TEST_GPIO=OUT[,IN]       OUT is driven 1 and 0. IN: a pin connected to OUT (edges are tested)
#   EKIT_TEST_I2C=BUS,ADDR[,REG]  a device that answers at ADDR. REG: a register that may be written
#                                 (the value read is written back)
#   EKIT_TEST_SPI=DEV[,loop]      loop: MOSI and MISO are connected
#   e.g. EKIT_TEST_GPIO=23,24 EKIT_TEST_I2C=1,0x08,0x04 EKIT_TEST_SPI=0.0,loop ekit test

def t_env(name)
  v = ENV[name]
  (v.nil? || v.empty?) ? nil : v.split(',')
end

def t_num(str)
  str =~ /\A0x/i ? str[2..].to_i(16) : str.to_i
end

if $t_windows
  t_group('device')
  test_raise('Gpio.new: not supported on Windows', RuntimeError, /not supported/) { Gpio.new }
  test_raise('I2c.new: not supported on Windows',  RuntimeError, /not supported/) { I2c.new('1', 0x50) }
  test_raise('Spi.new: not supported on Windows',  RuntimeError, /not supported/) { Spi.new('0.0') }
  test('Gpio.chips: none', []) { Gpio.chips }
  test('ekit gpio get: status 1', ->(v) { v[1] == 1 && v[0] =~ /not supported/ }) { t_ekit('gpio get 17') }
  test('ekit send i2c:...: not supported', ->(v) { v[1] == 1 && v[0] =~ /not supported/ }) { t_ekit('send i2c:1,0x50 00') }
  test_raise('Smon.new(spi:...): not supported', RuntimeError, /not supported/) { Smon.new(['spi:0.0']) }
else
  # ------------------------------------------------------------------ GPIO
  t_group('gpio')
  chips = Gpio.chips
  t_info('chips', chips.empty? ? 'none' : chips.map { |c| "#{c[0]} [#{c[1]}]" }.join(', '))
  test_raise('Gpio.new: no chip', RuntimeError, /gpiochip99/) { Gpio.new(99) }
  test('ekit gpio chips', ->(v) { v[1] == 0 }) { t_ekit('gpio chips') }
  test('ekit gpio: unknown action', ->(v) { v[1] == 1 && v[0] =~ /unknown action/ }) { t_ekit('gpio foo') }
  if chips.empty?
    t_skip('header chip', 'no GPIO chip')
  else
    test('header chip is a chip', ->(v) { chips.map { |c| c[0] }.include?(v) }) { Gpio.header_chip }
    test_raise('wait: bad edge', RuntimeError, /edge is/) { Gpio.open { |g| g.wait(0, 'up', 0) } }
  end
  pins = t_env('EKIT_TEST_GPIO')
  if pins.nil?
    t_skip('out / read / wait', 'set EKIT_TEST_GPIO=OUT[,IN] to drive a pin')
  else
    out_pin = pins[0].to_i
    test("out / read pin #{out_pin}", [1, 0]) do
      Gpio.open { |g| v = []; g.out(out_pin, 1); v.push(g.read(out_pin)); g.out(out_pin, 0); v.push(g.read(out_pin)); v }
    end
    test("ekit gpio set / get pin #{out_pin}", ->(v) { v[1] == 0 }) { t_ekit("gpio set #{out_pin}=0") }
    if pins[1]
      in_pin = pins[1].to_i
      test("pin #{out_pin} to pin #{in_pin}: read", [0, 1, 0]) do
        Gpio.open do |g|
          v = []
          g.out(out_pin, 0); v.push(g.read(in_pin))
          g.out(out_pin, 1); v.push(g.read(in_pin))
          g.out(out_pin, 0); v.push(g.read(in_pin))
          v
        end
      end
      test("pin #{out_pin} to pin #{in_pin}: wait edges", ->(v) { v[0] == 'rising' && v[1] == 'falling' && v[2] > 0 && v[3].nil? }) do
        Gpio.open do |g|
          g.out(out_pin, 0)
          g.wait(in_pin, 'both', 0)         # start to watch the edges
          g.out(out_pin, 1); e1 = g.wait(in_pin, 'both', 100)
          g.out(out_pin, 0); e2 = g.wait(in_pin, 'both', 100)
          [e1 && e1[0], e2 && e2[0], (e1 && e2) ? (e2[1] - e1[1]) : 0, g.wait(in_pin, 'both', 10)]
        end
      end
      test("Raspi.gpio([#{out_pin}, #{in_pin}]) block and read", [1, 1]) do
        Raspi.gpio([out_pin, in_pin]) { |g| g.out(out_pin, 1); [g.read(out_pin), g.read(in_pin)] }
      end
      Raspi.gpio(out_pin) { |g| g.out(out_pin, 0) }
    end
  end

  # ------------------------------------------------------------------ I2C
  t_group('i2c')
  buses = Dir.entries('/dev').select { |f| f =~ /\Ai2c-\d+\z/ }.sort rescue []
  t_info('buses', buses.empty? ? 'none' : buses.map { |b| "/dev/#{b}" }.join(', '))
  test_raise('I2c.new: no bus', RuntimeError, /i2c-99/) { I2c.new(99, 0x50) }
  test('ekit i2c: no address', ->(v) { v[1] == 1 && v[0] =~ /no address/ }) { t_ekit('i2c 99 00') }
  test('ekit send i2c:BUS (no address): status 1', ->(v) { v[1] == 1 && v[0] =~ /no address/ }) { t_ekit('send i2c:99 00') }
  test('ekit send i2c:...: no bus', ->(v) { v[1] == 1 && v[0] =~ /i2c-99/ }) { t_ekit('send i2c:99,0x50 00') }
  i2c = t_env('EKIT_TEST_I2C')
  if i2c.nil?
    t_skip('scan / read / write', 'set EKIT_TEST_I2C=BUS,ADDR[,REG] (REG: a register that may be written)')
  else
    bus, addr = i2c[0], t_num(i2c[1])
    reg = i2c[2] ? t_num(i2c[2]) : 0
    test("scan #{bus}: 0x%02X answers" % addr, ->(v) { v.include?(addr) }) { I2c.scan(bus) }
    test('ack? / no answer', [true, false]) { I2c.open(bus, addr) { |d| [d.ack?, d.ack?(0x7F)] } }
    test_raise('read of no device', RuntimeError, /0x7F/) { I2c.open(bus, 0x7F) { |d| d.read(1) } }
    data = nil
    test('transfer: register, then 4 bytes', ->(v) { v.length == 4 }) { data = I2c.open(bus, addr) { |d| d.transfer([reg], 4) } }
    test('ekit i2c: the same data', ->(v) { v[1] == 0 && data && v[0].strip == data.dump }) { t_ekit("i2c #{bus},#{addr} %02X r:4" % reg) }
    test('ekit send i2c:BUS,ADDR,r=4: the same data', ->(v) { v[1] == 0 && data && v[0].include?("--> #{data.dump}") }) { t_ekit("send i2c:#{bus},#{addr},r=4 %02X" % reg) }
    test('ekit send i2c: no answer', ->(v) { v[0] =~ /0x7F.*error/ && v[0] =~ /No Recived/ }) { t_ekit("send i2c:#{bus},0x7F,r=1 00") }
    if i2c[2]
      test('write the value read back', ->(v) { v[0] == v[1] }) do
        I2c.open(bus, addr) do |d|
          v = d.transfer([reg], 1).get(0, 'b')
          d.write([reg, v])
          [v, d.transfer([reg], 1).get(0, 'b')]
        end
      end
    else
      t_skip('write', 'give REG in EKIT_TEST_I2C to write a register')
    end
  end

  # ------------------------------------------------------------------ SPI
  t_group('spi')
  test_raise('Spi.new: mode 5', RuntimeError, /mode is 0 to 3/) { Spi.new('0.0', 1000000, 5) }
  test_raise('Spi.new: no device', RuntimeError, /spidev99/) { Spi.new('99.0') }
  test_raise('Spi.new: speed 10X', RuntimeError, /speed is like/) { Spi.new('99.0', '10X') }
  test('ekit spi -s 10X: usage error', ->(v) { v[1] != 0 }) { t_ekit('spi -s 10X 99.0 00') }
  test('ekit send spi:...: no device', ->(v) { v[1] == 1 && v[0] =~ /spidev99/ }) { t_ekit('send spi:99.0 00') }
  test('ekit send spi:...,r=x: bad option', ->(v) { v[1] == 1 && v[0] =~ /r=x/ }) { t_ekit('send spi:99.0,r=x 00') }
  spi = t_env('EKIT_TEST_SPI')
  if spi.nil?
    t_skip('transfer', 'set EKIT_TEST_SPI=DEV[,loop] (loop: MOSI and MISO connected)')
  else
    dev = spi[0]
    loop = (spi[1] == 'loop')
    test('transfer: 4 bytes', ->(v) { v.length == 4 && (!loop || v.dump == 'A55A01FF') }) { Spi.open(dev) { |s| s.transfer('A55A01FF') } }
    test('transfer(data, size)', ->(v) { v.length == 3 }) { Spi.open(dev) { |s| s.transfer('9F', 3) } }
    test('ekit spi', ->(v) { v[1] == 0 && (!loop || v[0].strip == 'A55A') }) { t_ekit("spi #{dev},500k,mode0 A55A") }
    test('ekit spi -s 10M -m 3', ->(v) { v[1] == 0 && (!loop || v[0].strip == 'DEADBEEF') }) { t_ekit("spi -s 10M -m 3 #{dev} DEADBEEF") }
    test('Spi.new(dev, "2M", 1)', [2000000, 1]) { Spi.open(dev, '2M', 1) { |s| [s.speed, s.mode] } }
    test('ekit send spi:DEV,1M,mode0', ->(v) { v[1] == 0 && v[0] =~ /--> [0-9A-F]{8}/ && (!loop || v[0].include?('--> A55A0102')) }) { t_ekit("send spi:#{dev},1M,mode0 A55A0102") }
    test('ekit send spi:DEV,r=2: write, then read 2 bytes', ->(v) { v[1] == 0 && v[0] =~ /--> [0-9A-F]{4}\b/ }) { t_ekit("send spi:#{dev},r=2 9F") }
    test('Smon: spi port, send and read', ->(v) { v.is_a?(String) && v.length == 8 && (!loop || v == 'DEADBEEF') }) do
      got = nil                         # Smon.open gives the Smon, not the value of the block
      Smon.open(["spi:#{dev}"]) do |smon|
        smon.send(0, 'DEADBEEF')
        bin = BinEdit.new
        10.times do
          st = smon.read_wait(bin)
          if st == Smon::GAP && bin.length > 0
            got = bin.dump
            break
          end
        end
      end
      got
    end
  end
end
