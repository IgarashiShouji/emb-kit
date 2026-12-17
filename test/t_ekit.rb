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
