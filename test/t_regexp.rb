# CppRegexp class (C++ std::regex)

t_group('cppregexp')

r = CppRegexp.new('^ab', 'cd$')
test('length', 2) { r.length }
test('match (any)', ['abx', 'xcd']) { r.match(['abx', 'xcd', 'zz']) }
test('grep (all)', ['abcd']) { r.grep(['abx', 'abcd', 'xcd']) }
test('replace', ['X1', 'X2']) { CppRegexp.new('reg').replace('X', ['reg1', 'reg2']) }
test('split', ['123', '456', '789']) { CppRegexp.new([',', ':']).split('123,456:789') }
test('select', [1, 3]) { reg = CppRegexp.new('cmd1', 'cmd2', 'cmd3'); [reg.select('cmd2'), reg.select('cmd4')] }
test('CppRegexp.reg_match', true) { CppRegexp.reg_match('test reg 123', ['A', 'B'], '2') }
test('CppRegexp.reg_grep', ['reg']) { CppRegexp.reg_grep(['test', 'reg', '123'], ['e', 'g']) }
test('CppRegexp.reg_replace (text, regexp, replacement)', 'tXst') { CppRegexp.reg_replace('test', 'e', 'X') }
test('CppRegexp.reg_replace (texts, replacement, regexps)', ['t--t', 'r-g', '-23']) { CppRegexp.reg_replace(['test', 'reg', '123'], '-', ['e', 's'], '1') }
test('CppRegexp.reg_split', ['123', '456', '789']) { CppRegexp.reg_split('123,456:789', ',', ':') }
test('CppRegexp.reg_select', [1, 3]) { [CppRegexp.reg_select('cmd2', ['cmd1', 'cmd2', 'cmd3']), CppRegexp.reg_select('cmd4', ['cmd1', 'cmd2'], 'cmd3')] }
test('a part of a long String', [true, true]) do
  text = ('a' * 30) + 'END' + ('X' * 30)
  pat  = 'END$' + ('Y' * 30)
  [CppRegexp.new('END$').match(text[0, 33]), CppRegexp.new(pat[0, 4]).match(text[0, 33])]
end
