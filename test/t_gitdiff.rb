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
  test('gitdiff -e GB18030,UTF-8 and a REGEX', ->(r) { r[1] == 0 && r[0].split("\n").size == 1 && t_svg('gd2/diff.000.gb.txt.svg').include?('>中文测试</text>') }) do
    t_ekit("gitdiff -r #{GD_REPO} -e GB18030,UTF-8 -o #{t_work('gd2')} v1 v2 gb")
  end
  test('gitdiff: unknown revision: status 1', ->(r) { r[1] == 1 && r[0].include?('v9') }) { t_ekit("gitdiff -r #{GD_REPO} v1 v9") }
  test('gitdiff: unknown encoding: status 1', ->(r) { r[1] == 1 && r[0].include?('unknown encoding: NO-SUCH') }) { t_ekit("gitdiff -r #{GD_REPO} -e NO-SUCH v1 v2") }
end
test('gitdiff without revisions: status 1', ->(r) { r[1] == 1 && r[0].include?('usage: ekit gitdiff') }) { t_ekit('gitdiff') }
