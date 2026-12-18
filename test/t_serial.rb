# Smon class (serial ports)

t_group('serial')

ports = Smon.comlist
t_info('Smon.comlist', ports.empty? ? 'no port' : "#{ports.size} ports: #{ports.first(4).join(' ')}#{ports.size > 4 ? ' ...' : ''}")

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
  # ekit send in a child process (the ports above are closed)
  if port_b.nil?
    test("ekit send (#{port_a} loop back)", /Send: 0102 .*--> 0102/) { t_ekit(%Q(send "#{port_a}" 0102))[0] }
  else
    test("ekit send (#{port_a}, no response)", /Send: 0102 .*No Recived/) { t_ekit(%Q(send "#{port_a}" 0102))[0] }
  end
end
