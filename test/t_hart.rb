# ekit hart (#29): the frames of made data; commands, data and status are not those of a device

t_group('hart')

def ht_frame(hex, pre = 5)
  b = hex.scan(/../).map { |s| s.to_i(16) }
  'FF' * pre + hex + sprintf('%02X', b.inject(0) { |x, c| x ^ c })
end

def ht_x(hex, more = '')
  t_ekit("hart decode #{more} -x #{hex}")[0].split("\n")
end

req   = ht_frame('0283C802AA55')            # secondary, short address 3, command 200, 2 bytes
resp  = ht_frame('0603C8040102AA55')
long  = ht_frame('82A6123456789003010203')  # primary, long address 26 12345678, command 144
lresp = ht_frame('86E61234567890050040010203')

test('help: hart', /^  hart /) { t_ekit('help')[0] }
test('hart -h: usage', ->(r) { r[1] == 0 && r[0].start_with?('usage: ekit hart mon') }) { t_ekit('hart -h') }
test('hart -x DIR: write hart.rb', ->(r) { r[1] == 0 && File.exist?(t_work('ht/hart.rb')) }) { t_ekit("hart -x #{t_work('ht')}") }
test('request, short address, primary', ["request  primary short 3 cmd 200 len 2 data AA55: #{req}"]) { ht_x(req) }
test('response, secondary: status apart from the data', ["response secondary short 3 cmd 200 len 4 status 0102 data AA55: #{resp}"]) { ht_x(resp) }
test('request, long address', ["request  primary long 2612345678 cmd 144 len 3 data 010203: #{long}"]) { ht_x(long) }
test('response, long address, burst mode bit', ["response primary long 2612345678 burst-mode cmd 144 len 5 status 0040 data 010203: #{lresp}"]) { ht_x(lresp) }
test('burst', /^burst    primary short 1 burst-mode cmd 9 len 3 status 0000 data 11: /) { ht_x(ht_frame('01C10903000011'))[0] }
test('2 expansion bytes', /^request  primary short 0 exp AABB cmd 7 len 1 data 01: /) { ht_x(ht_frame('4280AABB070101'))[0] }
test('no data, and 255 bytes of FF', ->(r) { r.size == 2 && r[0] =~ / len 0: / && r[1] =~ / len 255 data (FF){255}: / }) { ht_x(ht_frame('02800000') + ht_frame('028001FF' + 'FF' * 255)) }
test('frames without a gap', %w[request response request response]) { ht_x(req + resp + long + lresp).map { |l| l[/\w+/] } }
test('wrong check byte', /^CHECK error \(request\) primary short 0 cmd 0 len 0 check 83, not 82: /) { ht_x('FFFFFF0280000083')[0] }
test('cut off', ['cut off (request) primary short 3 cmd 200 len 2 data AA: ' + req[0...-4]]) { ht_x(req[0...-4]) }
test('cut off in the address', /^cut off \(request\): FFFF8281$/) { ht_x('FFFF8281')[0] }
test('cut off, then a whole frame', ['cut off (request)', 'response secondary']) { ht_x(req[0...-4] + resp).map { |l| l[/\A(cut off \(\w+\)|\w+ +\w+)/] } }
test('a long count cut off: the longer frame after it is whole', ['cut off', 'response primary long']) { ht_x('FFFFFF0280010A11' + lresp).map { |l| l[/\A(cut off|response primary long)/] } }
test('bytes that are no frame', ['noise   : 0012', "request  primary short 3 cmd 200 len 2 data AA55: #{req}", 'noise   : 41']) { ht_x('0012' + req + '41') }
test('one FF is no preamble; -p 1', ['noise   : FF0280000082', 'request  primary short 0 cmd 0 len 0: FF0280000082']) { ht_x('FF0280000082') + ht_x('FF0280000082', '-p 1') }
test('-n 1: the first line only', 1) { ht_x(req + resp, '-n 1').size }

log = t_write('ht.log', "2027/01/01 10:00:00.250 x: #{req}\n# no data here\n2027/01/01 10:00:01.000 #{resp[0, 12]}\n2027/01/01 10:00:01.100 #{resp[12..-1].scan(/../).join(' ')}\n")
out = t_ekit("hart decode #{log}")
test('decode FILE: dates, a frame over two lines', ->(r) { r.size == 2 && r[0].start_with?('2027/01/01 10:00:00.250 request ') && r[1].start_with?('2027/01/01 10:00:01.000 response ') }) { out[0].split("\n") }
test('decode its own output: the same', true) { t_ekit("hart decode #{t_write('ht2.log', out[0])}")[0] == out[0] }
cut = t_ekit("hart decode -x #{ht_frame('028001050011FFFF')[0...-2]}")[0] + t_ekit("hart decode -x #{req}")[0]
test('decode a line cut off that ends with FF: not joined with the next line', true) { t_ekit("hart decode #{t_write('ht3.log', cut)}")[0] == cut }

# the classes in a script: the bytes one by one, the request of a response
lib = t_write('ht-lib.rb', <<~'EOS')
  def go(hex)
    parser = HartParser.new
    out = []
    hart_bytes(hex).each_with_index { |b, i| parser.feed([b], [i]) { |f| out.push([f, i]) } }
    parser.flush { |f| out.push([f, -1]) }
    out
  end
  a, b, c = Core.args[1..3]
  puts go(a + b).map { |f, i| "#{f.kind} #{f.time} #{f.end_time} #{i} #{f.request ? f.request.time : '-'}" }.join(' | ')
  puts go(a + c + b).map { |f, i| f.request ? 1 : 0 }.join
  p hart_line('/dev/ttyX'), hart_line('/dev/ttyX,9600,none,two')
EOS
preq = ht_frame('0203C802AA55')
out = t_ekit("run ekit:hart.rb,#{lib} hart-library #{preq} #{resp} #{long}")[0].split("\n")
test('byte by byte: a frame ends with its last byte; the request of a response', 'request 0 11 11 - | response 12 25 25 0') { out[0] }
test('a response to another request: none', '000') { out[1] }
test('bits and baud rate of a port', ['[11, 1200]', '[11, 9600]']) { out[2, 2] }

test('no command: status 1', ->(r) { r[1] == 1 && r[0].include?('error: mon or decode') }) { t_ekit('hart') }
test('mon without PORT: status 1', ->(r) { r[1] == 1 && r[0].include?('error: give one PORT') }) { t_ekit('hart mon') }
test('mon, no such port: status 1', ->(r) { r[1] == 1 && r[0].start_with?('error: ') }) { t_ekit('hart mon NONE-hart') }
test('decode -x: not hex, status 1', ->(r) { r[1] == 1 && r[0].include?('error: -x: not hex') }) { t_ekit('hart decode -x 12G') }
test('decode: no such file, status 1', ->(r) { r[1] == 1 && r[0].start_with?('error: ') }) { t_ekit("hart decode #{t_work('ht-none.log')}") }

# for the time line page: the monitor of examples/modbus_monitor.rb with this parser in front (Linux)
if Dir.exist?('/proc/self')
  dir = t_work('ht-run')
  Dir.mkdir(dir) unless Dir.exist?(dir)
  mon = "run ekit:hart.rb,examples/modbus_monitor.rb hart-library"
  bad = 'FFFFFF0280000083'
  log = t_write('ht-mon.log', [req, resp, ht_frame('01C10903000011'), bad, req[0...-4], '0012'].join("\n") + "\n")
  out = t_ekit("#{mon} -r #{log} -p #{dir} --rec 5")
  file = Dir.entries(dir).find { |n| n =~ /ht-mon.*json\z/ }
  json = file ? File.open("#{dir}/#{file}") { |f| f.read } : out[0]
  test('monitor: the protocol and the counts', /"protocol":"hart","pid":\d+.*"count":\{"frames":6,"request":1,"response":2,"write":0,"exception":0,"crc":1,"other":2\}/) { json }
  test('monitor: the kinds', ['request', 'response', 'burst', 'CHECK error', 'cut off', 'noise']) { json.scan(/"HART ([^"]+)","[0-9A-F]+",\d+\.\d{6}\]/).map { |m| m[0] } }
  rec = Dir.exist?("#{dir}/rec") ? Dir.entries("#{dir}/rec").select { |n| n =~ /jsonl\z/ }.map { |n| File.open("#{dir}/rec/#{n}") { |f| f.read } }.join : ''
  test('monitor: --rec', 6) { rec.scan('"HART ').size }
  test('monitor: --view of a HART port', ->(r) { r[1] == 0 && r[0].start_with?('VIEW (stopped)') }) { t_ekit("run examples/modbus_monitor.rb --view -c 1 #{log} -p #{dir}") }
  ["#{dir}/rec", dir].each do |d|
    Dir.entries(d).each { |n| File.delete("#{d}/#{n}") unless n =~ /\A\.\.?\z/ || 'rec' == n } if Dir.exist?(d)
    Dir.delete(d) if Dir.exist?(d)
  end
end
