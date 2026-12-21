# ekit conv / csv / bin / hex2bin (bin2format of MyUtilities)
# The expected values are the output of bin2format 0.08.05 (MyUtilities).

t_group('b2f')

w = ->(name) { $t_windows ? t_work(name).gsub('/', '\\') : t_work(name) }
q = ->(arg) { $t_windows ? %Q("#{arg}") : "'#{arg}'" }      # sh expands $1 in "..."

# conv: hex data -> values
test('conv -x F (big endian float)', "1.0000000\n") { t_ekit('conv -x 3F800000 F')[0] }
test('conv -d -x f (dump, little endian float)', "0000803F, 1.0000000\n") { t_ekit('conv -d -x 0000803F f')[0] }
test('conv Wh2', "1, 0102\n") { t_ekit('conv -x 00010102 Wh2')[0] }
test('conv wH2', "256, 0201\n") { t_ekit('conv -x 00010102 wH2')[0] }
test('conv V (double)', "3.1415926535897931\n") { t_ekit('conv -x 400921FB54442D18 V')[0] }
test('conv jq (64 bit)', "-1, 18446744073709551615\n") { t_ekit('conv -x FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF jq')[0] }
test('conv -d J (64 bit big endian)', "0102030405060708, 72623859790382856\n") { t_ekit('conv -d -x 0102030405060708 J')[0] }
test('conv: bytes after the end of the data are 0', "1\n") { t_ekit('conv -x 01 i')[0] }   # bin2format read out of the buffer

# conv: a log file, with grep (/REGEX/), replace (s///), print (p///) and /REGEX/:FORMAT
t_write('conv-log.txt', "Tx: 2026/12/17 10:00:00.000 - 0104000000017A0A\nRx: 2026/12/17 10:00:00.050 - 0104020001780F\n" +
                        "Tx: 2026/12/17 10:00:01.000 - 0103000000010A84\nRx: 2026/12/17 10:00:01.050 - 010302ABCD1234\nxx junk line\n")
test('conv -f: grep, replace, /REGEX/:FORMAT', "1, 4, 0, 1, 0A7A\n1, 4, 2, 1, 0F78\n0103000000010A84\n010302ABCD1234\n") do
  t_ekit("conv -f #{w.('conv-log.txt')} #{q.('/[TR]x/')} #{q.('s/^[TR]x:.*- //')} #{q.('/^010400/:bbWWH2')} #{q.('/^010402/:bbbWH2')}")[0]
end
test('conv: print (p///) before the values', "Tx: 2026/12/17 10:00:00.000: 1, 4, 0000\nRx: 2026/12/17 10:00:00.050: 1, 4, 0002\n" +
                                            "Tx: 2026/12/17 10:00:01.000: 1, 3, 0000\nRx: 2026/12/17 10:00:01.050: 1, 3, AB02\n") do
  t_ekit("conv -f #{w.('conv-log.txt')} #{q.('/[TR]x/')} #{q.('p/^(.*) - .*/$1: /')} #{q.('s/^.* - //')} bbH2")[0]
end
test('conv: standard input', "1, 4, 0, 1, 0A7A\n") { t_ekit("conv #{q.('/Tx: .* 10:00:00/')} #{q.('s/^.*- //')} bbWWH2 < #{w.('conv-log.txt')}")[0] }
test('conv: not a format: status 1', ->(r) { r[1] == 1 && r[0].include?('not a format') }) { t_ekit('conv -x 00 zz') }

# csv: values -> hex data
t_write('csv.txt', "1, 7.0\n-1, -2.5\n255,\"3.25\"\n# comment\n")
test('csv bF', "0140E00000\nFFC0200000\nFF40500000\n\n") { t_ekit("csv -f #{w.('csv.txt')} bF")[0] }
test('csv: grep and replace', "0140E00000\nFFC0200000\nFF40500000\n\n") { t_ekit("csv -f #{w.('csv.txt')} #{q.('s/^#.*//')} bF")[0] }
t_write('csv-all.txt', "1,2,3,4,5,6,7,8,1.5,2.5,3.5,4.5,-9,-10\n")
test('csv: every number format',
     "0100000203000000000000040500000000000000000000000000000607000000000000000000000000000008000000000000F83F40040000000000000000604040900000F7FFF6\n") do
  t_ekit("csv -f #{w.('csv-all.txt')} wWiIjJqQvVfFcS")[0]
end
# #11: the whole 64 bits of j / q, an empty field is 0, a value out of 64 bits is an error with the field
t_write('csv-64.txt', "4294967296,-2147483649,18446744073709551615,-9223372036854775808\n")
test('csv: 64 bit values (#11)', "0000000001000000FFFFFF7FFFFFFFFFFFFFFFFFFFFFFFFF0000000000000080\n") { t_ekit("csv -f #{w.('csv-64.txt')} qjQj")[0] }
t_write('csv-32.txt', "4294967295,4294967295\n")
test('csv: 32 bit unsigned values (#11)', "FFFFFFFFFFFF\n") { t_ekit("csv -f #{w.('csv-32.txt')} dw")[0] }
t_write('csv-empty.txt', "1,,3,\n")
test('csv: an empty field is 0 (#11)', "01000300\n") { t_ekit("csv -f #{w.('csv-empty.txt')} bbbb")[0] }
t_write('csv-empty-f.txt', ",1.5\n")
test('csv: an empty float field is 0 (#11)', "000000003FC00000\n") { t_ekit("csv -f #{w.('csv-empty-f.txt')} fF")[0] }
t_write('csv-range.txt', "1,18446744073709551616\n")
test('csv: out of 64 bits (#11)', ["exception: value out of range in the field 2: 18446744073709551616\n", 1]) { t_ekit("csv -f #{w.('csv-range.txt')} bq") }

# hex2bin and bin: hex text -> binary file -> values
t_write('bin.txt', "0102030405060708090A0B0C0D0E0F10\n1112131415161718191A1B1C1D1E1F20\n")
test('hex2bin', ["", 0]) { t_ekit("hex2bin -f #{w.('bin.txt')} #{w.('b2f.bin')}") }
test('hex2bin: file size', 32) { File.size(t_work('b2f.bin')) }
test('bin -a ADDRh:FORMAT:COUNT', "00000000: 0102030405060708\n00000008: 090A0B0C0D0E0F10\n00000010: 1112131415161718\n00000018: 191A1B1C1D1E1F20\n") do
  t_ekit("bin -a #{w.('b2f.bin')} 0000h:h8:4")[0]
end
test('bin -a [..] address list', "00000000: 513, 772\n00000010: 4625, 4884\n") { t_ekit("bin -a #{w.('b2f.bin')} #{q.('00[01]0h:wW')}")[0] }
test('bin: 64 bit', "1735880461161533969, 1808788007904223008\n") { t_ekit("bin #{w.('b2f.bin')} 16:jJ")[0] }
t_write('bin-cmd.txt', "0:h4\n4:h4\nend\n8:h4\n")
test('bin: commands from the standard input until end', "01020304\n05060708\n") { t_ekit("bin #{w.('b2f.bin')} < #{w.('bin-cmd.txt')}")[0] }
test('bin: no file: status 1', ->(r) { r[1] == 1 && r[0].include?('file not found') }) { t_ekit("bin #{w.('no-such.bin')} 0:h4") }
