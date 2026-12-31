# Core class and the mruby gems the scripts rely on

t_group('core')

test('Core.date', /\A\d{4}\/\d\d\/\d\d \d\d:\d\d:\d\d\.\d{3}\z/) { Core.date }
# issue #32: the date of a given time (local time; the minutes and below do not depend on the common time zones)
test('Core.date(sec)', ['15:04.123', '15:05.000']) { [Core.date(1798690504.1234), Core.date(1798690505)].map { |d| d[14..-1] } }
test('Core.tick', ->(v) { v.is_a?(Integer) && v >= 0 }) { Core.tick }
test('Core.exists (yes)', true) { Core.exists('run.rb') }
test('Core.exists (no)', false) { Core.exists('no-such-file') }
test('Core.timestamp', /\d\d:\d\d:\d\d/) { Core.timestamp('run.rb') }
test_raise('Core.timestamp (no file): RuntimeError', RuntimeError) { Core.timestamp('no-such-file') }
test('Core.makeQR', /<svg /) { Core.makeQR('embkit') }
test('Core.args', ->(v) { v.is_a?(Array) }) { Core.args }
test('Core.opts', ->(v) { v.is_a?(Hash) && v['mruby-script'] }) { Core.opts }

t_group('mruby')
test('Regexp', ['123', 'b']) { m = 'abc-123' .match(/(\d+)/); [m[1], ('a,b;c'.split(/[,;]/))[1]] }
test('Regexp gsub', 'a-b-c') { 'a b  c'.gsub(/ +/, '-') }
test('UTF-8 String', 3) { 'あいう'.length }
test('sprintf', '0A 03.14') { sprintf('%02X %05.2f', 10, 3.14159) }
test('pack / unpack', [[1, 2, 0x0304], "\x01\x02"]) { ["\x01\x02\x03\x04".unpack('CCn'), [1, 2].pack('C*')] }
test('Integer (64 bit)', 0x0102030405060708) { '0102030405060708'.to_i(16) }
test('Time', ->(v) { v.is_a?(Integer) && v > 1700000000 }) { Time.now.to_i }
test('File write / read', "abc\n") { t_write('file.txt', "abc\n"); File.open(t_work('file.txt')) { |f| f.read } }
test('Dir.entries', ->(v) { v.include?('run.rb') }) { Dir.entries('.') }
test('ENV', ->(v) { v.is_a?(String) }) { ENV['PATH'] }
test_raise('exception in a C++ function is a RuntimeError', RuntimeError) { BinEdit.new('file:no-such-file') }
