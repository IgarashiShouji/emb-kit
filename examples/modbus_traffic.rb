# MODBUS RTU traffic for a test of modbus_monitor.rb: send requests and responses of a master and
# a slave on one port (no device needed: connect this port to the port of the monitor)
#
#   ekit run modbus_traffic.rb PORT[,SETTING...] [COUNT [INTERVAL_MS]]
#
# PORT: as for "ekit mon". COUNT: number of cycles (default 20). INTERVAL_MS: time between frames
# (default 100; keep it longer than the GAP= of the monitor).
# One cycle: FC03 (HR 0x0000-0x0007) and FC04 (IR 0x0100-0x0103) of slave 1 and slave 2, request
# and response; every 5th cycle also FC06 and FC16 (writes) and an exception response, every
# 10th cycle a frame with a wrong CRC. Slave 1 also has values of more than 16 bits in the holding
# registers 100-113 (FC03 of 100-113 and of 101-102, the middle of two values; modbus_regs.txt):
#   100 float, 102 float (swap), 104 uint32, 106 double (swap), 110 uint64 (swap2)

port     = Core.args[0]
count    = (Core.args[1] || '20').to_i
interval = (Core.args[2] || '100').to_i
if nil == port
  print "usage: ekit run modbus_traffic.rb PORT[,SETTING...] [COUNT [INTERVAL_MS]]\n"
  exit(1)
end

def wait_ms(ms)
  t = Time.now.to_f + ms / 1000.0
  while Time.now.to_f < t; end
end

def frame(hex)
  hex + BinEdit.new(hex).crc16
end

def words(values)
  values.map { |v| sprintf('%04X', v & 0xFFFF) }.join
end

# hex of a value in a format of bin2format (big endian: F, D, V, Q)
def value(fmt, v)
  b = BinEdit.new
  b.set(0, fmt, [v])
  b.dump
end

# the registers in the reverse order (swap), or each pair swapped (swap2)
def swap(hex)
  hex.scan(/..../).reverse.join
end

def swap2(hex)
  hex.scan(/..../).each_slice(2).map { |p| p.reverse }.flatten.join
end

# slave 1, holding registers 100-113 (14 registers) in cycle n
def wide(n)
  value('F', 20.0 + n * 0.5) + swap(value('F', -1.25)) + value('D', 100000 + n) +
    swap(value('V', 0.1)) + swap2(value('Q', 0x0102030405060708))
end

Smon.open(port) do |smon|
  send = lambda do |hex|
    smon.send(0, hex)
    wait_ms(interval)
  end
  hr = { 1 => (0...8).map { |i| i * 0x100 }, 2 => (0...8).map { |i| 1000 + i } }
  ir = { 1 => [0, 0, 0, 0], 2 => [100, 200, 300, 400] }
  count.times do |n|
    [1, 2].each do |slave|
      ir[slave][n % 4] += 1                                  # a value that moves
      send.call(frame(sprintf('%02X03%04X%04X', slave, 0x0000, 8)))
      send.call(frame(sprintf('%02X03%02X', slave, 16) + words(hr[slave])))
      send.call(frame(sprintf('%02X04%04X%04X', slave, 0x0100, 4)))
      send.call(frame(sprintf('%02X04%02X', slave, 8) + words(ir[slave])))
    end
    send.call(frame(sprintf('0103%04X%04X', 100, 14)))      # values of more than 16 bits
    send.call(frame(sprintf('0103%02X', 28) + wide(n)))
    send.call(frame(sprintf('0103%04X%04X', 101, 2)))       # from the middle of a value: hex
    send.call(frame(sprintf('0103%02X', 4) + wide(n)[4, 8]))
    if 4 == n % 5
      hr[1][2] = n                                           # FC06: write single register
      send.call(frame(sprintf('0106%04X%04X', 2, n)))
      send.call(frame(sprintf('0106%04X%04X', 2, n)))
      hr[2][4, 2] = [n, n + 1]                               # FC16: write multiple registers
      send.call(frame(sprintf('0210%04X%04X%02X', 4, 2, 4) + words([n, n + 1])))
      send.call(frame(sprintf('0210%04X%04X', 4, 2)))
      send.call(frame('0103' + sprintf('%04X%04X', 0x0200, 1)))  # exception: illegal address
      send.call(frame('018302'))
    end
    send.call('010300000008FFFF') if 9 == n % 10                # wrong CRC
    print "cycle #{n + 1}/#{count}\n"
  end
end
