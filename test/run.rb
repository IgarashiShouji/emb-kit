# embkit self test
#
#   ekit test [PORT_A [PORT_B]]             (these scripts are in the binary)
#   ekit test -x DIR                        (write them to DIR)
#   ekit run DIR/run.rb [PORT_A [PORT_B]]   (the same as ekit test)
#
# ekit and smon must be next to each other (they are the same binary).
#
# Runs every test/t_*.rb and prints one line per check:
#   [ OK ] works   [ NG ] does not work   [SKIP] not tested in this environment   [INFO] environment
# The exit status is 1 if a check is NG. The same lines are written to result.txt
# (next to run.rb) to keep a record of the run.
#
# PORT_A only:      a loop back test (connect TX and RX of the port)
# PORT_A and PORT_B: the two ports are connected to each other (null modem cable)
# A port is written as on the command line, e.g. /dev/ttyUSB0,115200 or COM3,9600,none,one

$t_results = []
$t_log     = []
$t_group   = ''

# print a line and keep it for result.txt
def t_out(line = '')
  puts line
  $t_log.push(line)
end

def t_group(name)
  $t_group = name
end

def t_put(kind, name, detail = '')
  $t_results.push([kind, $t_group, name, detail])
  line = sprintf("[%-4s] %-8s %s", kind, $t_group, name)
  line += "  (#{detail})" if detail != ''
  t_out(line)
end

def t_match?(expect, value)
  case expect
  when :truthy then value ? true : false
  when Regexp  then value.is_a?(String) && (expect =~ value) ? true : false
  when Proc    then expect.call(value) ? true : false
  else              expect == value
  end
end

# test(name, expect) { value }: OK if the value matches (==, a Regexp, a Proc or :truthy)
def test(name, expect = :truthy)
  begin
    value = yield
    if t_match?(expect, value)
      t_put('OK', name)
    else
      t_put('NG', name, "expected #{expect.inspect}, got #{value.inspect}")
    end
  rescue Exception => e
    t_put('NG', name, "#{e.class}: #{e.message}")
  end
end

# test_raise(name, klass, message) { ... }: OK if the block raises klass with the message
def test_raise(name, klass = StandardError, message = nil)
  begin
    yield
    t_put('NG', name, 'no exception')
  rescue Exception => e
    begin
      ok = e.is_a?(klass) && (message.nil? || t_match?(message, e.message))
    rescue Exception => e2
      ok = false
      e = e2
    end
    t_put(ok ? 'OK' : 'NG', name, "#{e.class}: #{e.message.inspect[1..-2]}")
  end
end

def t_skip(name, reason)
  t_put('SKIP', name, reason)
end

def t_info(name, text)
  t_put('INFO', name, text)
end

# ---------------------------------------------------------------------------- environment
$t_windows = (ENV['OS'] == 'Windows_NT')
$t_prog    = Core.prog
# a relative path of the binary (build/linux/ekit test): from here, before the chdir below
# (Core.prog of Rev0.15.36 and later does this itself; kept for older binaries)
if $t_prog =~ /[\/\\]/ && $t_prog !~ /\A([\/\\]|[A-Za-z]:)/
  $t_prog = Dir.pwd + '/' + $t_prog
end
$t_ports   = Core.args

def t_platform
  return 'Windows' if $t_windows
  model = nil
  if File.exist?('/proc/device-tree/model')
    model = File.open('/proc/device-tree/model') { |f| f.read }.delete("\0").strip
  end
  arch = (IO.popen('uname -m 2>/dev/null') { |io| io.read }.strip rescue '?')
  model ? "Linux #{arch} (#{model})" : "Linux #{arch}"
end

# a command next to the running binary
def t_bin(name)
  $t_prog.sub(/[^\/\\]*\z/, '') + name + ($t_windows ? '.exe' : '')
end

# run a command with the arguments: [output (stdout and stderr), exit status]
def t_run(bin, args)
  cmd = %Q("#{bin}" #{args} 2>&1)
  cmd = %Q("#{cmd}") if $t_windows    # cmd.exe /c removes the outer quotes
  out = IO.popen(cmd) { |io| io.read }
  # a message of the system in its code page (e.g. CP932 of cmd.exe): not UTF-8, '?' for the bytes
  begin
    out.split("\n")
  rescue ArgumentError
    out = out.bytes.map { |c| c < 0x80 ? c.chr : '?' }.join
  end
  [out.gsub("\r\n", "\n"), ($? ? $?.exitstatus : nil)]
end

def t_smon(args)
  t_run(t_bin('smon'), args)
end

def t_ekit(args)
  t_run(t_bin('ekit'), args)
end

# a file in the work directory
def t_work(name)
  "work/#{name}"
end

def t_write(name, text)
  File.open(t_work(name), 'w') { |f| f.write(text) }
  t_work(name)
end

# ---------------------------------------------------------------------------- run
$t_dir = File.dirname(Core.opts['mruby-script'].split(',').last)
Dir.chdir($t_dir)
Dir.mkdir('work') unless File.exist?('work')

t_group('env')
t_info('ekit', t_ekit('version')[0].split("\n").map { |s| s.strip }.join(', '))
t_info('platform', t_platform)
t_info('ports', $t_ports.empty? ? 'none (serial port tests are skipped)' : $t_ports.join(' '))

Dir.entries('.').select { |f| f =~ /\At_.*\.rb\z/ }.sort.each do |file|
  begin
    eval(File.open(file) { |f| f.read }, nil, file, 1)
  rescue Exception => e
    t_group(file)
    t_put('NG', 'load', "#{e.class}: #{e.message} #{e.backtrace ? e.backtrace[0] : ''}")
  end
end

# ---------------------------------------------------------------------------- summary
count = Hash.new(0)
$t_results.each { |r| count[r[0]] += 1 }
t_out
t_out sprintf("summary: %d OK, %d NG, %d SKIP", count['OK'], count['NG'], count['SKIP'])
$t_results.select { |r| r[0] == 'NG' || r[0] == 'SKIP' }.each do |r|
  t_out sprintf("  [%-4s] %-8s %s  %s", r[0], r[1], r[2], r[3])
end
File.open('result.txt', 'w') { |f| f.write($t_log.join("\n") + "\n") }
exit(count['NG'] > 0 ? 1 : 0)
