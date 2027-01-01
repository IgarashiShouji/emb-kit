# examples/modbus_monitor.rb (#28): the register definitions (-d, -f) on a log of frames (-r)

t_group('modbus')

MB = 'examples/modbus_monitor.rb'

def mb_frame(hex)
  hex + BinEdit.new(hex).crc16
end

def mb_run(args)
  t_ekit("run #{MB} #{args}")
end

# slave 1, holding registers 100-113: float 21.0, float -1.25 (swap), uint32 100002,
# double 0.1 (swap: 4 3 2 1), uint64 0x0102030405060708 (swap2: 2 1 4 3)
wide = '41A80000' + '0000BFA0' + '000186A2' + '999A999999993FB9' + '0304010207080506'
frames = [
  mb_frame('01030064000E'), mb_frame('01031C' + wide),
  mb_frame('010300650002'), mb_frame('010304' + wide[4, 8]),           # 101-102: the middle of two values
  mb_frame('020400000003'), mb_frame('020406' + '0001FFFE0102'),     # slave 2, input registers 0-2
  mb_frame('0106006E1234'), mb_frame('0106006E1234'),                 # FC06 to 110: a part of a value
  mb_frame('01100068000204' + 'BFF00000'), mb_frame('011000680002')   # FC16: 104-105 (uint32)
]
log = t_write('mb-frames.log', frames.map { |f| "2026/12/24 10:00:00.000 x: #{f}" }.join("\n") + "\n")
defs = t_write('mb-regs.txt', <<~'EOS')
  # a definition file
  [register]
  HR:S1:100  F  temperature
  HR:S1:102  F  offset  swap      # a comment
  HR:S1:104  D  counter
  HR:S1:106  V  total   swap
  HR:S1:110  Q  serial  swap2
  IR:0       WSbb  a, b, c, d
  [hart]
  HR:0  ZZ  not read: another section
EOS

out = mb_run("-r #{log} -d #{defs}")
test('-r -d: status 0', 0) { out[1] }
test('float (F)', /^    100-101 temperature: 21 \(F\)$/) { out[0] }
test('float, the registers swapped (F swap)', /^    102-103 offset: -1.25 \(F swap\)$/) { out[0] }
test('uint32 (D)', /^    104-105 counter: 100002 \(D\)$/) { out[0] }
test('double, 4 registers reversed (V swap)', /^    106-109 total: 0.1 \(V swap\)$/) { out[0] }
test('uint64, the pairs swapped (Q swap2)', /^    110-113 serial: 72623859790382856 \(Q swap2\)$/) { out[0] }
test('read from the middle of a value: hex only', ->(r) { r =~ /^  S1 101 \.\. 102 \(2\): 0000 0000\n  [^ ]/ }) { out[0] }
test('a definition without a slave: every slave', /^    0 a: 1 \(W\)$/) { out[0] }
test('S int16, b b in one register', ->(r) { r.include?("    1 b: -2 (S)\n    2 c=1, d=2 (bb)\n") }) { out[0] }
test('FC06 to a part of a value: hex', /^  S1 110 \.\. 110 \(1\): 1234\n/) { out[0] }
test('FC16 written: the value', /^  S1 104 \.\. 105 \(2\): BFF0 0000\n    104-105 counter: 3220176896 \(D\)$/) { out[0] }
test('another [section]: not read', ->(r) { !r.include?('ZZ') && r[1] == 0 }) { [out[0], out[1]] }

# -f after -d (in double quotes: cmd.exe on Windows does not take single quotes): a later line wins where they overlap; the slave; a name in UTF-8
out = mb_run("-r #{log} -d #{defs} -f \"HR:102 F 温度 swap2\" -f \"IR:S2:1 S\"")
test('-f: a later line wins (swap2 of 32 bit: swap)', ->(r) { r.include?('    102-103 温度: -1.25 (F swap2)') && !r.include?('offset') }) { out[0] }
test('-f: the other lines stay', ->(r) { r.include?('100-101 temperature: 21') && r.include?('104-105 counter') }) { out[0] }
test('-f IR:S2:1: slave 2', /^    1 -2 \(S\)$/) { out[0] }

# -c with -r: the first frames only; -l: the values under the frame, not read again by -r
out = mb_run("-r #{log} -d #{defs} -c 2")
test('-c 2: the first 2 frames', ->(r) { r.include?('100-101 temperature') && !r.include?('101 .. 102') }) { out[0] }
File.delete(t_work('mb-out.log')) if File.exist?(t_work('mb-out.log'))
out = mb_run("-r #{log} -d #{defs} -l #{t_work('mb-out.log')}")
logged = File.exist?(t_work('mb-out.log')) ? File.open(t_work('mb-out.log')) { |f| f.read } : ''
test('-l: the frame, then its values', ->(r) { r =~ /response FC03: 01031C41A8[0-9A-F]+\n    100-101 temperature: 21  102-103 offset: -1.25  104-105 counter: 100002  106-109 total: 0.1  110-113 serial: 72623859790382856\n/ }) { logged }
test('-l: write FC06 and FC16', ->(r) { r =~ /write    FC06: 0106006E1234/ && r =~ /write    FC10: .*\n    104-105 counter: 3220176896\n/ }) { logged }
out2 = mb_run("-r #{t_work('mb-out.log')} -d #{defs}")
test('-r a log of -l: the same ranges', true) { out2[0] == out[0] }

# a text that is not UTF-8 (an error ended the monitor), a uint64 from 2 ** 63 on (it was not exact)
raw = t_write('mb-raw.log', [mb_frame('010300000006'), mb_frame('01030C' + 'C1A84100' + 'FFFFFFFFFFFFFFFE')].join("\n") + "\n")
out = mb_run("-r #{raw} -f \"HR:0 a4 text\" -f \"HR:2 Q big\"")
test('a4: not UTF-8', /^    0-1 text: "\.\.A" \(a4\)$/) { out[0] }
test('Q: 2 ** 64 - 2', /^    2-5 big: 18446744073709551614 \(Q\)$/) { out[0] }

# the response 1 joined with the request 2 (a CRC error): the response 2 has as many registers, but is not that of the request 1 (#37)
mix = t_write('mb-mix.log', [mb_frame('010300640001'), mb_frame('0103020001') + mb_frame('010300C80001'), mb_frame('0103020009'),
                             mb_frame('010300640001'), mb_frame('0103020002'), mb_frame('0103020003')].join("\n") + "\n")
File.delete(t_work('mb-mix.out')) if File.exist?(t_work('mb-mix.out'))
out = mb_run("-r #{mix} -l #{t_work('mb-mix.out')}")
logged = File.open(t_work('mb-mix.out')) { |f| f.read }
test('a response after a joined frame: not of the request before it', ->(r) { !r[0].include?('0009') && r[1].include?('100 .. 100 (1): 0002') }) { [mb_run("-r #{mix} -c 3")[0], out[0]] }
test('it is still a response; one without a request is not', %w[request CRC response request response unknown]) { logged.scan(/(request|CRC|response|unknown)/).flatten }

# errors: the file and the line
bad = t_write('mb-bad.txt', "HR:0 F\nHR:x F\n")
test('bad address: file:line, status 1', ->(r) { r[1] == 1 && r[0].include?("#{bad}:2: the register") }) { mb_run("-r #{log} -d #{bad}") }
test('b alone: not a whole register', ->(r) { r[1] == 1 && r[0].include?('-f HR:0 Fb: the format: b is not a whole register') }) { mb_run("-r #{log} -f \"HR:0 Fb\"") }
test('a bad letter', ->(r) { r[1] == 1 && r[0].include?('the format: letters of bin2format') }) { mb_run("-r #{log} -f \"HR:0 FX\"") }
test('no such file: status 1', ->(r) { r[1] == 1 }) { mb_run("-r #{log} -d #{t_work('mb-none.txt')}") }
test('no PORT and no -r: usage', ->(r) { r[1] == 1 && r[0].include?('usage: ekit run modbus_monitor.rb') }) { mb_run('-c 1') }

# publishing for the web page and for --view (#31; Linux: a Raspberry Pi as a monitor)
if Dir.exist?('/proc/self')
  dir = t_work('mb-run')
  Dir.mkdir(dir) unless Dir.exist?(dir)
  Dir.entries(dir).each { |n| File.delete("#{dir}/#{n}") unless n =~ /\A\.\.?\z/ }
  out  = mb_run("-r #{log} -d #{defs}")
  out2 = mb_run("-r #{log} -d #{defs} -p #{dir}")
  test('-p: the same output', true) { out == out2 }
  file = Dir.entries(dir).find { |n| n =~ /mb-frames/ }
  test('-p: NAME.json and index.json, no temporary file', ->(r) { r.size == 2 && r.include?('index.json') }) { Dir.entries(dir).reject { |n| n =~ /\A\.\.?\z/ } }
  json = File.open("#{dir}/#{file}") { |f| f.read }
  test('-p: a range (kind, slave, start, count, time, written, values, changed)', /^\["ir",2,0,3,"[0-9:.]+",0,"0001FFFE0102",""\],$/) { json }
  test('-p: the last frame', /^\[10,"[^"]+","response FC10","011000680002[0-9A-F]{4}",\d+\.\d{6}\]\n\]\}$/) { json }
  # issue #32: --rec: all the frames in files of a minute
  2.times { mb_run("-r #{log} -p #{dir} --rec 5") }
  rec  = "#{dir}/rec"
  list = File.open("#{rec}/#{file}") { |f| f.read }
  test('--rec: the list of the files', /\A\{"version":1,"minutes":5,"files":\[\d+(,\d+)?\]\}\n\z/) { list }
  secs = list[/\[.*\]/].delete('[]').split(',')
  text = secs.map { |s| File.open("#{rec}/#{file[0...-5]}.#{s}.jsonl") { |f| f.read } }.join
  test('--rec: two runs: both kept, each with its start', [2, 2, 2]) { [/^\{"pid":\d+,"start":\d+,"setting":"[^"]*"\}$/, /^\[1,/, /^\[10,"[^"]+","response FC10","[0-9A-F]+",\d+\.\d{6}\]$/].map { |r| text.split("\n").select { |l| l =~ r }.size } }
  old  = "#{rec}/#{file[0...-5]}.#{secs[0].to_i - 600}.jsonl"
  File.open(old, 'w') { |f| f.write("x\n") }
  mb_run("-r #{log} -p #{dir} --rec 5")
  test('--rec: a file past the time is deleted', false) { File.exist?(old) }
  test('--rec: not a number: usage', ->(r) { r[1] == 1 && r[0].start_with?('usage') }) { mb_run("-r #{log} -p #{dir} --rec x") }
  Dir.entries(rec).each { |n| File.delete("#{rec}/#{n}") unless n =~ /\A\.\.?\z/ }
  Dir.delete(rec)
  # another protocol: nothing is decoded
  Dir.mkdir("#{dir}/raw") unless Dir.exist?("#{dir}/raw")
  mb_run("-r #{log} -d #{defs} -p #{dir}/raw --raw")
  raw = File.open("#{dir}/raw/#{file}") { |f| f.read }
  test('--raw: the protocol, no ranges', /"protocol":"unknown","pid":.*"count":\{"frames":10,"request":0,"response":0,"write":0,"exception":0,"crc":0,"other":10\},\n"ranges":\[\s*\]/) { raw }
  test('--raw: the same frames, kind data', true) { [raw, json].map { |j| j.scan(/^\[\d+,"[^"]+","[^"]+","([0-9A-F]+)",/) }.uniq.size == 1 && raw.scan('"data"').size == 10 }
  test('--raw: --view', ->(r) { r[1] == 0 && r[0].start_with?('VIEW (stopped)') }) { mb_run("--view -c 1 #{log} -p #{dir}/raw") }
  Dir.entries("#{dir}/raw").each { |n| File.delete("#{dir}/raw/#{n}") unless n =~ /\A\.\.?\z/ }
  Dir.delete("#{dir}/raw")
  view = mb_run("--view -c 1 #{log} -d #{defs} -p #{dir}")
  test('--view: the writer has ended', ->(r) { r[1] == 0 && r[0].start_with?('VIEW (stopped)') }) { view }
  json = json.sub(/"pid":\d+/, "\"pid\":#{Process.pid}").sub(/"epoch":\d+/, "\"epoch\":#{Time.now.to_i}")
  File.open("#{dir}/#{file}", 'w') { |f| f.write(json) }
  view = mb_run("--view -c 1 #{log},9600,none -d #{defs} -p #{dir}")
  test('--view: the writer runs, a setting that is not in use', ->(r) { r.start_with?("VIEW (ekit #{Process.pid})") && r.include?('(not in use: 9600)') }) { view[0] }
  test('--view: the same ranges and values', true) { view[0].split("\n")[1..-1] == out[0].split("\n") }
  test('--view: no data: status 1', ->(r) { r[1] == 1 && r[0].include?('no monitor is running') }) { mb_run("--view -c 1 /dev/ttyNONE9 -p #{dir}") }
  test('--service without the directory: status 1', ->(r) { r[1] == 1 && r[0].include?('no such directory') }) { mb_run("--service /dev/ttyNONE9 -p #{dir}/none") }
end
