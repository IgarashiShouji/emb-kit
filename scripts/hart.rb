# HART frames: listen to a loop (or read a log) and show the frames (#29)
#
#   ekit hart mon [-l LOG] [-n COUNT] PORT[,SETTING...]     listen to a port, one line for each frame
#   ekit hart decode FILE... | -x HEX                       the frames of a log (or of one hex text)
#
#   This script is in the ekit binary: "ekit hart -x DIR" writes it to DIR; then: ekit run DIR/hart.rb mon ...
#
# PORT: as for ekit mon; without settings 1200,odd,one (a HART modem), e.g. /dev/ttyUSB0 or /dev/ttyAMA3,9600,even.
#   It only listens: RTS is off, so the modem does not send. TO1= (default 300 ms without a byte) ends a
#   frame that was cut off; a whole frame ends with its byte count, not with a gap.
#
# options:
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
# What the commands, the data and the status mean is not known here: they are shown as hex.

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

  # the fields as text; short frame: those that are there
  def text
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
    out.push("status #{hex(@status)}") if @status
    out.push("data #{hex(@data)}") if @data && !@data.empty?
    out.push(sprintf('check %02X, not %02X', @check, @sum)) if :check == @kind
    out.join(' ')
  end

  # KIND FIELDS: HEX
  def line
    name = { check: 'CHECK error', short: 'cut off' }[@kind] || @kind.to_s
    name += " (#{@type})" if (:check == @kind || :short == @kind)
    t = text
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
    line = "#{Core.date(f.time)} #{f.line}"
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
    print f.time.empty? ? '' : f.time + ' ', f.line, "\n"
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
  print "usage: ekit hart mon [-l LOG] [-n COUNT] [-p N] PORT[,SETTING...]\n"
  print "       ekit hart decode [-n COUNT] [-p N] FILE... | -x HEX\n"
  print "       ekit hart -x DIR\n\n"
  print "  mon       listen to a port (without settings 1200,odd,one: a HART modem), one line for each frame\n"
  print "  decode    the frames of a log (the hex at the end of each line) or of HEX\n"
  print "  -l LOG    mon: also add the lines to LOG\n"
  print "  -n COUNT  stop after COUNT lines\n"
  print "  -p N      a frame starts after N bytes FF or more (default 2)\n"
  print "  -x DIR    write the script (hart.rb) to DIR\n"
end

def hart_main(args)
  mode = args.shift
  return hart_usage if %w[-h --help].include?(mode) || args.include?('-h') || args.include?('--help')
  raise HartError, 'mon or decode (ekit hart -h)' unless %w[mon decode].include?(mode)
  opt = { min: 2 }
  pos = []
  num = lambda do |a|
    v = args.shift.to_s
    raise HartError, "#{a}: a number from 1 on" unless v =~ /\A[1-9]\d*\z/
    v.to_i
  end
  while (a = args.shift)
    case a
    when '-l' then opt[:log] = args.shift || raise(HartError, '-l: no LOG')
    when '-x' then opt[:hex] = args.shift || raise(HartError, '-x: no HEX')
    when '-n' then opt[:max] = num.call(a)
    when '-p' then opt[:min] = num.call(a)
    when /\A-/ then raise HartError, "unknown option: #{a}"
    else pos.push(a)
    end
  end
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
