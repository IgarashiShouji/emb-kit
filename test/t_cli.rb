# the old smon command line (ekit called as smon, started as a child process)

t_group('smon')

test('-v', /\Asmon Revision [0-9.]+\n *mruby Revision/) { t_smon('-v')[0] }
test('-h', /smon\.exe \[Options\]/) { t_smon('-h')[0] }
test('--help-misc', ->(o) { o.include?('smon Revision') && o.split("\n").size > 100 }) { t_smon('--help-misc')[0] }
test('-c (CRC16 MODBUS)', "840A: 010300000001\n") { t_smon('-c 010300000001')[0] }
test('--crc8', "BB: 0102\n") { t_smon('--crc8 0102')[0] }
test('-s (XOR)', "00: 010203\n") { t_smon('-s 010203')[0] }
test('-s ~: (sum)', "FA: 010203\n") { t_smon('-s "~:010203"')[0] }     # quoted: sh expands ~
test('-F (float BE)', "1.000000: 3F800000\n") { t_smon('-F 3F800000')[0] }
test('-f (float LE)', "1.000000: 0000803F\n") { t_smon('-f 0000803F')[0] }
test('-3 (QR SVG)', /\A<\?xml.*<svg .*<\/svg>/m) { t_smon('-3 text')[0] }
test('unknown option: status 1', ->(r) { r[1] == 1 && r[0].include?('unrecognised option') }) { t_smon('--no-such-option') }

# binary editor: data/bin-edit.txt is given as the standard input
redirect = $t_windows ? 'data\\bin-edit.txt' : 'data/bin-edit.txt'
expect   = File.open('data/bin-edit.expect') { |f| f.read }.gsub("\r\n", "\n")
test('-2 (binary editor)', expect) { t_smon("-2 < #{redirect}")[0] }

# scripts: error messages and the exit status
t_write('ok.rb',     "puts 'hello'\n")
t_write('exit3.rb',  "puts 'a'\nexit 3\nputs 'b'\n")
t_write('raise.rb',  "def f\n  raise ArgumentError, 'bad value'\nend\nf\n")
t_write('syntax.rb', "puts 'a'\nif\n")
t_write('lib.rb',    "def helper(x)\n  x.no_such_method\nend\n")
t_write('main.rb',   "puts 'start'\nhelper(1)\n")
test('-m: run', ["hello\n", 0]) { t_smon("-m #{t_work('ok.rb')}") }
test('-m: exit status', ["a\n", 3]) { t_smon("-m #{t_work('exit3.rb')}") }
test('-m: error with file:line', ->(r) { r[1] == 1 && r[0] =~ /raise\.rb:2.*bad value \(ArgumentError\)/ }) { t_smon("-m #{t_work('raise.rb')}") }
test('-m: syntax error with file:line', ->(r) { r[1] == 1 && r[0] =~ /syntax\.rb:2/ }) { t_smon("-m #{t_work('syntax.rb')}") }
test('-m: several files', ->(r) { r[1] == 1 && r[0] =~ /\Astart\n.*main\.rb:2.*lib\.rb:2/m }) { t_smon("-m #{t_work('lib.rb')},#{t_work('main.rb')}") }
test('-m: missing file', ->(r) { r[1] == 1 && r[0].include?('file open error') }) { t_smon("-m #{t_work('no-such-file.rb')}") }
null = $t_windows ? 'NUL' : '/dev/null'
test("-m: output to #{null}", ["", 0]) { t_smon("-m #{t_work('ok.rb')} > #{null}") }
