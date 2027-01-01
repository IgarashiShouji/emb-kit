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

# definition files (-c): made up commands, codes and names
d1 = t_write('ht1.def', <<~'EOS')
  [format]
  C8: F
  C9: b=a b
  C901: F=level %u=unit W/10=load   /  b=index
  C902: %c %u=unit %S=flags %D=date %A3=tag %h3/32=time
  [unit]
  07: unitA
  02:07: unitB
  [status]
  7: flagA
  [response]
  05: errorA
  C9:05: errorB
  [float]
  7FA00000: none
  [register]
  HR:S1:100 F temperature
EOS
d2 = t_write('ht2.def', "\xEF\xBB\xBF[format]\r\nC8: WW=x,y   # two\r\nc8: W=x W\r\n")
ht_d = ->(hex, more = '') { ht_x(hex, "-c #{d1} #{more}").map { |l| l.sub(/: [0-9A-F]+\z/, '').sub(/.*? len \d+ ?/, '') } }
ask  = ->(d) { ht_frame("0283C9#{sprintf('%02X', d.size / 2)}#{d}") }
ans  = ->(d, s = '0000') { ht_frame("0683C9#{sprintf('%02X', d.size / 2 + 2)}#{s}#{d}") }
test('-c: names, unit, divided; the format of the request data', ['data index=1', 'status 0000 data level=23.5 unit=unitA load=12.5']) { ht_d.call(ask.call('01') + ans.call('41BC000007007D')) }
test('-c: class and unit, bits, date, packed text, 3 bytes', ['data 02', 'status 0000 data D0=0x02 unit=unitB flags=0x81 (flagA, bit 0) date=2026-12-31 tag="AB1" time=2.5']) { ht_d.call(ask.call('02') + ans.call('02078' + '11F0C7E' + '042C60' + '000050')) }
test('-c: another request data: the shorter key', ['data 03', 'status 0000 data a=4 D1=5']) { ht_d.call(ask.call('03') + ans.call('0405')) }
test('-c: a response without its request: hex', ['status 0000 data 0405']) { ht_d.call(ans.call('0405')) }
test('-c: a burst: the key with the command only', ['status 0000 data a=4 D1=5']) { ht_d.call(ht_frame('01C3C90400000405')) }
test('-c: data too short and too long', ['status 0000 data D0=0102', 'status 0000 data D0=1 D4=AABB']) { ht_d.call(ht_frame('0683C80400000102') + ht_frame('0683C80800003F800000AABB')) }
test('-c: a name for a float, NaN and infinite', ['status 0000 data D0=none', 'status 0000 data D0=NaN', 'status 0000 data D0=-Infinity']) { %w[7FA00000 7FC00000 FF800000].flat_map { |v| ht_d.call(ht_frame("0683C8060000#{v}")) } }
test('-c: names for the status; those of a command first', ['status 0581 (errorB, flagA, bit 0)', 'status 0500 (errorA)']) { ht_d.call(ans.call('', '0581') + ht_frame('0683C8020500')) }
test('-c: unknown unit, an unknown command', ['data index=1', 'status 0000 data level=1 unit=0x45 (unknown)', 'status 0000 data 11']) { ht_d.call(ask.call('01') + ans.call('3F80000045') + ht_frame('0683070300' + '0011')) }
test('-c two times: the later line wins, UTF-8 mark and CR', ['status 0000 data x=1 D2=2']) { ht_d.call(ht_frame('0683C806000000010002'), "-c #{d2}") }
test('-c: a damaged frame stays hex', /^CHECK error \(response\) .* status 0000 data 3F800000 check /) { ht_x(ht_frame('0683C80600003F800000')[0...-2] + '00', "-c #{d1}")[0] }
test('-c: decode reads its own output', true) { o = t_ekit("hart decode -c #{d1} -x #{ask.call('01') + ans.call('41BC000007007D')}")[0]; t_ekit("hart decode -c #{d1} #{t_write('ht4.log', o)}")[0] == o }
test('check: what is in the file', ["ok: 4 formats, unit 2, status 1, response 2, float 1\n", 0]) { t_ekit("hart check #{d1}") }
bad = ['x', '[format]', 'C8 F', 'C8: F / b / b', 'C8: %h5', 'C8: %A4', 'C8: F/2', 'C8: W/0', 'C8: b=a,b', 'C8: x', 'C8: =x', 'C8: W W', '[unit]', '7: a', '[status]', '8: a', '[float]', '7FA0: a', '[other]']
test('check: each bad line', ->(r) { r[1] == 1 && r[0].scan(/^\S*ht3\.def:(\d+): /).flatten.map { |n| n.to_i } == (1..19).to_a - [2, 12, 13, 15, 17] }) { t_ekit("hart check #{t_write('ht3.def', bad.join("\n"))}") }
test('-c: an error in the file: status 1', ->(r) { r[1] == 1 && r[0] =~ /error: \S*ht3\.def:1: / }) { t_ekit("hart decode -c #{t_work('ht3.def')} -x #{req}") }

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

test('no command: status 1', ->(r) { r[1] == 1 && r[0].include?('error: mon, decode or check') }) { t_ekit('hart') }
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
