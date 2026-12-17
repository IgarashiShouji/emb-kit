# BinEdit class

t_group('binedit')

test('new(hex) / dump', '010203') { BinEdit.new('010203').dump }
test('new(size) is zero', '00000000') { BinEdit.new(4).dump }
test('new(size, data)', 'FFFF') { BinEdit.new(2, 0xff).dump }
test('new([hex, bin])', '0102AABB') { BinEdit.new(['0102', BinEdit.new('AABB')]).dump }
test('dump(size) / dump(addr, size)', ['0102', '030405']) { b = BinEdit.new('010203040506070809'); [b.dump(2), b.dump(2, 3)] }
test('write', '0000112233000000') { b = BinEdit.new(8); b.write(2, '112233'); b.dump }
test('write(hex) with no address', ['112233', 3]) { b = BinEdit.new; n = b.write('112233'); [b.dump, n] }
test('write(addr, hex, size)', '0000000000DDEE00') { b = BinEdit.new(8); b.write(5, 'DDEEFF', 2); b.dump }
test('resize: new area is zero', '0102000000') { b = BinEdit.new('0102'); b.resize(5); b.dump }
test('memset', 'AAAAAA0000555500') { b = BinEdit.new(8); b.memset(0xAA, 3); b.memset(5, 0x55, 2); b.dump }
test('memset: size over the end', ['55555555', 4]) { b = BinEdit.new(4); n = b.memset(0x55, 100); [b.dump, n] }
test('memcpy', '0000000011223344') { b = BinEdit.new(8); b.memcpy(4, BinEdit.new('11223344')); b.dump }
test('memcmp', 0) { BinEdit.new('1122').memcmp(BinEdit.new('1122')) }
test('crc32 / crc16 / crc8', ['40EFAB9E', '0EB2', '98']) { b = BinEdit.new('010203040506070809'); [b.crc32, b.crc16, b.crc8] }
test('sum / xsum', ['D3', '01']) { b = BinEdit.new('010203040506070809'); [b.sum, b.xsum] }
test('set / get',
     [85, 85, -2, -2, 258, 258, -4, -4, 16909060, 16909060, 7.0, 7.0, '01234', '01234', 'AA55', 'AA55']) do
  b = BinEdit.new
  b.set(0, 'cbsSwWiIdDfFaAhH', [85, 85, -2, -2, 258, 258, -4, -4, 0x01020304, 0x01020304, 7.0, 7.0, '01234', '01234', 'aa55', 'aa55'])
  b.get(0, 'cbsSwWiIdDfFa5A5h2H2')
end
test('set / get: 64 bit, double', ['FEFFFFFFFFFFFFFFFFFFFFFFFFFFFFFE080706050403020101020304050607080000000000001C403FB999999999999A',
                                     [-2, -2, 0x0102030405060708, 0x0102030405060708, 7.0, 0.1]]) do
  b = BinEdit.new
  b.set(0, 'jJqQvV', [-2, -2, 0x0102030405060708, 0x0102030405060708, 7.0, 0.1])
  [b.dump, b.get(0, 'jJqQvV')]
end
test('get q over the Integer: Float, set back', [18446744073709551615.0, 'FFFFFFFFFFFFFFFF', 'FFFFFFFFFFFFFFFF']) do
  v = BinEdit.new('FFFFFFFFFFFFFFFF').get(0, 'q')     # one value: not an Array
  b = BinEdit.new; b.set(0, 'q', [v])
  c = BinEdit.new; c.set(0, 'Q', ['18446744073709551615'])
  [v, b.dump, c.dump]
end
test('set aN AN hN HN: cut or filled with 0', ['414200004443424101020003020178797A', ['AB', 'ABCD', '010200', '010203', 'xyz']]) do
  b = BinEdit.new
  b.set(0, 'a4A4h3H3a', ['AB', 'ABCDEF', '0102', '010203040506', 'xyz'])
  [b.dump, b.get(0, 'a4A4h3H3a3')]
end
test('get after the end: 0', [[1, 0], [0, 0.0]]) { [BinEdit.new('01').get(0, 'iq'), BinEdit.new('').get(0, 'bF')] }
test('set numbers from strings', '00FBFFFFFF00286BEE0C00') do
  b = BinEdit.new; b.set(0, 'b i d w', ['0', '-5', '4000000000', ' 1 2']); b.dump
end
test('get a without length: RuntimeError', RuntimeError) { begin; BinEdit.new('01').get(0, 'a'); rescue => e; e.class; end }
test('toArray / toHexString', [[1, 2, -2, -2], '0102FEFFFFFE']) do
  [BinEdit.toArray('0102 FEFF FFFE', 'bb sS'), BinEdit.toHexString([1, 2, -2, -2], 'bbsS')]
end
test('compress / uncompress (LZ4)', ->(v) { v[0] < 1000 && v[1] == ('A5' * 1000) }) do
  b = BinEdit.new(1000, 0xA5); b.compress; small = b.length
  b.uncompress
  [small, b.dump]
end
test('save / load file', '0102030405') do
  BinEdit.new('0102030405').save(t_work('bin.bin'))
  BinEdit.new("file:#{t_work('bin.bin')}").dump
end
# a part of a long String (it shares the memory of the whole String): only that part is used
test('new / write / set / get with a part of a long String', ['0102030405060708090A0B0C0D0E0F10', '01FF', 1, 1]) do
  line = ':0102030405060708090A0B0C0D0E0F10F7'
  fmt  = 'b' + ('w' * 40)
  w = BinEdit.new(2, 0xFF)
  w.write(0, line[1, 2])              # "01", not "0102...F7"
  s = BinEdit.new
  s.set(0, fmt[0, 1], [1])            # format "b"
  [BinEdit.new(line[1..-3]).dump, w.dump, s.length, BinEdit.new('0102').get(0, fmt[0, 1])]
end
