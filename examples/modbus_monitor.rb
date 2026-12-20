# MODBUS RTU monitor: listen to a bus and show the input registers and holding registers in use
#
#   ekit run modbus_monitor.rb PORT[,SETTING...] [-c COUNT] [-l LOG]
#
# PORT: as for "ekit mon", e.g. /dev/ttyUSB0,9600,none,one,GAP=5 or COM3,19200,even,one,GAP=5.
#   GAP= is the end of a frame: set it shorter than the time between a request and its response.
# -c COUNT: no screen; stop after COUNT frames and print the ranges (a test without a terminal)
# -l LOG: also write each frame to LOG (time, kind, hex)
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

port = nil
max  = nil
log  = nil
args = Core.args.dup
while (a = args.shift)
  case a
  when '-c' then max = args.shift.to_i
  when '-l' then log = args.shift
  else port = a
  end
end
if nil == port
  print "usage: ekit run modbus_monitor.rb PORT[,SETTING...] [-c COUNT] [-l LOG]\n"
  exit(1)
end

CSI = "\e["
REV = CSI + '7m'
RED = CSI + '31m'
YEL = CSI + '33m'
OFF = CSI + '0m'
KINDS = [[:ir, 'Input Register'], [:hr, 'Holding Register']]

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
  attr_reader :frames, :ranges

  def initialize(port)
    @port    = port
    @ranges  = {}                      # [kind, slave, start, count] => RegRange
    @pending = {}                      # slave => [kind, start, count]: the last read request
    @frames  = []                      # [time, kind, hex]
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
        range(kind, slave, req[1], req[2]).update(values, hex[6, b[2] * 2], false)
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
      range(:hr, slave, word(b, 2), 1).update([word(b, 4)], hex[8, 4], true)
      'write    FC06'
    when 0x10
      return 'response FC10' if 8 == b.size
      n = word(b, 4)
      range(:hr, slave, word(b, 2), n).update((0...n).map { |i| word(b, 7 + i * 2) }, hex[14, n * 4], true)
      'write    FC10'
    else
      sprintf('FC%02X', fc)
    end
  end

  def frame(hex)
    kind = decode(hex)
    @last = hex
    @frames.push([Core.date[11..-1], kind, hex])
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

  def fit(text, width)
    text.length > width ? text[0, width] : text + ' ' * (width - text.length)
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
      per = [right_w / 14, 1].max
      cur.values.each_slice(per).with_index do |vals, row|
        break if right.size >= top_h
        text = ''
        plain = 0
        vals.each_with_index do |v, k|
          i = row * per + k
          cell = sprintf('%6d: %04X  ', cur.start + i, v)
          text += cur.changed[i] ? REV + cell + OFF : cell
          plain += cell.length
        end
        right.push([text + ' ' * [right_w - plain, 0].max, :styled])
      end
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
    shown = @frames.last(bottom_h)
    bottom_h.times do |i|
      f = shown[i]
      if f
        text = fit(sprintf('%s %-14s %s', f[0], f[1], f[2]), cols)
        bad  = ('CRC error' == f[1] || f[1] =~ /^exception/)
        out += (bad ? RED + text + OFF : (f[1] =~ /^write/ ? YEL + text + OFF : text))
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

mon  = ModbusMonitor.new(port)
logf = log ? File.open(log, 'a') : nil
begin
  Smon.open(port) do |smon|
    bin = BinEdit.new
    if max
      # no screen: count the frames, then print the ranges
      while mon.frames.size < max
        state = smon.read_wait(bin)
        break if Smon::CLOSE == state
        next unless Smon::GAP == state && 0 < bin.length
        kind = mon.frame(bin.dump)
        logf.write("#{Core.date} #{kind}: #{bin.dump}\n") if logf
      end
      mon.list.each do |text, r|
        print r ? "  #{text}: #{r.values.map { |v| sprintf('%04X', v) }.join(' ')}\n" : "#{text}\n"
      end
    else
      Core.rawkey(true)
      print CSI + '2J'
      mon.draw
      loop do
        k = Core.gets(smon, bin) do |idx, state|
          if Smon::GAP == state && 0 < bin.length
            kind = mon.frame(bin.dump)
            logf.write("#{Core.date} #{kind}: #{bin.dump}\n") if logf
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
      print CSI + '0m' + CSI + '2J' + CSI + 'H'
    end
  end
rescue RuntimeError => e
  Core.rawkey(false)
  print e.message, "\n"
  exit(1)
ensure
  logf.close if logf
end
