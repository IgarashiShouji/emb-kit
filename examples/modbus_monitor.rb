# MODBUS RTU monitor: listen to a bus and show the input registers and holding registers in use
#
#   ekit run modbus_monitor.rb PORT[,SETTING...] [-d DEFS]... [-f LINE]... [-c COUNT] [-l LOG]
#   ekit run modbus_monitor.rb -r LOG [-d DEFS]... [-f LINE]... [-c COUNT]
#
# PORT: as for "ekit mon", e.g. /dev/ttyUSB0,9600,none,one,GAP=5 or COM3,19200,even,one,GAP=5.
#   GAP= is the end of a frame: set it shorter than the time between a request and its response.
# -d DEFS: register definitions (a file, see below); more than one: a later one wins
# -f LINE: one line of a definition file, e.g. -f 'HR:0 FFDD' (after the files)
# -c COUNT: no screen; stop after COUNT frames and print the ranges (a test without a terminal)
# -l LOG: also write each frame to LOG (time, kind, hex; the values of the definitions below it)
# -r LOG: no port and no screen: the frames of a log of -l (or one hex frame on each line), then
#   the ranges as for -c
#
# It only listens (it never sends). The screen (escape codes: a Linux terminal, Windows Terminal or
# PowerShell on Windows 10 / 11) has three parts:
#
#   ranges (top left)                 | the range at * (top right)
#   Input Register                    |  Input Register 0 .. 9 (10)  23:50:01.123
#   * 0 .. 9 (10)                     |  bin: 0000000100020003...
#     20 .. 30 (11)                   |      0: 0000      1: 0001 ...
#   Holding Register                  |
#   ----------------------------------+------------------------------------------
#   the frames on the bus, the last at the bottom (time, kind, hex)
#
# Ranges: FC03 (holding registers) and FC04 (input registers) requests give the first address and
# the count, their responses the values; FC06 and FC16 (0x10) write holding registers. With more
# than one slave on the bus, a range starts with its slave (S1, S2, ...).
# Keys: up / down (or k / j) move *, PageUp / PageDown a page, q ends.
#
# Register definitions (-d, -f): which registers hold a value of more than 16 bits, in which format.
# One line for each block of registers; # to the end of a line is a comment:
#
#   [register]                       # optional; the lines of other [sections] are not read
#   KIND[:SLAVE]:ADDRESS  FORMAT  [NAME, ...]  [swap | swap2]
#   HR:100     FF     flowA, tempA   # holding registers 100-101 and 102-103: float (high word first)
#   HR:200     DD     swap           # uint32, the low word first
#   IR:S2:0    wwww                  # input registers 0-3 of slave 2 only
#
# KIND: IR or HR. SLAVE: S1, S2, ... (none: every slave). ADDRESS: as in the frame (0 is the first
# register; decimal, or hex with 0x). FORMAT: the letters of bin2format (ekit conv), one after the
# other from ADDRESS; a value of 32 bit takes 2 registers, 64 bit 4 (b and c: two in a register).
# The registers are big endian: the upper case letters (F, D, W, ...) read them as they are.
# NAME: the values in order. swap: the registers of each value in the reverse order (32 bit: 2 1,
# 64 bit: 4 3 2 1); swap2: the two registers of each 32 bit part swapped (64 bit: 2 1 4 3).
# A value is shown only when a frame has all its registers from its first one; other registers are
# shown as hex.

port = nil
max  = nil
log  = nil
play = nil
defs = []
args = Core.args.dup
while (a = args.shift)
  case a
  when '-c' then max = args.shift.to_i
  when '-l' then log = args.shift
  when '-r' then play = args.shift
  when '-d' then defs.push([:file, args.shift])
  when '-f' then defs.push([:line, args.shift])
  else port = a
  end
end
if (nil == port && nil == play) || defs.any? { |d| nil == d[1] }
  print "usage: ekit run modbus_monitor.rb PORT[,SETTING...] [-d DEFS]... [-f LINE]... [-c COUNT] [-l LOG]\n"
  print "       ekit run modbus_monitor.rb -r LOG [-d DEFS]... [-f LINE]... [-c COUNT]\n"
  exit(1)
end

CSI = "\e["
REV = CSI + '7m'
RED = CSI + '31m'
YEL = CSI + '33m'
OFF = CSI + '0m'
KINDS = [[:ir, 'Input Register'], [:hr, 'Holding Register']]

# one block of registers of a definition: its values in one format
class RegItem
  attr_reader :kind, :slave, :start, :n, :fmt, :names, :swap, :seq
  def initialize(kind, slave, start, n, fmt, names, swap, seq)
    @kind, @slave, @start, @n, @fmt, @names, @swap, @seq = kind, slave, start, n, fmt, names, swap, seq
  end

  def last
    @start + @n - 1
  end

  def addr
    1 == @n ? @start.to_s : "#{@start}-#{last}"
  end

  def tag
    @swap ? "#{@fmt} #{@swap}" : @fmt
  end

  # the values of the registers (Integers) as text: "name: value", or "a=1, b=2" for more than one
  def text(words)
    hex = words.map { |w| sprintf('%04X', w) }
    if 1 < @n
      if :swap == @swap then hex = hex.reverse
      elsif :swap2 == @swap then hex = hex.each_slice(2).map { |p| p.reverse }.flatten
      end
    end
    vals = BinEdit.new(hex.join).get(0, @fmt)
    vals = [vals] unless vals.is_a?(Array)
    letters = @fmt.scan(/[a-zA-Z]/)
    vals = vals.each_with_index.map do |v, k|
      case letters[k]
      when 'f', 'F' then sprintf('%.7g', v)
      when 'v', 'V' then sprintf('%.15g', v)
      when 'a', 'A' then '"' + v.delete("\0").gsub(/[\x00-\x1f\x7f]/, '.') + '"'
      else v.to_s
      end
    end
    if 1 == vals.size
      @names[0] ? "#{@names[0]}: #{vals[0]}" : vals[0]
    else
      vals.each_with_index.map { |v, k| @names[k] ? "#{@names[k]}=#{v}" : v }.join(', ')
    end
  end
end

# the register definitions (-d FILE, -f LINE)
class RegDefs
  SIZES = { 'c' => 1, 'b' => 1, 's' => 2, 'S' => 2, 'w' => 2, 'W' => 2, 'i' => 4, 'I' => 4, 'd' => 4, 'D' => 4,
            'f' => 4, 'F' => 4, 'j' => 8, 'J' => 8, 'q' => 8, 'Q' => 8, 'v' => 8, 'V' => 8 }

  def initialize
    @items = []
    @cache = {}
  end

  def empty?
    @items.empty?
  end

  def load(path)
    text = File.open(path, 'r') { |f| f.read }
    section = nil
    text.split("\n").each_with_index do |line, i|
      line = line.sub(/#.*/, '').strip
      next if line.empty?
      if line =~ /\A\[(.*)\]\z/
        section = $1.strip.downcase
        next
      end
      add(line, "#{path}:#{i + 1}") if nil == section || 'register' == section
    end
  end

  # one line: KIND[:SLAVE]:ADDRESS FORMAT [NAME, ...] [swap | swap2]
  def add(line, where)
    line = line.sub(/#.*/, '').strip
    words = line.split(/\s+/)
    err = lambda { |msg| raise RuntimeError, "#{where}: #{msg}: #{line}" }
    err.call('KIND[:SLAVE]:ADDRESS FORMAT [NAME, ...] [swap | swap2]') if words.size < 2
    m = /\A(IR|HR)(:S(\d+))?:(0[xX][0-9a-fA-F]+|\d+)\z/i.match(words[0])
    err.call('the register: IR:ADDRESS, HR:ADDRESS, HR:S2:ADDRESS') unless m
    kind  = ('IR' == m[1].upcase ? :ir : :hr)
    slave = m[3] ? m[3].to_i : nil
    start = (m[4] =~ /\A0[xX]/ ? m[4][2..-1].to_i(16) : m[4].to_i)
    swap  = nil
    names = []
    words[2..-1].join(' ').split(/\s*,\s*|\s+/).each do |w|
      next if w.empty?
      if 'swap' == w then swap = :swap
      elsif 'swap2' == w then swap = :swap2
      else names.push(w)
      end
    end
    # the format: blocks of whole registers, each its own value(s)
    fmt = words[1]
    err.call('the format: letters of bin2format') unless fmt =~ /\A([cbsSwWiIdDfFjJqQvV]|[aAhH]\d+)+\z/
    seq = @items.size
    addr = start
    part = ''
    size = 0
    fmt.scan(/[cbsSwWiIdDfFjJqQvV]|[aAhH]\d+/).each do |l|
      len = (1 == l.length ? SIZES[l] : l[1..-1].to_i)
      err.call("the format: #{l} has no bytes") if 0 == len
      part += l
      size += len
      next unless 0 == size % 2
      n = size / 2
      err.call('a value past the register 65535') if 0xFFFF < addr + n - 1
      vals = part.scan(/[a-zA-Z]/).size
      @items.push(RegItem.new(kind, slave, addr, n, part, names.shift(vals), swap, seq))
      addr += n
      part = ''
      size = 0
    end
    err.call("the format: #{part} is not a whole register (b and c: two in a register)") unless part.empty?
    @cache = {}
  end

  # the blocks for kind and slave: { first register => RegItem }; a later line wins where they overlap
  def items(kind, slave)
    @cache[[kind, slave]] ||= begin
      used = []
      map  = {}
      @items.select { |it| it.kind == kind && (nil == it.slave || it.slave == slave) }.reverse.each do |it|
        next if used.any? { |u| it.start <= u.last && u.start <= it.last }
        used.push(it)
        map[it.start] = it
      end
      map
    end
  end

  # the registers start.. (Integers) as [[first register, RegItem or nil, the words]]:
  # a block when all its registers are there from its first one, else one register as hex
  def split(kind, slave, start, words)
    map = items(kind, slave)
    out = []
    i = 0
    while i < words.size
      it = map[start + i]
      if it && i + it.n <= words.size
        out.push([start + i, it, words[i, it.n]])
        i += it.n
      else
        out.push([start + i, nil, [words[i]]])
        i += 1
      end
    end
    out
  end

  # the values of the blocks in words: "100-101 flowA: 1.5  102 x: 3", or nil (no block)
  def text(kind, slave, start, words)
    parts = split(kind, slave, start, words).select { |p| p[1] }.map { |a, it, w| "#{it.addr} #{it.text(w)}" }
    parts.empty? ? nil : parts.join('  ')
  end
end

class RegRange
  attr_accessor :kind, :slave, :start, :count, :values, :raw, :time, :changed, :written
  def initialize(kind, slave, start, count)
    @kind, @slave, @start, @count = kind, slave, start, count
    @values  = []
    @raw     = ''
    @time    = ''
    @changed = {}
    @written = false
  end

  def update(values, raw, written)
    @changed = {}
    values.each_with_index { |v, i| @changed[i] = true if @values[i] != v && !@values.empty? }
    @values  = values
    @raw     = raw
    @time    = Core.date[11..-1]
    @written = written
  end
end

class ModbusMonitor
  attr_reader :frames, :ranges, :values

  def initialize(port, defs)
    @port    = port
    @defs    = defs
    @ranges  = {}                      # [kind, slave, start, count] => RegRange
    @pending = {}                      # slave => [kind, start, count]: the last read request
    @frames  = []                      # [time, kind, hex, the values of the definitions or nil]
    @values  = nil                     # the values of the definitions in the last frame
    @count   = Hash.new(0)
    @sel     = 0
    @top     = 0
  end

  def bytes_of(hex)
    hex.scan(/../).map { |s| s.to_i(16) }
  end

  def word(b, i)
    (b[i] << 8) | b[i + 1]
  end

  def range(kind, slave, start, count)
    @ranges[[kind, slave, start, count]] ||= RegRange.new(kind, slave, start, count)
  end

  # store the values of a range (a response or a write) and keep the text of the definitions
  def store(kind, slave, start, values, raw, written)
    range(kind, slave, start, values.size).update(values, raw, written)
    @values = @defs.text(kind, slave, start, values)
  end

  # the definitions of a range: [[first register, RegItem or nil, the words]]
  def blocks(r)
    @defs.split(r.kind, r.slave, r.start, r.values)
  end

  # decode a frame; returns its kind (a short text)
  def decode(hex)
    b = bytes_of(hex)
    return 'short' if b.size < 4
    return 'CRC error' unless BinEdit.new(hex[0...-4]).crc16 == hex[-4..-1].upcase
    slave = b[0]
    fc    = b[1]
    return sprintf('exception FC%02X code %02X', fc & 0x7F, b[2]) if 0 != (fc & 0x80)
    case fc
    when 0x03, 0x04
      kind = (3 == fc ? :hr : :ir)
      req  = @pending[slave]
      if req && req[0] == kind && 5 + b[2] == b.size && b[2] == req[2] * 2
        values = (0...req[2]).map { |i| word(b, 3 + i * 2) }
        store(kind, slave, req[1], values, hex[6, b[2] * 2], false)
        @pending.delete(slave)
        return sprintf('response FC%02X', fc)
      end
      if 8 == b.size
        @pending[slave] = [kind, word(b, 2), word(b, 4)]
        range(kind, slave, word(b, 2), word(b, 4))
        return sprintf('request  FC%02X', fc)
      end
      'unknown'
    when 0x06
      return 'response FC06' if hex == @last    # the slave echoes the request
      store(:hr, slave, word(b, 2), [word(b, 4)], hex[8, 4], true)
      'write    FC06'
    when 0x10
      return 'response FC10' if 8 == b.size
      n = word(b, 4)
      store(:hr, slave, word(b, 2), (0...n).map { |i| word(b, 7 + i * 2) }, hex[14, n * 4], true)
      'write    FC10'
    else
      sprintf('FC%02X', fc)
    end
  end

  def frame(hex)
    @values = nil
    kind = decode(hex)
    @last = hex
    @frames.push([Core.date[11..-1], kind, hex, @values])
    @frames.shift while 500 < @frames.size
    key = case kind
          when /^request/   then :request
          when /^response/  then :response
          when /^write/     then :write
          when /^exception/ then :exception
          when 'CRC error'  then :crc
          else :other
          end
    @count[key] += 1
    @count[:frames] += 1
    kind
  end

  # the left list: [text, range or nil (a title)]
  def list
    slaves = @ranges.values.map { |r| r.slave }.uniq
    lines = []
    KINDS.each do |kind, title|
      rs = @ranges.values.select { |r| r.kind == kind }.sort_by { |r| [r.slave, r.start, r.count] }
      lines.push([title, nil])
      rs.each do |r|
        s = (1 < slaves.size) ? "S#{r.slave} " : ''
        lines.push([sprintf('%s%d .. %d (%d)', s, r.start, r.start + r.count - 1, r.count), r])
      end
    end
    lines
  end

  def key(k)
    items = list.select { |l| l[1] }
    page  = [@list_h || 10, 1].max
    case k
    when "\e[A", 'k' then @sel -= 1
    when "\e[B", 'j' then @sel += 1
    when "\e[5~"     then @sel -= page
    when "\e[6~"     then @sel += page
    end
    @sel = [[@sel, items.size - 1].min, 0].max
  end

  # the columns of text on a terminal: a character of 3 or more bytes in UTF-8 (CJK) takes 2
  def width(text)
    text.length + text.chars.count { |c| 3 <= c.bytesize }
  end

  def fit(text, cols)
    return text + ' ' * (cols - text.length) if text.length == text.bytesize && text.length <= cols
    out = ''
    w = 0
    text.chars.each do |c|
      cw = (3 <= c.bytesize ? 2 : 1)
      break if w + cw > cols
      out += c
      w += cw
    end
    out + ' ' * (cols - w)
  end

  def draw
    rows, cols = Core.term_size || [24, 80]
    rows = [rows, 12].max
    cols = [cols, 60].max
    top_h  = [rows / 2, 6].max
    left_w = [cols / 3, 24].max
    right_w = cols - left_w - 1
    bottom_h = rows - top_h - 2
    @list_h = top_h

    # left: the ranges, * at the selected one, scrolled to keep it in view
    lines = list
    items = lines.select { |l| l[1] }
    @sel  = [[@sel, items.size - 1].min, 0].max
    cur   = items[@sel] ? items[@sel][1] : nil
    at    = lines.index { |l| l[1] && l[1].equal?(cur) } || 0
    @top  = at - top_h + 1 if at >= @top + top_h
    @top  = at if at < @top
    @top  = 0 if @top < 0
    left = (0...top_h).map do |i|
      l = lines[@top + i]
      if nil == l then ' ' * left_w
      elsif nil == l[1] then fit(l[0], left_w)
      else fit((l[1].equal?(cur) ? '* ' : '  ') + l[0], left_w)
      end
    end

    # right: the range at *
    right = []
    if cur
      title = KINDS.assoc(cur.kind)[1]
      right.push([fit(sprintf(' %s %d .. %d (%d)  slave %d  %s', title, cur.start, cur.start + cur.count - 1,
                              cur.count, cur.slave, '' == cur.time ? 'no data yet' : cur.time + (cur.written ? ' written' : '')),
                      right_w), ''])
      raw = ' bin: ' + cur.raw
      while 0 < raw.length && right.size < top_h
        right.push([fit(raw[0, right_w], right_w), ''])
        raw = raw[right_w..-1] || ''
        raw = '      ' + raw if 0 < raw.length
      end
      # the registers as hex, several in a row; a block of the definitions on its own row
      per  = [right_w / 14, 1].max
      text = ''
      plain = 0
      cells = 0
      flush = lambda do
        right.push([text + ' ' * [right_w - plain, 0].max, :styled]) if 0 < cells
        text = ''
        plain = 0
        cells = 0
      end
      mon_blocks = blocks(cur)
      mon_blocks.each do |addr, it, words|
        break if right.size >= top_h
        i = addr - cur.start
        changed = (0...words.size).any? { |k| cur.changed[i + k] }
        if it
          flush.call
          cell = fit(sprintf('%6s %s (%s)', it.addr, it.text(words), it.tag), right_w)
          right.push([changed ? REV + cell + OFF : cell, :styled])
        else
          cell = sprintf('%6d: %04X  ', addr, words[0])
          text += changed ? REV + cell + OFF : cell
          plain += cell.length
          cells += 1
          flush.call if per <= cells
        end
      end
      flush.call if right.size < top_h
    end
    right.push([' ' * right_w, '']) while right.size < top_h

    out = CSI + 'H'
    head = sprintf(' MODBUS RTU monitor  %s  frames %d  req %d  resp %d  write %d  exception %d  CRC error %d  (q: quit)',
                   @port, @count[:frames], @count[:request], @count[:response], @count[:write], @count[:exception], @count[:crc])
    out += REV + fit(head, cols) + OFF + "\r\n"
    top_h.times do |i|
      r = right[i]
      out += left[i] + '|' + (:styled == r[1] ? r[0] : r[0][0, right_w]) + CSI + "K\r\n"
    end
    out += '-' * left_w + '+' + '-' * right_w + "\r\n"
    # the last frames, each with the values of the definitions on the next row
    rows_b = []
    @frames.reverse_each do |f|
      color = ('CRC error' == f[1] || f[1] =~ /^exception/) ? RED : (f[1] =~ /^write/ ? YEL : nil)
      rows_b.unshift([' ' * 27 + f[3], color]) if f[3]
      rows_b.unshift([sprintf('%s %-14s %s', f[0], f[1], f[2]), color])
      break if bottom_h <= rows_b.size
    end
    shown = rows_b.last(bottom_h)
    bottom_h.times do |i|
      f = shown[i]
      if f
        text = fit(f[0], cols)
        out += (f[1] ? f[1] + text + OFF : text)
      else
        out += ' ' * cols
      end
      out += (i + 1 < bottom_h ? "\r\n" : '')
    end
    print out
  end
end

# one read may hold several keys ("\e[B\e[B" when a key repeats): split them
def split_keys(str)
  keys = []
  i = 0
  while i < str.length
    if "\e" == str[i] && '[' == str[i + 1]
      j = i + 2
      j += 1 while j < str.length && !(str[j] =~ /[A-Za-z~]/)
      keys.push(str[i..j])
      i = j + 1
    else
      keys.push(str[i])
      i += 1
    end
  end
  keys
end

# the ranges and their values (-c, -r): the registers as hex, then the values of the definitions
def print_ranges(mon)
  mon.list.each do |text, r|
    unless r
      print text, "\n"
      next
    end
    print "  #{text}: #{r.values.map { |v| sprintf('%04X', v) }.join(' ')}\n"
    mon.blocks(r).each { |addr, it, words| print "    #{it.addr} #{it.text(words)} (#{it.tag})\n" if it }
  end
end

def log_frame(logf, mon, kind, hex)
  return unless logf
  logf.write("#{Core.date} #{kind}: #{hex}\n")
  logf.write("    #{mon.values}\n") if mon.values
end

logf = nil
screen = false
begin
  regs = RegDefs.new
  defs.each_with_index do |d, i|
    :file == d[0] ? regs.load(d[1]) : regs.add(d[1], "-f #{d[1]}")
  end
  mon  = ModbusMonitor.new(port || play, regs)
  logf = log ? File.open(log, 'a') : nil
  if play
    # a log: the hex at the end of each line that does not start with a space (the values of -l)
    File.open(play, 'r') { |f| f.read }.split("\n").each do |line|
      break if max && max <= mon.frames.size
      next if line =~ /\A\s/
      next unless line =~ /([0-9A-Fa-f]+)\s*\z/
      hex = $1.upcase
      log_frame(logf, mon, mon.frame(hex), hex)
    end
    print_ranges(mon)
  else
    Smon.open(port) do |smon|
      bin = BinEdit.new
      if max
        # no screen: count the frames, then print the ranges
        while mon.frames.size < max
          state = smon.read_wait(bin)
          break if Smon::CLOSE == state
          next unless Smon::GAP == state && 0 < bin.length
          log_frame(logf, mon, mon.frame(bin.dump), bin.dump)
        end
        print_ranges(mon)
      else
        Core.rawkey(true)
        screen = true
        print CSI + '2J'
        mon.draw
        loop do
          k = Core.gets(smon, bin) do |idx, state|
            if Smon::GAP == state && 0 < bin.length
              log_frame(logf, mon, mon.frame(bin.dump), bin.dump)
              mon.draw
            end
          end
          break if nil == k
          keys = split_keys(k)
          break if keys.include?('q') || keys.include?('Q')
          keys.each { |key| mon.key(key) }
          mon.draw
        end
        Core.rawkey(false)
        screen = false
        print CSI + '0m' + CSI + '2J' + CSI + 'H'
      end
    end
  end
rescue => e                            # a port, a file or a definition
  Core.rawkey(false) if screen
  print e.message, "\n"
  exit(1)
ensure
  logf.close if logf
end
