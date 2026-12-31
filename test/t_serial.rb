# Smon class (serial ports)

t_group('serial')

ports = Smon.comlist
t_info('Smon.comlist', ports.empty? ? 'no port' : "#{ports.size} ports: #{ports.first(4).join(' ')}#{ports.size > 4 ? ' ...' : ''}")

# issue #21: :all, :i2c, :spi (Linux; nothing is added on Windows)
t_info('Smon.comlist(:i2c, :spi)', (l = Smon.comlist(:i2c, :spi)).empty? ? 'none' : l.join(' '))
test('comlist(:all): the serial ports, then i2c: and spi:', :truthy) do
  all = Smon.comlist(:all)
  all.first(ports.size) == ports && all[ports.size..-1].all? { |l| l =~ /\A(i2c|spi):/ }
end
test('comlist(:i2c): i2c:BUS[: NAME]', :truthy) { Smon.comlist(:i2c).all? { |l| l =~ /\Ai2c:\d+(: .*)?\z/ } }
test('comlist(:spi): spi:BUS.CS', :truthy) { Smon.comlist(:spi).all? { |l| l =~ /\Aspi:\d+\.\d+\z/ } }
test('comlist(:i2c, :spi): both', :truthy) { Smon.comlist(:i2c, :spi) == Smon.comlist(:i2c) + Smon.comlist(:spi) }
test('comlist(:all, REGEX): filtered', :truthy) { Smon.comlist(:all, 'i2c:') == Smon.comlist(:i2c) }
test_raise('comlist(:usb): RuntimeError', RuntimeError, /:usb/) { Smon.comlist(:usb) }
# issue #23: :open
test('comlist(:open): the same ports with * or a space', :truthy) do
  l = Smon.comlist(:open)
  l.size == ports.size && l.all? { |x| x =~ /\A[* ]/ } && l.zip(ports).all? { |m, p| m[1..-1].start_with?(p) }
end
test('comlist(:all, :open): with I2C / SPI', :truthy) { Smon.comlist(:all, :open).size == Smon.comlist(:all).size }

# issue #6: a port that does not open raises RuntimeError, and the script goes on
no_port = $t_windows ? 'COM250' : '/dev/ttyEMBKIT-NONE'
test_raise('open (no port): RuntimeError', RuntimeError, /#{no_port.split('/').last}/) { Smon.open(no_port) { |smon| } }
test('next port after an open error', :truthy) do
  opened = []
  [no_port, "#{no_port}2"].each do |port|
    begin
      Smon.open(port) { |smon| opened.push(port) }
    rescue RuntimeError
    end
  end
  opened.empty?
end

# wait for a received frame: the data as hex, or the event that ended the wait
def t_receive(smon)
  bin = BinEdit.new
  8.times do
    state = smon.read_wait(bin)
    return bin.dump if state == Smon::GAP && 0 < bin.length
    return "event #{state}" if state == Smon::TO3 || state == Smon::CLOSE
  end
  'no data'
end

if $t_ports.empty?
  t_skip('send / receive', 'no port given: run with PORT_A (TX-RX loop back) or PORT_A PORT_B (connected)')
else
  port_a = $t_ports[0]
  port_b = $t_ports[1]
  begin
    a = Smon.new(port_a)
    b = port_b ? Smon.new(port_b) : a
    label = port_b ? "#{port_a} -> #{port_b}" : "#{port_a} loop back"
    a.send('0102030405')
    test("send / receive hex (#{label})", '0102030405') { t_receive(b) }
    a.send('tx:embkit')
    test("send / receive text (#{label})", '656D626B6974') { t_receive(b) }
    if port_b
      b.send('A5A5')
      test("send / receive (#{port_b} -> #{port_a})", 'A5A5') { t_receive(a) }
    end
    a.close
    b.close if port_b
    test('reopen after close', :truthy) { Smon.new(port_a).close; true }
  rescue => e
    t_put('NG', 'open', "#{e.class}: #{e.message}")
  end
  if port_b.nil?
    t_skip('open two ports, the second fails', 'needs PORT_A PORT_B')
  else
    test('open two ports, the second fails: the first is closed', :truthy) do
      begin
        Smon.new([port_a, no_port])
      rescue RuntimeError
      end
      Smon.new(port_a).close     # port_a must be free again
      true
    end
  end
  # issue #22: a port in use cannot be opened again (Linux: flock + TIOCEXCL; Windows: no sharing)
  busy = $t_windows ? // : /busy/i
  held = Smon.new(port_a)
  begin
    test_raise('busy: the same port twice: RuntimeError', RuntimeError, busy) { Smon.new(port_a) }
    test('busy: ekit in a child process cannot open it', ->(r) { r[1] != 0 && r[0] =~ busy }) { t_ekit(%Q(send "#{port_a}" 0102)) }
    if port_b
      test('busy: skip the port in use, open the next one', [port_b]) do
        opened = []
        [port_a, port_b].each do |port|
          begin
            Smon.open(port) { |smon| opened.push(port) }
          rescue RuntimeError
            next
          end
        end
        opened
      end
    end
  ensure
    held.close
  end
  # issue #23: a port in the list that this ekit has open is marked (Linux: with ekit and the PID)
  listed = ports.find { |l| l.sub(/: .*/, '') == port_a.sub(/,.*/, '') }
  if listed.nil?
    t_skip('comlist(:open): the open port', "#{port_a} is not in Smon.comlist")
  else
    mine = $t_windows ? /\A\*/ : /\A\*.* \(.*(ekit|smon)[^()]* \d+/
    held = Smon.new(port_a)
    begin
      test('comlist(:open): the open port has *', mine) { Smon.comlist(:open).find { |l| l[1..-1].start_with?(listed) } }
    ensure
      held.close
    end
    test('comlist(:open): no * after close', /\A /) { Smon.comlist(:open).find { |l| l[1..-1].start_with?(listed) } }
  end
  test('busy: free again after close', :truthy) { Smon.new(port_a).close; true }
  # issue #7: lowlat (Linux: ASYNC_LOW_LATENCY set at open and left on, on by default) and cpu=N are accepted
  test('lowlat=false, cpu=0: the port opens', :truthy) { Smon.new("#{port_a},lowlat=false").close; Smon.new("#{port_a},cpu=0").close; true }
  # issue #7: GAP= in ms with a decimal (0.1 ms steps); the frames are cut by the gaps.
  # send waits for the time on the line (18 ms for 2 bytes at the 1200 bps default): GAP above it
  begin
    a = Smon.new(port_a)
    b = port_b ? Smon.new("#{port_b},GAP=40.5,TO1=400") : nil
    if b.nil?
      a.close
      a = Smon.new("#{port_a},GAP=40.5,TO1=400")
      b = a
    end
    frames = lambda do
      bin = BinEdit.new
      list = []
      30.times do
        state = b.read_wait(bin)
        list << bin.dump if state == Smon::GAP && 0 < bin.length
        break if state == Smon::TO1 || state == Smon::CLOSE
      end
      list
    end
    a.send('0102', 150)
    a.send('0304')
    test('GAP=40.5: two sends 150 ms apart: two frames', %w[0102 0304]) { frames.call }
    # issue #32: Smon#time: the start of a frame on the line and its last read
    a.send('1112', 150)
    a.send('1314')
    test('time of two frames 150 ms apart', :truthy) do
      bin   = BinEdit.new
      times = []
      30.times do
        state = b.read_wait(bin)
        times << b.time if state == Smon::GAP && 0 < bin.length
        break if state == Smon::TO1 || state == Smon::CLOSE
      end
      now = Time.now.to_f
      2 == times.length && times.all? { |t| t[0] < t[1] && t[1] <= now && now - t[0] < 5 } &&
        (0.1..0.4).include?(times[1][0] - times[0][0]) && times[0][1] < times[1][0]
    end
    a.send('0506')
    a.send('0708')
    test('GAP=40.5: two sends without a wait: one frame', %w[05060708]) { frames.call }
  rescue => e
    t_put('NG', 'GAP', "#{e.class}: #{e.message}")
  ensure
    a.close if a
    b.close if b && !b.equal?(a)
  end
  # ekit send in a child process (the ports above are closed)
  if port_b.nil?
    test("ekit send (#{port_a} loop back)", /Send: 0102 .*--> 0102/) { t_ekit(%Q(send "#{port_a}" 0102))[0] }
  else
    test("ekit send (#{port_a}, no response)", /Send: 0102 .*No Recived/) { t_ekit(%Q(send "#{port_a}" 0102))[0] }
    # issue #25: a write that the port does not take (com0com with EmuBR=yes and the paired port
    # closed) is canceled after twice its time and 1 s; it waited for ever before
    test("ekit send 64 bytes (#{port_b} closed): no hang", /Send: (00){64}/) { t_ekit(%Q(send "#{port_a}" #{'00' * 64}))[0] }
  end
end
