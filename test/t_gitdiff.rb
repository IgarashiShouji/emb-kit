# ekit gitdiff: data/gitrepo is a bare repository with the tags v1 and v2
# (Linux, Raspberry Pi: the git command, Windows: libgit2 in the binary)
#   v1 -> v2: a.txt changed (a line before the first, a changed line, a line at the end),
#             sjis.txt (CP932) and gb.txt (GB18030) changed, bin.dat (binary) changed,
#             del.txt deleted, new.txt added

t_group('gitdiff')

GD_REPO = 'data/gitrepo'
def t_svg(name)
  File.exist?(t_work(name)) ? File.open(t_work(name)) { |f| f.read } : ''
end

gd_list = t_ekit("gitdiff -l -r #{GD_REPO} v1 v2")
if gd_list[0].include?('git command not found')
  t_skip('gitdiff', 'no git command')
else
  test('gitdiff -l: the files that differ', ["a.txt\nbin.dat\ndel.txt\ngb.txt\nnew.txt\nsjis.txt\n", 0]) { gd_list }
  test('gitdiff: one SVG for each file', ->(r) { r[1] == 0 && r[0].split("\n").size == 6 && File.exist?(t_work('gd/diff.005.sjis.txt.svg')) }) do
    t_ekit("gitdiff -r #{GD_REPO} -o #{t_work('gd')} -t T v1 v2")
  end
  test('gitdiff: the lines of A and B', ->(s) { s.start_with?('<svg ') && s.include?('>line0</text>') && s.include?('>LINE2</text>') && s.include?('@@&#160;-0,0&#160;+1&#160;@@') && s.include?('>Ta.txt:&#160;v1(</text>') }) do
    t_svg('gd/diff.000.a.txt.svg')
  end
  test('gitdiff: CP932 to UTF-8', ->(s) { s.include?('>あいう</text>') && s.include?('>CP932</text>') }) { t_svg('gd/diff.005.sjis.txt.svg') }
  test('gitdiff: binary and missing files', ->(s) { s[0].include?('>binary</text>') && s[1].include?('>none</text>') && s[2].include?('>none</text>') }) do
    [t_svg('gd/diff.001.bin.dat.svg'), t_svg('gd/diff.002.del.txt.svg'), t_svg('gd/diff.004.new.txt.svg')]
  end
  test('gitdiff: bin.dat changes from 00 01 02 03 to 00 01 02 04', true) do
    s = t_svg('gd/diff.001.bin.dat.svg').gsub('&#160;', ' ')
    s.include?('00000000  00 01 02 03') && s.include?('00000000  00 01 02 04') &&
      s.include?('|....|') && s.include?('fill="yellow"') && s.include?('fill="lightgray"')
  end
  test('gitdiff: only the second pair of bytes, without line numbers', true) do
    r = t_ekit("gitdiff -r #{GD_REPO} -o #{t_work('gd3')} --hex-width 2 -S 2 -c 1 --disable-lineno v1 v2 bin.dat")
    s = t_svg('gd3/diff.000.bin.dat.svg').gsub('&#160;', ' ')
    r[1] == 0 && !s.include?('00000000') && s.include?('00000002  02 03') && s.include?('00000002  02 04') && s.include?('fill="yellow"')
  end
  test('gitdiff --hex: deleted and added files', true) do
    r = t_ekit("gitdiff -r #{GD_REPO} -o #{t_work('gd4')} --hex v1 v2 del.txt new.txt")
    a = t_svg('gd4/diff.000.del.txt.svg').gsub('&#160;', ' ')
    b = t_svg('gd4/diff.001.new.txt.svg').gsub('&#160;', ' ')
    r[1] == 0 && a.include?('|deleted in v2.|') && a.include?('fill="greenyellow"') &&
      b.include?('|added in v2.|') && b.include?('fill="lightpink"')
  end
  test('gitdiff: zero bytes per line: status 1', ->(r) { r[1] == 1 && r[0].include?('hex-width must be') }) do
    t_ekit("gitdiff -r #{GD_REPO} --hex-width 0 v1 v2")
  end
  test('gitdiff -e GB18030,UTF-8 and a REGEX', ->(r) { r[1] == 0 && r[0].split("\n").size == 1 && t_svg('gd2/diff.000.gb.txt.svg').include?('>中文测试</text>') }) do
    t_ekit("gitdiff -r #{GD_REPO} -e GB18030,UTF-8 -o #{t_work('gd2')} v1 v2 gb")
  end
  test('gitdiff: unknown revision: status 1', ->(r) { r[1] == 1 && r[0].include?('v9') }) { t_ekit("gitdiff -r #{GD_REPO} v1 v9") }
  test('gitdiff: unknown encoding: status 1', ->(r) { r[1] == 1 && r[0].include?('unknown encoding: NO-SUCH') }) { t_ekit("gitdiff -r #{GD_REPO} -e NO-SUCH v1 v2") }
end
test('gitdiff without revisions: status 1', ->(r) { r[1] == 1 && r[0].include?('usage: ekit gitdiff') }) { t_ekit('gitdiff') }
