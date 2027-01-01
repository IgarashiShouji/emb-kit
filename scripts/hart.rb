# HART frames: listen to a loop (or read a log) and show the frames (#29)
#
#   ekit hart mon [-c DEF]... [-l LOG] [-n COUNT] PORT[,SETTING...]     listen to a port, one line for each frame
#   ekit hart decode [-c DEF]... FILE... | -x HEX                       the frames of a log (or of one hex text)
#   ekit hart check DEF...                                              the errors in definition files
#
#   This script is in the ekit binary: "ekit hart -x DIR" writes it to DIR; then: ekit run DIR/hart.rb mon ...
#
# PORT: as for ekit mon; without settings 1200,odd,one (a HART modem), e.g. /dev/ttyUSB0 or /dev/ttyAMA3,9600,even.
#   It only listens: RTS is off, so the modem does not send. TO1= (default 300 ms without a byte) ends a
#   frame that was cut off; a whole frame ends with its byte count, not with a gap.
#
# options:
#   -c DEF    definitions (see below): the data as names and values; more than one file: a later line wins
#   -l LOG    mon: also add the lines to LOG (decode reads it)
#   -n COUNT  stop after COUNT lines
#   -p N      a frame starts after N bytes FF or more (default 2)
#
# decode: the hex at the end of each line (after the last ": "; spaces between the bytes are allowed). The lines are
# one stream: a frame may go on in the next line (not in the lines of mon and decode: one frame each). Lines without hex at the end are not read.
#
# The frame, from public documents only (TI application report SLAAEH0, Wikipedia "Highway Addressable Remote
# Transducer Protocol"):
#   preamble FF..., delimiter, address (1 or 5 bytes), expansion (0-3), command, byte count, data, check
#   delimiter  bit 7: 5 byte address; bits 6-5: number of expansion bytes; bits 2-0: 1 burst, 2 request, 6 response
#   address    first byte: bit 7 primary master, bit 6 burst mode
#   data       of a response and a burst: 2 status bytes first (they are in the byte count)
#   check      XOR of all bytes from the delimiter to the last data byte
# What the commands, the data and the status mean is not known here: they are shown as hex, or as a definition file of the user says.
#
# definition file (UTF-8; "#" to the end of the line is a comment). All the commands, codes and names here are made up:
#   [format]                                   COMMAND and first bytes of the request data (hex): response data [ / request data]
#   C8: %u=unit F=level W/10=load              the longest key that fits is taken
#   C901: F=low F=high                         command C9, when the request data starts with 01
#   CA: bbb=a,b,c  /  %A6=tag %D=date          a "/" between blanks: then the format of the request data
#   [unit]                                     [CLASS:]CODE (hex): text, for %u; without a class: 00
#   07: unitA
#   02:07: unitB
#   [status]                                   bit 7 .. 0: text, for the second status byte and %S
#   7: flagA
#   [response]                                 [COMMAND:]CODE (hex): text, for the first status byte
#   05: errorA
#   [float]                                    the 4 bytes of a float (hex): text
#   7FA00000: none
# format: values with blanks between them, as letters of bin2format (capital: big endian, as in HART):
#   b c (8 bits) w s (16) d i (32) q j (64) f v (float, double) aN (text) hN (hex), and for HART:
#   %u unit code   %c class of the %u after it   %S 8 bits, each with its name of [status]   %D day, month, year - 1900
#   %AN packed ASCII, N bytes (4 characters in 3)   %hN unsigned, N bytes (1 .. 4)
#   INTEGER/N divided by N   ...=NAME[,NAME...] the names; a value without a name is D0, D1 .. (the byte in the data), Q0 .. in a request
# Data shorter than the format: the values that are there. Longer: the rest as hex.

class HartError < StandardError; end

# one frame, or bytes that are not one. kind: :request :response :burst, :check (the check byte is wrong),
# :short (cut off), :noise (no frame)
class HartFrame
  TYPES = { 1 => :burst, 2 => :request, 6 => :response }
  attr_reader :kind, :type, :time, :end_time, :bytes, :preamble, :delimiter, :address, :expansion, :command, :count,
              :status, :data, :check, :sum
  attr_accessor :request               # of a response: its request (HartFrame), nil: not seen

  # the length from the delimiter at b[d] to the check byte; nil: not enough bytes to know it
  def self.size(b, d)
    n = 1 + (0 != (b[d] & 0x80) ? 5 : 1) + ((b[d] >> 5) & 3)
    b.size <= d + n + 1 ? nil : n + 2 + b[d + n + 1] + 1
  end

  # bytes: with the preamble; d: the place of the delimiter, nil: noise; time, end_time: of the first / last byte
  def initialize(bytes, d, time, end_time)
    @bytes, @time, @end_time = bytes, time, end_time
    @preamble = d || 0
    @kind = :noise
    return unless d
    b = bytes[d..-1]
    @delimiter = b[0]
    @type = TYPES[b[0] & 7]
    @kind = :short
    at = 1
    n  = long? ? 5 : 1
    return if b.size < at + n
    @address   = b[at, n]
    at += n
    n = (b[0] >> 5) & 3
    return if b.size < at + n
    @expansion = b[at, n]
    at += n
    @command   = b[at]
    @count     = b[at + 1]
    at += 2
    return if nil == @count
    @data  = b[at, @count] || []
    whole  = b.size == at + @count + 1
    if :request != @type && 2 <= @data.size
      @status = @data[0, 2]
      @data   = @data[2..-1]
    end
    return unless whole
    @check = b[-1]
    @sum   = b[0...-1].inject(0) { |x, c| x ^ c }
    @kind  = @sum == @check ? @type : :check
  end

  def long?
    0 != (@delimiter & 0x80)
  end

  def good?
    nil != @check && @sum == @check
  end

  def primary?
    0 != (@address[0] & 0x80)
  end

  def burst_mode?
    0 != (@address[0] & 0x40)
  end

  # the address without the bits of the master and the burst mode
  def device
    [@address[0] & 0x3F] + @address[1..-1]
  end

  def hex(list = @bytes)
    list.map { |c| sprintf('%02X', c) }.join
  end

  # the fields as text; short frame: those that are there; defs: HartDefs, nil: the data as hex
  def text(defs = nil)
    return '' if nil == @delimiter
    out = []
    if @address
      out.push(primary? ? 'primary' : 'secondary')
      out.push(long? ? "long #{hex(device)}" : "short #{device[0]}")
      out.push('burst-mode') if burst_mode?
    end
    out.push("exp #{hex(@expansion)}") if @expansion && !@expansion.empty?
    out.push("cmd #{@command}") if @command
    out.push("len #{@count}") if @count
    if @status
      names = defs && good? ? defs.status(@command, @status) : []
      out.push("status #{hex(@status)}" + (names.empty? ? '' : " (#{names.join(', ')})"))
    end
    if @data && !@data.empty?
      vals = defs && good? ? defs.values(self) : nil
      out.push('data ' + (vals ? vals.map { |n, t| "#{n}=#{t}" }.join(' ') : hex(@data)))
    end
    out.push(sprintf('check %02X, not %02X', @check, @sum)) if :check == @kind
    out.join(' ')
  end

  # KIND FIELDS: HEX
  def line(defs = nil)
    name = { check: 'CHECK error', short: 'cut off' }[@kind] || @kind.to_s
    name += " (#{@type})" if (:check == @kind || :short == @kind)
    t = text(defs)
    sprintf('%-8s', name) + (t.empty? ? '' : ' ' + t) + ': ' + hex
  end
end

# finds the frames in a stream of bytes: the byte count ends a frame, flush (a long time without a byte) one cut off
class HartParser
  MAX_NOISE = 512                      # bytes without a start of a frame are given out at this number

  def initialize(min = 2)
    @min  = min
    @buf  = []
    @at   = []                         # the time of each byte
    @last = nil                        # the last request
  end

  # bytes: Integers; times: as many; gives the frames that are complete
  def feed(bytes, times, &block)
    @buf += bytes
    @at  += times
    run(false, &block)
  end

  # no more bytes to come for what is in the buffer
  def flush(&block)
    run(true, &block)
  end

  private

  # the next start of a frame from i on: [first FF, delimiter] or nil
  def start(i, min = @min)
    n = 0
    while i < @buf.size
      c = @buf[i]
      if 0xFF == c then n += 1
      else
        return [i - n, i] if min <= n && HartFrame::TYPES[c & 7]
        n = 0
      end
      i += 1
    end
    nil
  end

  def take(n, d)
    f = HartFrame.new(@buf[0, n], d, @at[0], @at[n - 1])
    @buf = @buf[n..-1]
    @at  = @at[n..-1]
    if :request == f.kind
      @last = f
    elsif :response == f.kind
      r = @last
      f.request = r if r && r.command == f.command && r.long? == f.long? && r.device == f.device && r.primary? == f.primary?
      @last = nil
    elsif :burst != f.kind && :noise != f.kind
      @last = nil                      # a damaged frame: what comes next may not belong to the request before it
    end
    f
  end

  # in a damaged frame (the delimiter at d, n bytes): the start of the next frame, when the damaged one took a part of
  # it: a whole frame with a right check byte, or the beginning of one (then 4 bytes FF or more, as FF is in data too)
  def inside(d, n)
    i = d + 1
    while (s = start(i))
      return nil if n <= s[0]
      len = HartFrame.size(@buf, s[1])
      if len && s[1] + len <= @buf.size
        return s[0] if 0 == @buf[s[1], len].inject(0) { |x, c| x ^ c }
      elsif 4 <= s[1] - s[0]
        return s[0]
      end
      i = s[1] + 1
    end
    nil
  end

  def run(all)
    until @buf.empty?
      s = start(0)
      if nil == s
        yield take(@buf.size, nil) if all || MAX_NOISE <= @buf.size
        return
      end
      if 0 < s[0]                      # bytes before the preamble
        yield take(s[0], nil)
        next
      end
      d   = s[1]
      len = HartFrame.size(@buf, d)
      if nil == len || @buf.size < d + len
        return unless all
        yield take(inside(d, @buf.size) || @buf.size, d)
      elsif 0 == @buf[d, len].inject(0) { |x, c| x ^ c }
        yield take(d + len, d)
      else
        yield take(inside(d, d + len) || d + len, d)
      end
    end
  end
end

# the definitions of the user: what is in the data of the commands
class HartDefs
  SIZES  = { 'c' => 1, 'b' => 1, 's' => 2, 'w' => 2, 'i' => 4, 'd' => 4, 'f' => 4, 'j' => 8, 'q' => 8, 'v' => 8 }
  PIECE  = /%[cuSD]|%[Ah]\d+|[aAhH]\d+|[cbsSwWiIdDfFjJqQvV]/
  TABLES = %w[unit status response float]
  BIN    = BinEdit.new(1)              # one for all: ekit keeps every BinEdit until it ends
  attr_reader :errors, :formats, :tables     # errors: ["FILE:LINE: message: text"]

  def initialize
    @formats = {}                      # 'C901' => [the response, the request]: [[piece, size, divisor, name], ...]
    @tables  = {}
    TABLES.each { |t| @tables[t] = {} }
    @errors  = []
  end

  def load(path)
    parse(File.open(path, 'r') { |f| f.read }, path)
  end

  # a line with an error gives nothing but the error
  def parse(text, where = 'line')
    section = nil
    text = text.byteslice(3, text.bytesize) if text.bytes[0, 3] == [0xEF, 0xBB, 0xBF]
    text.split("\n").each_with_index do |line, i|
      line = line.sub(/#.*/, '').strip
      next if line.empty?
      if line =~ /\A\[(.*)\]\z/
        section = $1.strip.downcase
        msg = (%w[register format] + TABLES).include?(section) ? nil : 'the section: [format] [unit] [status] [response] [float]'
      else
        msg = 'register' == section ? nil : add(section, line)     # [register]: of a MODBUS port
      end
      @errors.push("#{where}:#{i + 1}: #{msg}: #{line}") if msg
    end
    self
  end

  # returns the error or nil
  def add(section, line)
    hex = '[0-9A-Fa-f][0-9A-Fa-f]'
    case section
    when 'format'
      m = /\A((#{hex})+)\s*:\s*(.*)\z/.match(line)
      return 'COMMAND (hex): FORMAT [ / FORMAT of the request]' unless m
      parts = [[]]
      m[3].split(/\s+/).each { |w| '/' == w ? parts.push([]) : parts[-1].push(w) }
      return 'one "/" at most' if 2 < parts.size
      parts = parts.map { |p| format(p) }
      bad   = parts.find { |p| p.is_a?(String) }
      return bad if bad
      @formats[m[1].upcase] = parts
    when 'unit', 'response'
      m = /\A((#{hex}):)?(#{hex})\s*:\s*(.+)\z/.match(line)
      return '[XX:]XX (hex): TEXT' unless m
      @tables[section]["#{m[2] ? m[2].upcase : ('unit' == section ? '00' : '')}:#{m[3].upcase}"] = m[4]
    when 'status'
      m = /\A([0-7])\s*:\s*(.+)\z/.match(line)
      return 'BIT (0 .. 7): TEXT' unless m
      @tables[section][m[1].to_i] = m[2]
    when 'float'
      m = /\A((#{hex}){4})\s*:\s*(.+)\z/.match(line)
      return 'XXXXXXXX (hex): TEXT' unless m
      @tables[section][m[1].upcase] = m[3]
    else
      return 'a section first: [format] ..'
    end
    nil
  end

  # the second status byte as the names of its bits
  def bits(v)
    return [] if @tables['status'].empty?
    7.downto(0).select { |i| 0 != (v >> i) & 1 }.map { |i| @tables['status'][i] || "bit #{i}" }
  end

  # the names for the two status bytes
  def status(command, b)
    code = sprintf('%02X', b[0])
    name = @tables['response'][sprintf('%02X:%s', command, code)] || @tables['response'][":#{code}"]
    (name ? [name] : []) + bits(b[1])
  end

  # the format for a command: request: its data (bytes), nil: not seen, :none: a burst
  def find(command, request)
    cmd = sprintf('%02X', command)
    return @formats[cmd] if :none == request || (nil == request && @formats.keys.none? { |k| k.size > 2 && k[0, 2] == cmd })
    return nil if nil == request
    key = cmd + request.map { |c| sprintf('%02X', c) }.join
    @formats[@formats.keys.select { |k| key[0, k.size] == k }.max_by { |k| k.size }]
  end

  # [[name, text, first byte], ...] of a good frame, nil: no format
  def values(f)
    ask = :request == f.type
    fmt = find(f.command, ask ? f.data : :burst == f.type ? :none : f.request && f.request.data)
    fmt = fmt && fmt[ask ? 1 : 0]
    fmt && !fmt.empty? ? split(fmt, f.data, ask ? 'Q' : 'D') : nil
  end

  def split(fmt, b, area = 'D')
    out = []
    at  = 0
    cls = '00'
    fmt.each do |piece, size, div, name|
      break if b.size < at + size
      part = b[at, size]
      cls  = sprintf('%02X', part[0]) if '%c' == piece
      out.push([name || "#{area}#{at}", value(piece, part, div, cls), at])
      at += size
    end
    out.push(["#{area}#{at}", b[at..-1].map { |c| sprintf('%02X', c) }.join, at]) if at < b.size
    out
  end

  private

  def format(words)
    out = []
    words.each do |w|
      i     = w.index('=')
      names = i ? w[(i + 1)..-1].split(',') : []
      rest  = i ? w[0...i] : w
      n     = out.size
      until rest.empty?
        m = /\A(#{PIECE.source})(\/(\d+))?/.match(rest)
        return "the format: #{rest}" unless m
        piece = m[1]
        t     = piece[-1]
        size  = if piece =~ /\d/ then piece[/\d+/].to_i
                elsif '%D' == piece then 3
                elsif '%' == piece[0] then 1
                else SIZES[t.downcase]
                end
        return "the format: #{piece}: the number of bytes" if size < 1 || 255 < size || (piece =~ /\A%h/ && 4 < size) || (piece =~ /\A%A/ && 0 != size % 3)
        div = m[3] && m[3].to_i
        return "the format: #{m[0]}: integers can be divided, by 1 or more" if div && (div < 1 || piece !~ /\A(%h\d+|[cbsSwWiIdDjJqQ])\z/)
        out.push([piece, size, div, nil])
        rest = rest[m[0].size..-1]
      end
      return "the format: #{w}: more names than values" if out.size - n < names.size
      return "the format: #{w}: a name without a value" if out.size == n
      names.each_with_index { |s, k| out[n + k][3] = s unless s.empty? }
    end
    out
  end

  def value(piece, b, div, cls)
    hex = b.map { |c| sprintf('%02X', c) }.join
    case piece[0, 2]
    when '%c' then return "0x#{hex}"
    when '%u' then return @tables['unit']["#{cls}:#{hex}"] || @tables['unit']["00:#{hex}"] || "0x#{hex} (unknown)"
    when '%S' then return bits(b[0]).empty? ? "0x#{hex}" : "0x#{hex} (#{bits(b[0]).join(', ')})"
    when '%D'
      return hex unless (1..31).include?(b[0]) && (1..12).include?(b[1])
      return sprintf('%04d-%02d-%02d', 1900 + b[2], b[1], b[0])
    when '%A'
      return '"' + b.each_slice(3).map { |x, y, z|
        [x >> 2, (x & 3) << 4 | y >> 4, (y & 15) << 2 | z >> 6, z & 63].map { |c| (c < 32 ? c + 64 : c).chr }.join
      }.join.sub(/ +\z/, '') + '"'
    when '%h' then v = b.inject(0) { |x, c| x * 256 + c }
    else
      if 'f' == piece.downcase
        name = @tables['float'][('f' == piece ? b.reverse : b).map { |c| sprintf('%02X', c) }.join]
        return name if name
      end
      BIN.resize(b.size)
      BIN.write(0, hex)
      v = BIN.get(0, piece)
      v = v[0] if v.is_a?(Array)
      case piece[0]
      when 'q', 'Q'                    # get gives a Float from 2 ** 63 on: not exact
        v = ('q' == piece ? b.reverse : b).map { |c| sprintf('%02X', c) }.join.to_i(16) if v.is_a?(Float) && nil == div
      when 'f', 'F', 'v', 'V'
        return v < 0 ? '-Infinity' : 'Infinity' if v.infinite?
        return sprintf('f' == piece.downcase ? '%.7g' : '%.15g', v)
      when 'a', 'A' then return '"' + printable(v) + '"'
      end
    end
    div ? sprintf('%.15g', v / div.to_f) : v.to_s
  end

  # not UTF-8: "." for each byte over 7F
  def printable(v)
    v.delete("\0").gsub(/[\x00-\x1f\x7f]/, '.')
  rescue ArgumentError
    v.bytes.reject { |c| 0 == c }.map { |c| c < 0x20 || 0x7F <= c ? '.' : c.chr }.join
  end
end

# the definition files of -c; nil: none
def hart_defs(files)
  return nil if files.empty?
  defs = HartDefs.new
  files.each { |f| defs.load(f) }
  raise HartError, defs.errors[0] unless defs.errors.empty?
  defs
end

def hart_check(files)
  defs = HartDefs.new
  files.each { |f| defs.load(f) }
  defs.errors.each { |e| print e, "\n" }
  raise HartError, "#{defs.errors.size} in the definitions" unless defs.errors.empty?
  print "ok: #{defs.formats.size} formats, ", HartDefs::TABLES.map { |t| "#{t} #{defs.tables[t].size}" }.join(', '), "\n"
end

def hart_bytes(hex)
  hex.scan(/../).map { |s| s.to_i(16) }
end

# the bits of a character on the line and the baud rate of the settings of a port
def hart_line(port)
  baud = 1200
  bits = 11
  port.split(',')[1..-1].each do |s|
    case s.downcase
    when /\A\d+\z/ then baud = s.to_i
    when 'none' then bits -= 1
    when 'two' then bits += 1
    end
  end
  [bits, baud]
end

def hart_mon(port, opt)
  log = opt[:log] ? File.open(opt[:log], 'a') : nil
  bits, baud = hart_line(port)
  parser = HartParser.new(opt[:min])
  n    = 0
  show = lambda do |f|
    return if opt[:max] && opt[:max] <= n
    n += 1
    line = "#{Core.date(f.time)} #{f.line(opt[:defs])}"
    print line, "\n"
    if log
      log.write(line + "\n")
      log.flush
    end
  end
  smon = Smon.new(port)
  begin
    bin = BinEdit.new
    while nil == opt[:max] || n < opt[:max]
      state = smon.read_wait(bin)
      break if Smon::CLOSE == state
      case state
      when Smon::GAP, Smon::CACHE_FULL
        next if 0 == bin.length
        bytes = hart_bytes(bin.dump)
        at = (smon.time || [Time.now.to_f])[0]
        parser.feed(bytes, (0...bytes.size).map { |i| at + i * bits / baud.to_f }, &show)
      when Smon::TO1
        parser.flush(&show)
      end
    end
  ensure
    smon.close
    log.close if log
  end
end

def hart_decode(files, opt)
  lines = opt[:hex] ? [opt[:hex]] : files.map { |n| File.open(n, 'r') { |f| f.read }.split("\n") }.flatten
  parser = HartParser.new(opt[:min])
  n    = 0
  show = lambda do |f|
    return if opt[:max] && opt[:max] <= n
    n += 1
    print f.time.empty? ? '' : f.time + ' ', f.line(opt[:defs]), "\n"
  end
  lines.each do |line|
    line = line.strip
    hex  = (i = line.rindex(': ')) ? line[(i + 2)..-1] : line
    hex  = hex[/(\A|\s)([0-9A-Fa-f][0-9A-Fa-f]\s*)+\z/].to_s.gsub(/\s+/, '')
    next if hex.empty?
    own   = line =~ /(\A|\s)(request|response|burst|noise|CHECK error|cut off) .*: /    # a line of mon or decode: one frame
    parser.flush(&show) if own
    date  = line[/\A\d+\/\d+\/\d+ \d+:\d+:\d+(\.\d+)?/] || ''
    bytes = hart_bytes(hex)
    parser.feed(bytes, [date] * bytes.size, &show)
    parser.flush(&show) if own
  end
  parser.flush(&show)
  raise HartError, 'no hex data' if 0 == n && nil == opt[:max]
end

def hart_usage
  print "usage: ekit hart mon [-c DEF]... [-l LOG] [-n COUNT] [-p N] PORT[,SETTING...]\n"
  print "       ekit hart decode [-c DEF]... [-n COUNT] [-p N] FILE... | -x HEX\n"
  print "       ekit hart check DEF...\n"
  print "       ekit hart -x DIR\n\n"
  print "  mon       listen to a port (without settings 1200,odd,one: a HART modem), one line for each frame\n"
  print "  decode    the frames of a log (the hex at the end of each line) or of HEX\n"
  print "  check     the errors in definition files\n"
  print "  -c DEF    definitions of the data (format: at the top of hart.rb, see -x)\n"
  print "  -l LOG    mon: also add the lines to LOG\n"
  print "  -n COUNT  stop after COUNT lines\n"
  print "  -p N      a frame starts after N bytes FF or more (default 2)\n"
  print "  -x DIR    write the script (hart.rb) to DIR\n"
end

def hart_main(args)
  mode = args.shift
  return hart_usage if %w[-h --help].include?(mode) || args.include?('-h') || args.include?('--help')
  raise HartError, 'mon, decode or check (ekit hart -h)' unless %w[mon decode check].include?(mode)
  opt = { min: 2 }
  defs = []
  pos = []
  num = lambda do |a|
    v = args.shift.to_s
    raise HartError, "#{a}: a number from 1 on" unless v =~ /\A[1-9]\d*\z/
    v.to_i
  end
  while (a = args.shift)
    case a
    when '-c' then defs.push(args.shift || raise(HartError, '-c: no DEF'))
    when '-l' then opt[:log] = args.shift || raise(HartError, '-l: no LOG')
    when '-x' then opt[:hex] = args.shift || raise(HartError, '-x: no HEX')
    when '-n' then opt[:max] = num.call(a)
    when '-p' then opt[:min] = num.call(a)
    when /\A-/ then raise HartError, "unknown option: #{a}"
    else pos.push(a)
    end
  end
  if 'check' == mode
    raise HartError, 'check: only definition files' if opt.size > 1
    raise HartError, 'give a definition file' if (defs += pos).empty?
    return hart_check(defs)
  end
  opt[:defs] = hart_defs(defs)
  if 'mon' == mode
    raise HartError, 'mon: -x is for decode' if opt[:hex]
    raise HartError, 'give one PORT' unless 1 == pos.size
    hart_mon(pos[0], opt)
  else
    raise HartError, 'decode: -l is for mon' if opt[:log]
    raise HartError, 'give FILE or -x HEX' unless opt[:hex] ? pos.empty? : !pos.empty?
    raise HartError, '-x: not hex' if opt[:hex] && opt[:hex] !~ /\A\s*([0-9A-Fa-f][0-9A-Fa-f]\s*)+\z/
    hart_decode(pos, opt)
  end
end

if Core.args[0] != 'hart-library'           # a script after this one uses the classes: ekit run ekit:hart.rb,my.rb hart-library
  begin
    hart_main(Core.args.dup)
  rescue HartError, RuntimeError, SystemCallError => e
    puts "error: #{e.message}"
    exit(1)
  end
end
