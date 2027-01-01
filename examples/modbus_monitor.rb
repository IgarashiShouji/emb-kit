# MODBUS RTU monitor: listen to a bus and show the input registers and holding registers in use
#
#   ekit run modbus_monitor.rb PORT[,SETTING...] [-d DEFS]... [-f LINE]... [-c COUNT] [-l LOG]
#            [--view | --service] [-p DIR] [--rec MIN[,MB]]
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
# --view: only show what another monitor of the PORT publishes (see below), never open the port
# --service: no screen; publish, and wait for the port when it is not free (a systemd service)
# -p DIR: the directory of the published data (default /run/ekit)
# --rec MIN[,MB]: with the published data, also keep all the frames of the last MIN minutes, MB megabytes at most
#   (default 32), in DIR/rec: NAME.SECONDS.jsonl for each minute (SECONDS since 1970), NAME.json: the list of them. 0: off
#
# Publishing (a Raspberry Pi as a monitor, tools/monitor): when the directory /run/ekit exists, the monitor
# that has the port open writes the ranges and the last frames to /run/ekit/NAME.json (NAME: ttyAMA5) up
# to 4 times a second, for the web page and for other monitors. A monitor started on a port that is already
# monitored shows the same data in place of the error "busy" (first line: VIEW). Without the directory
# nothing of this is done.
#
# HART (#29): with the frame parser of ekit in front it publishes the frames of a HART loop in the same way (for the time
# line page; no registers; "ekit hart mon" shows them in a terminal):
#   ekit run ekit:hart.rb,modbus_monitor.rb hart-library PORT[,SETTING...] --service [--rec MIN[,MB]]
# --raw: a line with another protocol, or one that is not known: the bytes up to a gap as they are, kind "data", nothing decoded.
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
view = false
serv = false
keep = nil
hart = false
raw  = false
pdir = '/run/ekit'
args = Core.args.dup
while (a = args.shift)
  case a
  when '-c' then max = args.shift.to_i
  when '-l' then log = args.shift
  when '-r' then play = args.shift
  when '-d' then defs.push([:file, args.shift])
  when '-f' then defs.push([:line, args.shift])
  when '-p' then pdir = args.shift
  when '--rec' then keep = args.shift.to_s
  when '--view' then view = true
  when '--service' then serv = true
  when '--raw' then raw = true
  when 'hart-library' then hart = true   # ekit:hart.rb is in front of this script
  else port = a
  end
end
if (nil == port && nil == play) || nil == pdir || (nil == port && (view || serv)) || defs.any? { |d| nil == d[1] } ||
   (keep && keep !~ /\A\d+(,\d+)?\z/)
  print "usage: ekit run modbus_monitor.rb PORT[,SETTING...] [-d DEFS]... [-f LINE]... [-c COUNT] [-l LOG] [--raw] [--view | --service] [-p DIR] [--rec MIN[,MB]]\n"
  print "       ekit run modbus_monitor.rb -r LOG [-d DEFS]... [-f LINE]... [-c COUNT]\n"
  exit(1)
end

CSI = "\e["
REV = CSI + '7m'
RED = CSI + '31m'
YEL = CSI + '33m'
OFF = CSI + '0m'
KINDS = [[:ir, 'Input Register'], [:hr, 'Holding Register']]

# the bytes of a hex text, in one BinEdit used again and again: ekit keeps every BinEdit until it ends, so one for
# each frame would take more and more memory
WORK = BinEdit.new(1)
def bin_of(hex)
  WORK.resize(hex.length / 2)
  WORK.write(0, hex)
  WORK
end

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

  # a text of a device: without the zeros, "." for a control character; not UTF-8: "." for each byte over 7F
  def printable(v)
    v.delete("\0").gsub(/[\x00-\x1f\x7f]/, '.')
  rescue ArgumentError                 # invalid byte sequence
    v.bytes.reject { |c| 0 == c }.map { |c| c < 0x20 || 0x7F <= c ? '.' : c.chr }.join
  end

  # the values of the registers (Integers) as text: "name: value", or "a=1, b=2" for more than one
  def text(words)
    hex = words.map { |w| sprintf('%04X', w) }
    if 1 < @n
      if :swap == @swap then hex = hex.reverse
      elsif :swap2 == @swap then hex = hex.each_slice(2).map { |p| p.reverse }.flatten
      end
    end
    hex  = hex.join
    vals = bin_of(hex).get(0, @fmt)
    vals = [vals] unless vals.is_a?(Array)
    letters = @fmt.scan(/[aAhH]\d+|[a-zA-Z]/)
    at = 0
    vals = vals.each_with_index.map do |v, k|
      part = hex[at * 2, 16]
      at  += (1 == letters[k].length ? RegDefs::SIZES[letters[k]] : letters[k][1..-1].to_i)
      case letters[k][0]
      when 'q', 'Q'                    # get gives a Float from 2 ** 63 on: not exact
        v.is_a?(Float) ? ('q' == letters[k] ? part.scan(/../).reverse.join : part).to_i(16).to_s : v.to_s
      when 'f', 'F' then sprintf('%.7g', v)
      when 'v', 'V' then sprintf('%.15g', v)
      when 'a', 'A' then '"' + printable(v) + '"'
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
  attr_accessor :kind, :slave, :start, :count, :values, :raw, :time, :changed, :written, :json
  def initialize(kind, slave, start, count)
    @kind, @slave, @start, @count = kind, slave, start, count
    @values  = []
    @raw     = ''
    @time    = ''
    @changed = {}
    @written = false
  end

  def update(values, raw, written, date)
    @changed = {}
    values.each_with_index { |v, i| @changed[i] = true if @values[i] != v && !@values.empty? }
    @values  = values
    @raw     = raw
    @time    = date[11..-1]
    @written = written
    @json    = nil
  end
end

class ModbusMonitor
  attr_reader :frames, :ranges, :values, :count, :total
  attr_accessor :title, :view          # view: the state of the monitor that has the port, nil: this one

  def initialize(port, defs)
    @title   = port
    @total   = 0                       # the number of the last frame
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
    range(kind, slave, start, values.size).update(values, raw, written, @date || Core.date)
    @values = @defs.text(kind, slave, start, values)
  end

  # the definitions of a range: [[first register, RegItem or nil, the words]]
  def blocks(r)
    @defs.split(r.kind, r.slave, r.start, r.values)
  end

  # decode a frame; returns its kind (a short text)
  def decode(hex)
    b = bytes_of(hex)
    bad = b.size < 4 ? 'short' : bin_of(hex[0...-4]).crc16 == hex[-4..-1].upcase ? nil : 'CRC error'
    if bad                             # a request can be in it (two frames joined): the next response may belong to that one
      @pending = {}
      @damaged = true
      return bad
    end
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
        @damaged = false
        range(kind, slave, word(b, 2), word(b, 4))
        return sprintf('request  FC%02X', fc)
      end
      # after a damaged frame: a response, but not known of which registers
      @damaged && 5 + b[2] == b.size && b[2].even? ? sprintf('response FC%02X', fc) : 'unknown'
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

  def add_frame(date, kind, hex, sec = nil)
    @total += 1
    @frames.push([date[11..-1], kind, hex, @values, date, sec])
    @frames.shift while 500 < @frames.size
  end

  # the data of another monitor (Snapshot): its ranges and counts; its new frames, [date, kind, hex] each,
  # go to the block. The values of the definitions are found here, from the frames.
  def follow(snap)
    if @from != snap.id                # another monitor, or started again
      @from    = snap.id
      @total   = 0
      @frames  = []
      @pending = {}
      @decoder = ModbusMonitor.new('', @defs)
    end
    @count  = snap.count
    @ranges = {}
    snap.ranges.each { |r| @ranges[[r.kind, r.slave, r.start, r.count]] = r }
    snap.frames.each do |seq, date, kind, hex|
      next if seq <= @total
      @decoder.frame(hex) unless kind.start_with?('HART ') || 'data' == kind
      @values = @decoder.values
      @total  = seq - 1
      add_frame(date, kind, hex)
      yield [date, kind, hex] if block_given?
    end
  end

  # sec: the time of its first byte on the line (Smon#time), nil: now
  def frame(hex, sec = nil)
    sec  ||= Time.now.to_f
    @date  = Core.date(sec)
    @values = nil
    kind = decode(hex)
    @last = hex
    add_frame(@date, kind, hex, sec)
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
    head = sprintf(' %s  %s  frames %d  req %d  resp %d  write %d  exception %d  CRC error %d  (q: quit)',
                   @view ? "VIEW (#{@view})" : 'MODBUS RTU monitor', @title, @count[:frames], @count[:request], @count[:response], @count[:write], @count[:exception], @count[:crc])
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

# the frames of a HART loop (#29): HartParser of ekit:hart.rb finds them in the bytes. Their kinds start with "HART "
class HartMonitor < ModbusMonitor
  NAMES = { check: 'CHECK error', short: 'cut off' }
  COUNT = { request: :request, response: :response, burst: :response, check: :crc }

  def initialize(port, defs)
    super
    @parser = HartParser.new
    @bits, @baud = hart_line(port)
  end

  # bytes as hex, sec: the time of the first one; a block gets kind, hex of each frame that is complete
  def feed(hex, sec, &block)
    bytes = hart_bytes(hex)
    @parser.feed(bytes, (0...bytes.size).map { |i| sec + i * @bits / @baud.to_f }) { |f| take(f, &block) }
  end

  # a long time without a byte
  def idle(&block)
    @parser.flush { |f| take(f, &block) }
  end

  def take(f)
    kind = "HART #{NAMES[f.kind] || f.kind}"
    add_frame(Core.date(f.time), kind, f.hex, f.time)
    @count[COUNT[f.kind] || :other] += 1
    @count[:frames] += 1
    yield(kind, f.hex)
  end
end

# another protocol (--raw): the bytes up to a gap
class RawMonitor < ModbusMonitor
  def decode(hex)
    'data'
  end
end

# "/dev/ttyAMA5,38400,GAP=1.2" => ["/dev/ttyAMA5", "38400,GAP=1.2"]
def split_port(port)
  i = port.index(',')
  i ? [port[0...i], port[(i + 1)..-1]] : [port, '']
end

def file_name(dev)
  dev.sub(/\A\/dev\//, '').gsub(/[^A-Za-z0-9_.-]/, '_')
end

# the port itself: ttyAMA5 (a link such as /dev/serial0: the port it stands for)
def port_name(dev)
  begin
    dev = File.realpath(dev)
  rescue StandardError
  end
  file_name(dev)
end

# the published file of a port: with its own name, else that of a monitor on the same port with another name (a link)
def published(dir, dev)
  path = [file_name(dev), port_name(dev)].map { |n| "#{dir}/#{n}.json" }.find { |f| File.exist?(f) }
  return path if path
  Dir.entries(dir).sort.each do |n|
    next unless n =~ /\A[^.].*\.json\z/ && 'index.json' != n
    begin
      line = File.open("#{dir}/#{n}", 'r') { |f| f.gets.to_s }
    rescue SystemCallError             # deleted just now
      next
    end
    return "#{dir}/#{n}" if line =~ /"port":"([^"]*)"/ && port_name($1) == port_name(dev)
  end
  nil
rescue SystemCallError                 # no such directory
  nil
end

def json_str(s)
  '"' + s.gsub('\\') { '\\\\' }.gsub('"') { '\\"' }.gsub(/[\x00-\x1f]/, ' ') + '"'
end

# --rec: all the frames in files of a minute, the oldest deleted (DIR/rec is in RAM on a Raspberry Pi: tools/monitor).
# A line of a file: [number, "date", "kind", "hex", seconds], or {"pid":..,"start":..,"setting":".."} where a monitor starts to write.
# A frame can be in the file of the minute after its own (written once a second).
class Recorder
  def initialize(dir, name, id, min, mb)
    @dir, @name, @id, @min, @max = "#{dir}/rec", name, id, min, mb * 1000000
    @lines = []
    @time  = 0
    @size  = {}                        # seconds of the file => bytes
    Dir.mkdir(@dir) unless Dir.exist?(@dir)
    Dir.entries(@dir).each do |n|      # those of the monitor before this one stay
      next unless n.start_with?(@name + '.') && n[@name.length..-1] =~ /\A\.(\d+)\.jsonl\z/
      @size[$1.to_i] = File.open("#{@dir}/#{n}", 'r') { |f| f.seek(0, IO::SEEK_END); f.pos }
    end
  end

  def path(sec)
    "#{@dir}/#{@name}.#{sec}.jsonl"
  end

  def add(line)
    @lines.push(line)
  end

  def tick(now, force = false)
    return if nil == @dir || (!force && (now - @time).abs < 1)
    @time = now
    sec   = now.to_i / 60 * 60
    fresh = sec != @sec
    return if @lines.empty? && !fresh
    text  = (fresh ? "{#{@id}}\n" : '') + @lines.map { |l| l + "\n" }.join
    File.open(path(sec), 'a') { |f| f.write(text) }
    @lines = []
    @sec   = sec
    @size[sec] = (@size[sec] || 0) + text.bytesize
    list if fresh
  rescue SystemCallError => e          # no space: the monitor goes on without it
    print "rec: #{e.message}: stopped\n"
    @dir = nil
  end

  def list
    all = @size.keys.sort
    sum = @size.values.inject(0) { |a, b| a + b }
    while 1 < all.size && (all[0] + 60 <= @sec - @min * 60 || @max < sum)
      sec  = all.shift
      sum -= @size.delete(sec)
      File.delete(path(sec)) if File.exist?(path(sec))
    end
    tmp = "#{@dir}/.#{@name}.#{Process.pid}"
    File.open(tmp, 'w') { |f| f.write("{\"version\":1,\"minutes\":#{@min},\"files\":[#{all.join(',')}]}\n") }
    File.rename(tmp, "#{@dir}/#{@name}.json")
  end
end

# write the data of a monitor for the others: one JSON file, replaced as a whole. The items of "ranges" and
# "frames" have a line each, so that Snapshot reads them without a JSON class.
class Publisher
  FRAMES = 200                         # the last frames in the file
  HEART  = 1.0                         # s: written again without a new frame (a sign of life)

  def initialize(dir, dev, setting, mode, keep = nil, protocol = nil)
    @dir     = dir
    @name    = 'service' == mode ? file_name(dev) : port_name(dev)    # a service: a fixed name (a link) stays (#33)
    @path    = "#{dir}/#{@name}.json"
    @tmp     = "#{dir}/.#{@name}.#{Process.pid}"
    @head    = "\"port\":#{json_str(dev)},\"setting\":#{json_str(setting)},\"mode\":\"#{mode}\",#{protocol ? "\"protocol\":\"#{protocol}\"," : ''}\"pid\":#{Process.pid}," +
               "\"start\":#{Time.now.to_i}"
    min, mb  = (keep || '0').split(',').map { |n| n.to_i }
    @rec     = 0 < min ? Recorder.new(dir, @name, "#{@head[/"pid".*/]},\"setting\":#{json_str(setting)}", min, mb || 32) : nil
    @lines   = []
    @written = -1
    @time    = 0
  end

  def put(path, text)
    File.open(@tmp, 'w') { |f| f.write(text) }
    File.rename(@tmp, path)
  end

  # the ports with a file, for the web page; looked at again every 2 s: monitors that start at the same
  # time do not see the file of each other yet
  def index(now = Time.now.to_f)
    return if @indexed && (now - @indexed).abs < 2
    @indexed = now
    write_index([@name])
  end

  def write_index(own)
    names = Dir.entries(@dir).select { |n| n =~ /\A[^.].*\.json\z/ && 'index.json' != n }.map { |n| n[0...-5] }
    text  = '[' + (names | own).sort.map { |n| json_str(n) }.join(',') + "]\n"
    path  = "#{@dir}/index.json"
    put(path, text) unless File.exist?(path) && text == File.open(path, 'r') { |f| f.read }
  end

  # the port cannot be opened
  def wait(message, by)
    put(@path, "{\"version\":1,\"state\":\"wait\",#{@head},\"epoch\":#{Time.now.to_i},\"message\":#{json_str(message)}," +
               "\"by\":#{json_str(by)}}\n")
    index
  end

  def frame(mon)
    f = mon.frames[-1]
    @lines.push("[#{mon.total},\"#{f[4]}\",\"#{f[1]}\",\"#{f[2]}\",#{sprintf('%.6f', f[5])}]")
    @rec.add(@lines[-1]) if @rec
    @lines.shift while FRAMES < @lines.size
  end

  def range(r)
    r.json ||= "[\"#{r.kind}\",#{r.slave},#{r.start},#{r.count},\"#{r.time}\",#{r.written ? 1 : 0}," +
               "\"#{r.values.map { |v| sprintf('%04X', v) }.join}\",\"#{r.changed.keys.join(' ')}\"]"
  end

  # called 4 times a second
  def tick(mon, force = false)
    now = Time.now.to_f
    index(now)
    @rec.tick(now, force) if @rec
    return if !force && @written == mon.total && (now - @time).abs < HEART
    count  = [:frames, :request, :response, :write, :exception, :crc, :other].map { |k| "\"#{k}\":#{mon.count[k]}" }
    ranges = mon.ranges.values.sort_by { |r| [:ir == r.kind ? 0 : 1, r.slave, r.start, r.count] }.map { |r| range(r) }
    put(@path, "{\"version\":1,\"state\":\"run\",#{@head},\"epoch\":#{now.to_i},\"count\":{#{count.join(',')}},\n" +
               "\"ranges\":[\n#{ranges.join(",\n")}\n],\n\"frames\":[\n#{@lines.join(",\n")}\n]}\n")
    @written = mon.total
    @time    = now
  end

  def close
    @rec.tick(Time.now.to_f, true) if @rec
    File.delete(@path) if File.exist?(@path)
    write_index([])                    # not in the list of the web page any more
  end
end

# the published data of a port, read by another monitor
class Snapshot
  STALE = 5                            # s: older than this: the monitor does not run any more
  attr_reader :count, :ranges, :frames, :port, :setting, :id, :state

  # nil when there is no file
  def self.read(dir, dev)
    path = published(dir, dev)
    return nil unless path
    begin
      new(File.open(path, 'r') { |f| f.read })
    rescue SystemCallError             # removed just now
      nil
    end
  end

  def initialize(text)
    @count  = Hash.new(0)
    @ranges = []
    @frames = []
    part = nil
    text.split("\n").each do |line|
      if '{' == line[0] then head(line)
      elsif '"ranges":[' == line then part = :ranges
      elsif '"frames":[' == line then part = :frames
      elsif '[' == line[0]
        v = line.sub(/\],?\z/, '')[1..-1].split(',').map { |t| '"' == t[0] ? t[1...-1] : t.to_i }
        :ranges == part ? add_range(v) : @frames.push(v)
      end
    end
  end

  def head(line)
    @state   = line =~ /"state":"(\w+)"/ ? $1 : ''
    @port    = line =~ /"port":"([^"]*)"/ ? $1 : ''
    @setting = line =~ /"setting":"([^"]*)"/ ? $1 : ''
    @mode    = line =~ /"mode":"(\w+)"/ ? $1 : ''
    @pid     = line =~ /"pid":(\d+)/ ? $1.to_i : 0
    @epoch   = line =~ /"epoch":(\d+)/ ? $1.to_i : 0
    @id      = [@pid, line =~ /"start":(\d+)/ ? $1.to_i : 0]
    line.scan(/"(frames|request|response|write|exception|crc|other)":(\d+)/).each { |k, n| @count[k.to_sym] = n.to_i }
  end

  def add_range(v)
    r = RegRange.new(v[0].to_sym, v[1], v[2], v[3])
    r.time    = v[4]
    r.written = (1 == v[5])
    r.raw     = v[6]
    r.values  = v[6].scan(/..../).map { |w| w.to_i(16) }
    v[7].split(' ').each { |i| r.changed[i.to_i] = true }
    @ranges.push(r)
  end

  # does the monitor that wrote it still run?
  def live?
    'run' == @state && (Time.now.to_i - @epoch).abs <= STALE && File.exist?("/proc/#{@pid}")
  end

  def text
    live? ? ('service' == @mode ? 'service' : "ekit #{@pid}") : 'stopped'
  end

  # the settings asked for (a part of them may be given) that are not the ones in use
  def differs(setting)
    used = @setting.downcase.split(',')
    setting.downcase.split(',').reject do |s|
      used.include?(s) || ('none' == s && !used.include?('odd') && !used.include?('even')) || ('one' == s && !used.include?('two'))
    end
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

def log_frame(logf, mon, kind, hex, date = nil)
  return unless logf
  logf.write("#{date || Core.date} #{kind}: #{hex}\n")
  logf.write("    #{mon.values}\n") if mon.values
end

# the monitor on the screen or for max frames: shows what another monitor of the port publishes
def view_port(mon, dir, dev, setting, max, logf)
  n    = 0
  note = nil
  load = lambda do
    snap = Snapshot.read(dir, dev)
    if snap && 'run' == snap.state
      mon.follow(snap) do |date, kind, hex|
        log_frame(logf, mon, kind, hex, date)
        n += 1
      end
      diff = snap.differs(setting)
      note = diff.empty? ? '' : "  (not in use: #{diff.join(',')})"
      mon.title = "#{snap.port},#{snap.setting}#{note}"
      mon.view  = snap.text
    else
      mon.view  = 'stopped'
    end
    'stopped' != mon.view
  end
  if max
    live = load.call
    raise RuntimeError, "#{dev}: no monitor is running" if !live && 0 == n
    while live && n < max
      WorkerThread.ms_sleep(250)
      live = load.call
    end
    print "VIEW (#{mon.view})  #{mon.title}\n"
    print_ranges(mon)
    return
  end
  Core.rawkey(true)
  begin
    print CSI + '2J'
    time = 0
    loop do
      now = Time.now.to_f
      if 0.5 <= (now - time).abs
        load.call
        mon.draw
        time = now
      end
      next unless IO.select([STDIN], nil, nil, 0.25)
      keys = split_keys(STDIN.sysread(64))
      break if keys.include?('q') || keys.include?('Q') || keys.include?("\x03")
      keys.each { |key| mon.key(key) }
      mon.draw
    end
  rescue EOFError                      # the terminal is gone
  ensure
    Core.rawkey(false)
    print CSI + '0m' + CSI + '2J' + CSI + 'H'
  end
end

# --service: open the port; while it is not free, say so (unless a monitor there publishes) and try again
def wait_port(port, dev, dir, pub)
  last = nil
  loop do
    begin
      return Smon.new(port)
    rescue RuntimeError => e
      snap = Snapshot.read(dir, dev)
      unless snap && snap.live?
        line = Smon.comlist(:open).find { |l| l =~ /\A\*(\S+)/ && port_name($1) == port_name(dev) }
        pub.wait(e.message, line && line =~ /\((.*)\)\s*\z/ ? $1 : '')
      end
      print "#{e.message}: waiting\n" if last != e.message
      last = e.message
    end
    WorkerThread.ms_sleep(2000)
  end
end

logf = nil
screen = false
smon = nil
pub  = nil
begin
  regs = RegDefs.new
  defs.each_with_index do |d, i|
    :file == d[0] ? regs.load(d[1]) : regs.add(d[1], "-f #{d[1]}")
  end
  mon  = (hart ? HartMonitor : raw ? RawMonitor : ModbusMonitor).new(port || play, regs)
  logf = log ? File.open(log, 'a') : nil
  dev, setting = split_port(port || play)
  if (serv || play.nil? || pdir != '/run/ekit') && !view && Dir.exist?(pdir)
    begin
      pub = Publisher.new(pdir, dev, setting, serv ? 'service' : 'cli', keep, hart ? 'hart' : raw ? 'unknown' : nil)
      pub.index
    rescue SystemCallError => e        # not a member of the group of the directory
      raise e if serv
      pub = nil
    end
  end
  raise RuntimeError, "#{pdir}: no such directory (--service publishes there)" if serv && nil == pub
  got = lambda do |bin|
    hex  = bin.dump
    kind = mon.frame(hex, (smon.time || [])[0])
    log_frame(logf, mon, kind, hex, mon.frames[-1][4])
    pub.frame(mon) if pub
  end
  # an event of the port: a frame (MODBUS: the bytes up to a gap; HART: what the parser finds in them)
  one  = lambda do |kind, hex|
    log_frame(logf, mon, kind, hex, mon.frames[-1][4])
    pub.frame(mon) if pub
  end
  event = lambda do |state, bin|
    if hart
      mon.idle(&one) if Smon::TO1 == state
      mon.feed(bin.dump, (smon.time || [Time.now.to_f])[0], &one) if (Smon::GAP == state || Smon::CACHE_FULL == state) && 0 < bin.length
    elsif (Smon::GAP == state || (raw && Smon::CACHE_FULL == state)) && 0 < bin.length      # raw: also data without a gap
      got.call(bin)
    end
  end
  if play
    # a log: the hex at the end of each line that does not start with a space (the values of -l)
    File.open(play, 'r') { |f| f.read }.split("\n").each do |line|
      break if max && max <= mon.total
      next if line =~ /\A\s/
      next unless line =~ /([0-9A-Fa-f]+)\s*\z/
      hex = $1.upcase
      if hart
        mon.feed(hex, Time.now.to_f, &one)
        mon.idle(&one)
        next
      end
      log_frame(logf, mon, mon.frame(hex), hex)
      pub.frame(mon) if pub
    end
    pub.tick(mon, true) if pub
    pub = nil                          # the file stays: a test of the web page and of --view
    print_ranges(mon)
  elsif view
    view_port(mon, pdir, dev, setting, max, logf)
  else
    begin
      smon = serv ? wait_port(port, dev, pdir, pub) : Smon.new(port)
    rescue RuntimeError => e
      snap = pub ? Snapshot.read(pdir, dev) : nil
      pub = nil
      raise e unless snap && snap.live?
      view_port(mon, pdir, dev, setting, max, logf)
    end
    if smon
      bin = BinEdit.new
      if pub
        smon.timer(Smon::CTIMER, 250)
        pub.tick(mon, true)
      end
      if max || serv
        # no screen: count the frames, then print the ranges
        print "#{port}: monitoring\n" if serv
        while nil == max || mon.total < max
          state = smon.read_wait(bin)
          break if Smon::CLOSE == state
          pub.tick(mon) if pub && Smon::CTIMER == state
          event.call(state, bin)
        end
        print_ranges(mon) if max
      else
        Core.rawkey(true)
        screen = true
        print CSI + '2J'
        mon.draw
        loop do
          k = Core.gets(smon, bin) do |idx, state|
            pub.tick(mon) if pub && Smon::CTIMER == state
            n = mon.total
            event.call(state, bin)
            mon.draw if n != mon.total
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
  pub.close if pub && smon
  smon.close if smon
  logf.close if logf
end
