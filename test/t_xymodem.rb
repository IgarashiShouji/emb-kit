# ekit xmodem / ekit ymodem (#9): the script in the binary (scripts/xymodem.rb)

t_group('xymodem')

test('xmodem -h: usage', ->(r) { r[1] == 0 && r[0].include?('usage: ekit xmodem send') && r[0].include?('-b SIZE') }) { t_ekit('xmodem -h') }
test('ymodem -h: usage', ->(r) { r[1] == 0 && r[0].include?('ekit ymodem recv') }) { t_ekit('ymodem -h') }
test('help: xmodem and ymodem', ->(r) { r =~ /^  xmodem / && r =~ /^  ymodem / }) { t_ekit('help')[0] }
test('xmodem -x DIR: write xymodem.rb', ->(r) { r[1] == 0 && File.exist?(t_work('xy/xymodem.rb')) }) { t_ekit("xmodem -x #{t_work('xy')}") }
test('xmodem send: no PORT, status 1', ->(r) { r[1] == 1 && r[0].include?('error: no PORT') }) { t_ekit('xmodem send') }
test('xmodem send -b 512: status 1', ->(r) { r[1] == 1 && r[0].include?('error: -b 512: 128, 256 or 1024') }) { t_ekit('xmodem send -b 512 PORT FILE') }
test('xmodem send: no such file, status 1', ->(r) { r[1] == 1 && r[0].include?('error: no such file') }) { t_ekit("xmodem send PORT #{t_work('xy-none.bin')}") }
test('xmodem send: one FILE only', ->(r) { r[1] == 1 && r[0].include?('error: xmodem sends one FILE') }) { t_ekit("xmodem send PORT #{t_work('xy/xymodem.rb')} #{t_work('xy/xymodem.rb')}") }
test('run ekit:NAME: no such script, status 1', ->(r) { r[1] == 1 && r[0].include?('no such script in ekit: ekit:none.rb') }) { t_ekit('run ekit:none.rb') }

# the functions of the script: loaded as a library (the argument xymodem-library: no main)
lib = t_write('xy-lib.rb', <<~'EOS')
  puts format('crc16 %04X', xy_crc16('123456789'))
  puts format('sum8 %02X', xy_sum8("\x01\x02\xFF"))
  b = xy_block(1, 'AB', 128, true)
  puts "block128 #{b.bytesize} #{b.unpack('H8')[0]} #{b.byteslice(5, 1).unpack('H2')[0]}"
  puts "block256 #{xy_block(2, 'x', 256, true).bytesize} #{xy_block(2, 'x', 256, true).unpack('H6')[0]}"
  puts "block1024 #{xy_block(0x1FF, '', 1024, false).bytesize} #{xy_block(0x1FF, '', 1024, false).unpack('H6')[0]}"
  puts "block0 #{xy_block0("a.bin\x00123 456\x00" + "\x00" * 10).inspect}"
  puts "block0-nosize #{xy_block0("\xFF\xFE.bin\x00\x00").inspect}"
  puts "block0-end #{xy_block0("\x00" * 128).inspect}"
EOS
out = t_ekit("run ekit:xymodem.rb,#{lib} xymodem-library")[0]
test('CRC-16/XMODEM of "123456789"', /^crc16 31C3$/) { out }
test('checksum: sum of the bytes (8 bits)', /^sum8 02$/) { out }
test('block 128: SOH, number, complement, padded with 0x1A, CRC', /^block128 133 0101fe41 1a$/) { out }
test('block 256: 0x03 (not in the standard)', /^block256 261 0302fd$/) { out }
test('block 1024: STX, the number in 8 bits, checksum', /^block1024 1028 02ff00$/) { out }
test('block 0 of YMODEM: name and size', /^block0 \["a\.bin", 123\]$/) { out }
test('block 0: a name not in UTF-8, no size', ->(s) { s =~ /^block0-nosize \[".*\.bin", nil\]$/ }) { out }
test('block 0: the end of a batch (no name)', /^block0-end \["", nil\]$/) { out }

# a transfer between ekit and ekit over PORT_A -> PORT_B
def t_xy_data(size, seed)
  (0...size).map { |i| ((i * 7 + seed) & 0xFF).chr }.join
end

def t_xy_read(name)
  File.exist?(name) ? File.open(name, 'rb') { |f| f.read } : nil
end

# the receiver runs in the background (IO.popen), the sender waits for its 'C' / NAK
def t_xy_pair(recv_args, send_args)
  cmd = %Q("#{t_bin('ekit')}" #{recv_args} 2>&1)
  cmd = %Q("#{cmd}") if $t_windows
  io = IO.popen(cmd)
  sent = t_ekit(send_args)
  received = io.read
  io.close
  [sent, received]
end

if $t_ports.size < 2
  t_skip('transfer ekit -> ekit', 'needs PORT_A PORT_B (connected to each other)')
else
  port_a = $t_ports[0]
  port_b = $t_ports[1]
  # 1500 bytes: blocks of each size, the last one padded; about 15 s a transfer at 1200 bps
  # (the default of a port written without a setting, e.g. COM10)
  n = 1500
  src = t_work('xy-src.bin')
  File.open(src, 'wb') { |f| f.write(t_xy_data(n, 1)) }
  [[128, ''], [1024, '-b 1024 '], [256, '-b 256 ']].each do |size, opt|
    dst = t_work("xy-x#{size}.bin")
    test("xmodem #{size}: #{port_a} -> #{port_b}", true) do
      sent, received = t_xy_pair("xmodem recv -q #{port_b} #{dst}", "xmodem send -q #{opt}#{port_a} #{src}")
      data = t_xy_read(dst) || ''
      pad = (size - n % size) % size
      ok = (sent[1] == 0) && data.bytesize == n + pad && data.byteslice(0, n) == t_xy_data(n, 1) &&
           data.byteslice(n, pad) == "\x1A" * pad
      ok || "send: #{sent[0].strip} / recv: #{received.strip}"
    end
  end
  dst = t_work('xy-sum.bin')
  test("xmodem checksum: #{port_a} -> #{port_b}", true) do
    sent, received = t_xy_pair("xmodem recv -q -s #{port_b} #{dst}", "xmodem send -q #{port_a} #{src}")
    ok = sent[1] == 0 && (t_xy_read(dst) || '').byteslice(0, n) == t_xy_data(n, 1)
    ok || "send: #{sent[0].strip} / recv: #{received.strip}"
  end
  # ymodem: names and sizes (no padding), an empty file
  dir = t_work('xy-y')
  Dir.mkdir(dir) unless File.exist?(dir)
  # written in binary mode: t_write ('w') makes "\n" "\r\n" on Windows
  small = t_work('xy-small.txt')
  File.open(small, 'wb') { |f| f.write("hello\n") }
  empty = t_work('xy-empty.bin')
  File.open(empty, 'wb') { |f| f.write('') }
  test("ymodem 3 files: #{port_a} -> #{port_b}", true) do
    sent, received = t_xy_pair("ymodem recv -q #{port_b} #{dir}", "ymodem send -q #{port_a} #{src} #{small} #{empty}")
    got = { 'xy-src.bin' => t_xy_data(n, 1), 'xy-small.txt' => "hello\n", 'xy-empty.bin' => '' }.map do |name, data|
      read = t_xy_read("#{dir}/#{name}")
      read == data ? nil : "#{name}: #{read.nil? ? 'none' : "#{read.bytesize} bytes"}"
    end.compact
    (sent[1] == 0 && got.empty?) || "#{got.join(', ')} / send: #{sent[0].strip} / recv: #{received.strip}"
  end
end
