# ekit sub commands (ekit is started as a child process)

t_group('ekit')

test('no sub command: help, status 1', ->(r) { r[1] == 1 && r[0].include?('sub commands:') }) { t_ekit('') }
test('help', ->(r) { r[1] == 0 && %w[mon send edit ports crc qr run test version help].all? { |c| r[0] =~ /^  #{c} / } }) { t_ekit('help') }
test('-h', ->(r) { r[1] == 0 && r[0].include?('sub commands:') }) { t_ekit('-h') }
test('help SUBCOMMAND', ->(r) { r[1] == 0 && r[0].include?('usage: ekit crc') && r[0].include?('--type') }) { t_ekit('help crc') }
test('SUBCOMMAND -h', ->(r) { r[1] == 0 && r[0].include?('usage: ekit mon') && r[0].include?('--timer3') }) { t_ekit('mon -h') }
test('help misc', ->(r) { r[1] == 0 && r[0].split("\n").size > 100 }) { t_ekit('help misc') }
test('unknown sub command: status 1', ->(r) { r[1] == 1 && r[0].include?('unknown sub command: foo') }) { t_ekit('foo') }
test('version', /\Aekit Revision [0-9.]+\n *mruby Revision/) { t_ekit('version')[0] }
test('-v', /\Aekit Revision [0-9.]+\n/) { t_ekit('-v')[0] }
test('comlist: the same as ports', ->(r) { r[0][1] == 0 && r[0] == r[1] }) { [t_ekit('comlist'), t_ekit('ports')] }
# issue #21: I2C buses and SPI devices (Linux; nothing is added on Windows)
test('ports -a: the serial ports, then i2c: and spi:', ->(r) { r[0][1] == 0 && r[1][1] == 0 && r[1][0].start_with?(r[0][0]) && r[1][0][r[0][0].size..-1].split("\n").all? { |l| l =~ /\A(i2c|spi):/ } }) { [t_ekit('ports'), t_ekit('ports -a')] }
test('ports --i2c: i2c:BUS[: NAME]', ->(r) { r[1] == 0 && r[0].split("\n").all? { |l| l =~ /\Ai2c:\d+(: .*)?\z/ } }) { t_ekit('ports --i2c') }
test('ports --spi: spi:BUS.CS', ->(r) { r[1] == 0 && r[0].split("\n").all? { |l| l =~ /\Aspi:\d+\.\d+\z/ } }) { t_ekit('ports --spi') }
test('ports --i2c --spi: both', ->(r) { r[0][1] == 0 && r[0][0] == r[1][0] + r[2][0] }) { [t_ekit('ports --i2c --spi'), t_ekit('ports --i2c'), t_ekit('ports --spi')] }
# issue #23: --open-list: "*" (in use, Linux: with the processes) or " " in front of the same lines
t_unmark = ->(l) { l[0] == '*' ? l[1..-1].sub(/ \([^()]* \d+(, [^()]* \d+)*\)\z/, '') : l[1..-1] }
test('ports --open-list: the same ports with * or a space', ->(r) { r[1][1] == 0 && r[1][0].split("\n").all? { |l| l =~ /\A[* ]/ } && r[1][0].split("\n").map { |l| t_unmark.(l) } == r[0][0].split("\n") }) { [t_ekit('ports'), t_ekit('ports --open-list')] }
test('ports -a --open-list REGEX: filtered before the mark', ->(r) { r[1][1] == 0 && r[1][0].split("\n").map { |l| t_unmark.(l) } == r[0][0].split("\n") }) { [t_ekit('ports -a .'), t_ekit('ports -a --open-list .')] }
test('help: aliases', ->(r) { r =~ /^  mon .*\(also: monitor\)$/ && r =~ /^  ports .*\(also: comlist\)$/ }) { t_ekit('help')[0] }
test('license: MIT and the third party licenses', ->(r) { r[1] == 0 && r[0] =~ /\AMIT License\n\nCopyright \(c\) 2018-[0-9]+ Shouji Igarashi\n/ && %w[mruby OpenXLSX pugixml miniz QR LZ4 Monocypher libgit2].all? { |s| r[0] =~ /^#{s}/ } }) { t_ekit('license') }
test('license -t: only the third party licenses', ->(r) { r[1] == 0 && r[0] =~ /\AThird-party software in ekit\n/ && !r[0].include?('Shouji Igarashi\n') }) { t_ekit('license -t') }
test('test -l: the self test in the binary', ->(r) { r[1] == 0 && r[0] =~ /^run\.rb / && r[0] =~ /^t_ekit\.rb / && r[0] =~ /^data\// }) { t_ekit('test -l') }
test('test -x DIR: write the scripts', ->(r) { r[1] == 0 && File.exist?(t_work('x/run.rb')) && File.exist?(t_work('x/data/bin-edit.txt')) }) { t_ekit("test -x #{t_work('x')}") }
test('called as smon: old command line', /\Asmon Revision/) { t_smon('-v')[0] }

# check codes: the same values as smon -c / --crc8 / -s
test('crc (MODBUS CRC16)', "840A: 010300000001\n") { t_ekit('crc 010300000001')[0] }
test('crc: several data', /\A840A: 010300000001\n[0-9A-F]{4}: 0102\n\z/) { t_ekit('crc 010300000001 0102')[0] }
test('crc -t crc8', "BB: 0102\n") { t_ekit('crc -t crc8 0102')[0] }
test('crc -t crc32', /\A[0-9A-F]{8}: 0102\n\z/) { t_ekit('crc -t crc32 0102')[0] }
test('crc -t sum', "FA: 010203\n") { t_ekit('crc -t sum 010203')[0] }
test('crc -t xsum', "00: 010203\n") { t_ekit('crc -t xsum 010203')[0] }
test('crc -t unknown: status 1', ->(r) { r[1] == 1 && r[0].include?('unknown type') }) { t_ekit('crc -t md5 0102') }
test('crc without data: status 1', ->(r) { r[1] == 1 && r[0].include?('usage:') }) { t_ekit('crc') }

test('qr', /\A<\?xml.*<svg .*<\/svg>/m) { t_ekit('qr text')[0] }
test('ports', ->(r) { r[1] == 0 }) { t_ekit('ports') }
test('ports --pipe', ->(r) { r[1] == 0 }) { t_ekit('ports --pipe') }
test('mon without port: status 1', ->(r) { r[1] == 1 && r[0].include?('no serial port') }) { t_ekit('mon') }
test('send without port: status 1', ->(r) { r[1] == 1 && r[0].include?('no serial port') }) { t_ekit('send') }

# binary editor: the same as smon -2
redirect = $t_windows ? 'data\\bin-edit.txt' : 'data/bin-edit.txt'
expect   = File.open('data/bin-edit.expect') { |f| f.read }.gsub("\r\n", "\n")
test('edit', expect) { t_ekit("edit < #{redirect}")[0] }

# run: the options after the script go to the script
t_write('ok.rb',     "puts 'hello'\n")
t_write('raise.rb',  "def f\n  raise ArgumentError, 'bad value'\nend\nf\n")
t_write('lib.rb',    "def helper(x)\n  x.no_such_method\nend\n")
t_write('main.rb',   "puts 'start'\nhelper(1)\n")
t_write('args.rb', "p Core.args\nexit(Core.args.size)\n")
test('run', ["hello\n", 0]) { t_ekit("run #{t_work('ok.rb')}") }
test('run: arguments and options for the script', [%Q(["a", "-x", "--long", "b"]\n), 4]) { t_ekit("run #{t_work('args.rb')} a -x --long b") }
test('run: options of run before the script', [%Q(["c"]\n), 1]) { t_ekit("run -g 20 #{t_work('args.rb')} c") }
test('run: error with file:line', ->(r) { r[1] == 1 && r[0] =~ /raise\.rb:2.*bad value \(ArgumentError\)/ }) { t_ekit("run #{t_work('raise.rb')}") }
test('run: several files', ->(r) { r[1] == 1 && r[0] =~ /\Astart\n.*main\.rb:2.*lib\.rb:2/m }) { t_ekit("run #{t_work('lib.rb')},#{t_work('main.rb')}") }
test('run without script: status 1', ->(r) { r[1] == 1 && r[0].include?('no script') }) { t_ekit('run') }

# pack: scripts in one LZ4 file, run in the order of the names
['pk', 'pk/lib'].each { |d| Dir.mkdir(t_work(d)) unless File.exist?(t_work(d)) }
t_write('pk/main.rb',   "puts \"main \#{helper} \#{Core.args.inspect}\"\nexit(2)\n")
t_write('pk/lib/a.rb',  "def helper; 'lib'; end\n")
t_write('pk/00_top.rb', "puts 'top'\n")
t_write('pk/note.txt',  "not a script\n")
t_write('pk/zz.rb',     "puts 'not reached'\n")
test('pack DIR', ->(r) { r[1] == 0 && r[0].include?('5 files (4 scripts)') }) { t_ekit("pack #{t_work('pk.lz4')} #{t_work('pk')}") }
test('pack -l: sorted names, sizes', /\A00_top\.rb  \d+\nlib\/a\.rb  \d+\nmain\.rb  \d+\nnote\.txt  \d+  \(not run\)\nzz\.rb  \d+\n\z/) { t_ekit("pack -l #{t_work('pk.lz4')}")[0] }
test('run PACK: .rb files in the order of the names, ARGS', ["top\nmain lib [\"a\", \"-b\"]\n", 2]) { t_ekit("run #{t_work('pk.lz4')} a -b") }
test('run FILE,PACK', ["hello\ntop\nmain lib []\n", 2]) { t_ekit("run #{t_work('ok.rb')},#{t_work('pk.lz4')}") }
test('smon -m PACK', ["top\nmain lib []\n", 2]) { t_smon("-m #{t_work('pk.lz4')}") }
t_write('pk2.rb', "def f\n  raise ArgumentError, 'bad value'\nend\nf\n")
t_ekit("pack #{t_work('pk2.lz4')} #{t_work('pk2.rb')}")
test('run PACK: error with PACK:file:line', ->(r) { r[1] == 1 && r[0] =~ /pk2\.lz4:.*pk2\.rb:2.*bad value/ }) { t_ekit("run #{t_work('pk2.lz4')}") }
test('pack -x DIR', ->(r) { r[1] == 0 && File.exist?(t_work('pkx/lib/a.rb')) && File.exist?(t_work('pkx/note.txt')) }) { t_ekit("pack -x #{t_work('pkx')} #{t_work('pk.lz4')}") }
test('pack: PACK must end with .lz4', ->(r) { r[1] == 1 && r[0].include?('ends with .lz4') }) { t_ekit("pack #{t_work('pk.bin')} #{t_work('pk')}") }
test('run: not a pack', ->(r) { r[1] == 1 && r[0].include?('not a script pack') }) { t_ekit("run #{t_write('fake.lz4', 'puts 1')}") }
test('pack -h: how to pack', ->(r) { r[1] == 0 && r[0].include?('ekit run app.lz4') }) { t_ekit('pack -h') }

# encrypted pack (#8): Monocypher, XChaCha20-Poly1305 with a key of Argon2id of the password
t_key_saved = ENV['EKIT_PACK_KEY']
ENV.delete('EKIT_PACK_KEY')
t_nul = $t_windows ? 'NUL' : '/dev/null'      # stdin not a terminal: no password prompt
t_read_bin = ->(name) { File.open(t_work(name), 'rb') { |f| f.read } }
test('pack -k: encrypted', ->(r) { r[1] == 0 && r[0].include?('5 files (4 scripts)') && r[0].include?(', encrypted') }) { t_ekit("pack -k ekit-test-key #{t_work('pke.lz4')} #{t_work('pk')}") }
test('pack -k: no name nor source in the file', true) { d = t_read_bin.call('pke.lz4'); d[0, 4] == 'EKP2' && !d.include?('helper') && !d.include?('main.rb') && !d.include?('top') }
test('pack -k: another salt each time', true) { t_ekit("pack -k ekit-test-key #{t_work('pke2.lz4')} #{t_work('pk')}"); t_read_bin.call('pke.lz4') != t_read_bin.call('pke2.lz4') }
test('run -k PACK: the same as the plain pack', ["top\nmain lib [\"a\", \"-b\"]\n", 2]) { t_ekit("run -k ekit-test-key #{t_work('pke.lz4')} a -b") }
test('run PACK: the password of EKIT_PACK_KEY', ["top\nmain lib []\n", 2]) do
  ENV['EKIT_PACK_KEY'] = 'ekit-test-key'
  r = t_ekit("run #{t_work('pke.lz4')}")
  ENV.delete('EKIT_PACK_KEY')
  r
end
test('smon -m PACK: the password of EKIT_PACK_KEY', ["top\nmain lib []\n", 2]) do
  ENV['EKIT_PACK_KEY'] = 'ekit-test-key'
  r = t_smon("-m #{t_work('pke.lz4')}")
  ENV.delete('EKIT_PACK_KEY')
  r
end
test('run -k: -k before EKIT_PACK_KEY', ["top\nmain lib []\n", 2]) do
  ENV['EKIT_PACK_KEY'] = 'wrong-key'
  r = t_ekit("run -k ekit-test-key #{t_work('pke.lz4')}")
  ENV.delete('EKIT_PACK_KEY')
  r
end
test('run -k: wrong password: status 1', ->(r) { r[1] == 1 && r[0].include?('wrong password') && !r[0].include?('top') }) { t_ekit("run -k wrong-key #{t_work('pke.lz4')}") }
test('run -k: a changed byte: status 1', ->(r) { r[1] == 1 && r[0].include?('wrong password, or the file is broken') }) do
  d = t_read_bin.call('pke.lz4')
  d.setbyte(d.bytesize - 1, d.getbyte(d.bytesize - 1) ^ 1)
  File.open(t_work('pke-bad.lz4'), 'wb') { |f| f.write(d) }
  t_ekit("run -k ekit-test-key #{t_work('pke-bad.lz4')}")
end
test('run -k: a changed header: status 1', ->(r) { r[1] == 1 && r[0].include?('wrong password, or the file is broken') }) do
  d = t_read_bin.call('pke.lz4')
  d.setbyte(30, d.getbyte(30) ^ 1)          # in the salt
  File.open(t_work('pke-bad2.lz4'), 'wb') { |f| f.write(d) }
  t_ekit("run -k ekit-test-key #{t_work('pke-bad2.lz4')}")
end
test('run: no password and no terminal: status 1', ->(r) { r[1] == 1 && r[0].include?('no password') }) { t_ekit("run #{t_work('pke.lz4')} < #{t_nul}") }
test('pack -l -k: the list', /\A00_top\.rb  \d+\nlib\/a\.rb  \d+\nmain\.rb  \d+\nnote\.txt  \d+  \(not run\)\nzz\.rb  \d+\n\z/) { t_ekit("pack -l -k ekit-test-key #{t_work('pke.lz4')}")[0] }
test('pack -x -k DIR: the files', true) do
  t_ekit("pack -x #{t_work('pkex')} -k ekit-test-key #{t_work('pke.lz4')}")
  File.exist?(t_work('pkex/lib/a.rb')) && File.open(t_work('pkex/main.rb')) { |f| f.read } == File.open(t_work('pk/main.rb')) { |f| f.read }
end
test('pack -l: wrong password: status 1', ->(r) { r[1] == 1 && r[0].include?('wrong password') }) { t_ekit("pack -l -k wrong-key #{t_work('pke.lz4')}") }
test('pack -e: the password of EKIT_PACK_KEY', ["top\nmain lib []\n", 2]) do
  ENV['EKIT_PACK_KEY'] = 'ekit-test-key2'
  t_ekit("pack -e #{t_work('pke3.lz4')} #{t_work('pk')}")
  ENV.delete('EKIT_PACK_KEY')
  t_ekit("run -k ekit-test-key2 #{t_work('pke3.lz4')}")
end
test('pack -e: no password and no terminal: status 1', ->(r) { r[1] == 1 && r[0].include?('no password') }) { t_ekit("pack -e #{t_work('pke4.lz4')} #{t_work('pk')} < #{t_nul}") }
test('pack without -k / -e: not encrypted, also with EKIT_PACK_KEY', true) do
  ENV['EKIT_PACK_KEY'] = 'ekit-test-key'
  r = t_ekit("pack #{t_work('pkp.lz4')} #{t_work('pk')}")
  ENV.delete('EKIT_PACK_KEY')
  r[1] == 0 && !r[0].include?('encrypted') && t_read_bin.call('pkp.lz4')[0, 4] == 'EKP1'
end
test('run -k PACK: a plain pack runs (-k not used)', ["top\nmain lib []\n", 2]) { t_ekit("run -k ekit-test-key #{t_work('pk.lz4')}") }
test('run PACK: a plain pack needs no password (no terminal)', ["top\nmain lib []\n", 2]) { t_ekit("run #{t_work('pk.lz4')} < #{t_nul}") }
ENV['EKIT_PACK_KEY'] = t_key_saved if t_key_saved

# issue #7: the times in ms with a decimal (0.1 ms steps)
t_write('gapopt.rb', "p Core.opts['gap']\n")
test('run -g 1.2: 0.1 ms steps (Core.opts: a Float)', ["1.2\n", 0]) { t_ekit("run -g 1.2 #{t_work('gapopt.rb')}") }
test('run -g 30: an Integer as before', ["30\n", 0]) { t_ekit("run -g 30 #{t_work('gapopt.rb')}") }
test('run -g 1.25: rounded to 0.1 ms', ["1.3\n", 0]) { t_ekit("run -g 1.25 #{t_work('gapopt.rb')}") }
test('run -g x: status 1', ->(r) { r[1] == 1 && r[0].include?('not a time in ms') }) { t_ekit("run -g x #{t_work('gapopt.rb')}") }
