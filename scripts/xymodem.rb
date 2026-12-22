# XMODEM / YMODEM: send and receive files over a serial port (#9)
#
#   ekit xmodem send [-b 128|256|1024] [options] PORT FILE      send one file
#   ekit xmodem recv [-s] [options] PORT FILE                   receive one file
#   ekit ymodem send [-b 128|256|1024] [options] PORT FILE...   send files (name and size in block 0)
#   ekit ymodem recv [options] PORT [DIR]                       receive files into DIR (default .)
#
#   This script is in the ekit binary: "ekit xmodem -x DIR" writes it to DIR. Changed for a device,
#   it runs with: ekit run xymodem.rb xmodem|ymodem send|recv [options] PORT ...
#
# PORT: as for ekit mon, e.g. /dev/ttyUSB0,115200,none or COM5,115200,none
#
# options:
#   -b SIZE   block size of send: 128 (XMODEM, default), 1024 (XMODEM-1K; YMODEM default) or
#             256 (not in the standard: the block starts with HEAD_256 below; the device must know it)
#   -s        recv: checksum instead of CRC from the start (send: the receiver chooses)
#   -t MS     time out of an answer [ms] (default 10000; the first answer of the receiver: 60000)
#   -r N      retries of a block (default 10)
#   -q        no progress
#
# Blocks: SOH (128 bytes), STX (1024 bytes), HEAD_256 (256 bytes): the receiver takes any of them.
# Strings are bytes here: byteslice / bytesize / getbyte (ekit's mruby has MRB_UTF8_STRING).
# CRC: CRC-16/XMODEM (polynomial 0x1021, initial 0), high byte first. Checksum: sum of the data, 8 bits.
# XMODEM keeps the padding (0x1A) of the last block; YMODEM cuts the file to the size of block 0.

SOH = 0x01
STX = 0x02
HEAD_256 = 0x03          # not in the standard: the first byte of a 256 byte block (change it for a device)
EOT = 0x04
ACK = 0x06
NAK = 0x15
CAN = 0x18
CRC_C = 0x43             # 'C': the receiver asks for CRC
PAD = 0x1A
BLOCK_GAP = 5000         # [ms] the longest gap inside a block (#25: com0com with EmuBR=yes gives the data
                         # in bursts about 1 s apart, sometimes 2-3 s; XMODEM says 1 s)

BLOCK_SIZES = { SOH => 128, STX => 1024, HEAD_256 => 256 }
HEADS = { 128 => SOH, 1024 => STX, 256 => HEAD_256 }

class XYModemError < StandardError; end

# ------------------------------------------------------------------------------- check codes
CRC_TABLE = (0..255).map do |i|
  crc = i << 8
  8.times { crc = (crc & 0x8000) != 0 ? ((crc << 1) ^ 0x1021) & 0xFFFF : (crc << 1) & 0xFFFF }
  crc
end

# [ms] a clock for the time outs: Core.tick gives the time since its last call, so it is added up
# here (nothing else in this script calls Core.tick)
def xy_now
  $xy_clock = ($xy_clock || 0) + Core.tick
end

def xy_crc16(str)
  crc = 0
  str.each_byte { |b| crc = ((crc << 8) & 0xFFFF) ^ CRC_TABLE[((crc >> 8) ^ b) & 0xFF] }
  crc
end

def xy_sum8(str)
  sum = 0
  str.each_byte { |b| sum += b }
  sum & 0xFF
end

# a block: head, number, ~number, data (padded), CRC (2 bytes) or checksum (1 byte)
# pad: 0x1A for data, 0x00 for block 0 of YMODEM (name and size; the end)
def xy_block(num, data, size, crc, pad = PAD)
  data = data + pad.chr * (size - data.bytesize) if data.bytesize < size
  head = HEADS[size]
  raise XYModemError, "block size #{size}: 128, 256 or 1024" unless head
  check = crc ? [xy_crc16(data)].pack('n') : [xy_sum8(data)].pack('C')
  [head, num & 0xFF, 0xFF - (num & 0xFF)].pack('C*') + data + check
end

# block 0 of YMODEM: "name\0size [mtime mode ...]\0...": [name, size or nil], read as bytes (the name
# may be in any encoding: no String#split, which stops on a byte that is not UTF-8)
def xy_block0(data)
  bytes = data.bytes
  nul = bytes.index(0) || bytes.size
  name = data.byteslice(0, nul) || ''
  size = nil
  digits = bytes[(nul + 1)..-1] || []
  n = 0
  found = false
  digits.each do |b|
    break unless b >= 0x30 && b <= 0x39
    n = n * 10 + (b - 0x30)
    found = true
  end
  size = n if found
  [name, size]
end

# ------------------------------------------------------------------------------- serial port
class XYLink
  TICK = 20                                # [ms] the periodic timer that wakes read up

  def initialize(port)
    port = port + ',GAP=5' unless port =~ /,GAP=/i
    @smon = Smon.new(port)
    @smon.timer(Smon::CTIMER, TICK)
    @bin = BinEdit.new
    @buf = ''
  end

  def close
    @smon.close
  end

  def write(str)
    @smon.send(0, BinEdit.new(str.unpack('H*')[0]))
  end

  def put(*bytes)
    write(bytes.pack('C*'))
  end

  # n bytes (fewer: the time out came first)
  # idle: timeout_ms is the time without data (the time out starts again when data comes), for a
  # block that takes longer than that on a slow line (1024 bytes at 9600 bps: about 1.1 s)
  def read(n, timeout_ms, idle = false)
    deadline = xy_now + timeout_ms
    while @buf.bytesize < n
      break if xy_now >= deadline
      deadline = xy_now + timeout_ms if fill && idle
    end
    take(n)
  end

  # one byte as an integer, nil on time out
  def getc(timeout_ms)
    s = read(1, timeout_ms)
    s.empty? ? nil : s.getbyte(0)
  end

  # throw away what comes until the line is quiet for quiet_ms
  def purge(quiet_ms = 300)
    @buf = ''
    last = xy_now
    while xy_now - last < quiet_ms
      @buf = ''
      last = xy_now if fill
    end
    @buf = ''
  end

  private

  # wait for one event of Smon; true when data came
  def fill
    @bin.resize(0)
    state = @smon.read_wait(@bin)
    raise XYModemError, 'the port is closed' if state == Smon::CLOSE
    return false if @bin.length == 0
    @buf << [@bin.dump].pack('H*')
    true
  end

  def take(n)
    out = @buf.byteslice(0, n) || ''
    @buf = @buf.byteslice(n, @buf.bytesize - n) || ''
    out
  end
end

# ------------------------------------------------------------------------------- sender
class XYSender
  def initialize(link, opt)
    @link = link
    @opt = opt
  end

  # the first answer of the receiver: true (C: CRC) or false (NAK: checksum)
  def wait_start(timeout_ms)
    deadline = xy_now + timeout_ms
    cans = 0
    while xy_now < deadline
      c = @link.getc(deadline - xy_now)
      case c
      when CRC_C, NAK
        @link.purge(100)                     # more C / NAK left in the line: not answers of block 1
        return c == CRC_C
      when CAN
        cans += 1
        raise XYModemError, 'canceled by the receiver' if cans >= 2
      end
    end
    raise XYModemError, 'no answer of the receiver (C or NAK)'
  end

  # send a block until ACK
  def send_block(block, label)
    @opt[:retry].times do |n|
      @link.write(block)
      c = @link.getc(@opt[:timeout])
      return if c == ACK
      if c == CAN
        raise XYModemError, 'canceled by the receiver' if @link.getc(1000) == CAN
      end
      progress("\n#{label}: #{c.nil? ? 'no answer' : format('%02X', c)}, again (#{n + 1})") unless @opt[:quiet]
    end
    cancel
    raise XYModemError, "#{label}: no ACK after #{@opt[:retry]} tries"
  end

  def send_eot
    @opt[:retry].times do
      @link.put(EOT)
      return if @link.getc(@opt[:timeout]) == ACK      # YMODEM receivers NAK the first EOT
    end
    raise XYModemError, 'EOT: no ACK'
  end

  def cancel
    @link.put(CAN, CAN, CAN, CAN, CAN)
  end

  # the data blocks of one file (number from 1)
  def send_data(data, crc, size, name)
    size = 128 if !crc && size == 1024           # 1K needs CRC
    pos = 0
    num = 1
    total = data.bytesize
    while pos < total
      bsize = size
      bsize = 128 if size == 1024 && total - pos <= 128 && @opt[:ymodem]   # the last bytes: a short block
      chunk = data.byteslice(pos, bsize)
      send_block(xy_block(num, chunk, bsize, crc), "block #{num}")
      pos += chunk.bytesize
      num += 1
      progress("\r#{name}: #{pos}/#{total} bytes") unless @opt[:quiet]
    end
    send_eot
    progress("\r#{name}: #{total}/#{total} bytes, done\n") unless @opt[:quiet]
  end

  def xmodem(file)
    data = File.open(file, 'rb') { |f| f.read } || ''
    crc = wait_start(@opt[:first])
    send_data(data, crc, @opt[:size] || 128, File.basename(file))
  end

  def ymodem(files)
    files.each do |file|
      data = File.open(file, 'rb') { |f| f.read } || ''
      name = File.basename(file)
      crc = wait_start(@opt[:first])
      raise XYModemError, 'YMODEM needs CRC (the receiver sent NAK)' unless crc
      head = name + "\0" + "#{data.bytesize}\0"
      send_block(xy_block(0, head, head.bytesize <= 128 ? 128 : 1024, true, 0), 'block 0')
      crc = wait_start(@opt[:timeout])
      send_data(data, crc, @opt[:size] || 1024, name)
    end
    wait_start(@opt[:first])
    send_block(xy_block(0, '', 128, true, 0), 'end')    # block 0 without a name (all 0): the end
  end

  private

  def progress(msg)
    print msg
    $xy_open_line = !msg.end_with?("\n")
  end
end

# ------------------------------------------------------------------------------- receiver
class XYReceiver
  def initialize(link, opt)
    @link = link
    @opt = opt
  end

  # one block: [:block, num, data] / [:eot] / [:cancel] / [:bad] / [:timeout]
  def read_block(crc, timeout_ms)
    c = @link.getc(timeout_ms)
    return [:timeout] if c.nil?
    return [:eot] if c == EOT
    if c == CAN
      return [:cancel] if @link.getc(1000) == CAN
      return [:bad]
    end
    size = BLOCK_SIZES[c]
    return [:bad] unless size
    rest = @link.read(2 + size + (crc ? 2 : 1), BLOCK_GAP, true)   # the rest: no gap over BLOCK_GAP
    return [:bad] if rest.bytesize < 2 + size + (crc ? 2 : 1)
    num = rest.getbyte(0)
    return [:bad] if num != 0xFF - rest.getbyte(1)
    data = rest.byteslice(2, size)
    ok = crc ? (rest.byteslice(2 + size, 2).unpack('n')[0] == xy_crc16(data)) : (rest.getbyte(2 + size) == xy_sum8(data))
    ok ? [:block, num, data] : [:bad]
  end

  # ask with 'C' (or NAK) until the first block comes: [crc, block]
  # nums: the block numbers that may come first; another one is left in the line from an earlier
  # transfer and thrown away. again: the block before (its ACK was lost): ACK it once more
  def start(want_crc, nums, again = nil)
    crc = want_crc
    tries = 0
    @link.purge                   # bytes left in the line by an earlier transfer (#25: an old EOT was
                                  # taken for an empty file); the sender waits for our C / NAK
    deadline = xy_now + @opt[:first]
    while xy_now < deadline
      crc = false if crc && want_crc && tries >= 3 && !@opt[:ymodem]   # the sender does not know CRC
      @link.put(crc ? CRC_C : NAK)
      tries += 1
      blk = read_block(crc, 3000)
      next if blk[0] == :timeout
      if blk[0] == :block && blk[1] == again
        @link.put(ACK)
        next
      end
      return [crc, blk] unless blk[0] == :bad || (blk[0] == :block && !nums.include?(blk[1]))
      @link.purge
    end
    raise XYModemError, 'no block from the sender'
  end

  # data blocks from 1 until EOT; blk: the first one (from start), or nil
  def receive_data(crc, blk, name, size = nil)
    out = ''
    expect = 1
    errors = 0
    eots = 0
    loop do
      blk ||= read_block(crc, @opt[:timeout])
      case blk[0]
      when :block
        num = blk[1]
        if num == (expect & 0xFF)
          out << blk[2]
          expect += 1
          errors = 0
          @link.put(ACK)
          shown = size ? [out.bytesize, size].min : out.bytesize
          unless @opt[:quiet]
            print "\r#{name}: #{shown}#{size ? "/#{size}" : ''} bytes"
            $xy_open_line = true
          end
        elsif num == ((expect - 1) & 0xFF)
          @link.put(ACK)                          # the same block again: our ACK was lost
        else
          cancel
          raise XYModemError, "block #{num}: expected #{expect & 0xFF}"
        end
      when :eot
        if @opt[:ymodem] && eots == 0
          eots += 1
          @link.put(NAK)                          # YMODEM: NAK the first EOT
        else
          @link.put(ACK)
          break
        end
      when :cancel
        raise XYModemError, 'canceled by the sender'
      else
        errors += 1
        if errors > @opt[:retry]
          cancel
          raise XYModemError, "too many errors (#{errors - 1})"
        end
        @link.purge
        @link.put(NAK)
      end
      blk = nil
    end
    out = out.byteslice(0, size) if size
    unless @opt[:quiet]
      print "\r#{name}: #{out.bytesize} bytes, done\n"
      $xy_open_line = false
    end
    out
  end

  def xmodem(file)
    crc, blk = start(!@opt[:checksum], [1, 0])
    raise XYModemError, 'block 0: this is YMODEM (use ekit ymodem recv)' if blk[0] == :block && blk[1] == 0
    if blk[0] == :eot
      @link.put(ACK)
      data = ''
    else
      data = receive_data(crc, blk, File.basename(file))
    end
    File.open(file, 'wb') { |f| f.write(data) }
  end

  def ymodem(dir)
    count = 0
    loop do
      crc, blk = start(true, [0])
      raise XYModemError, 'expected block 0 (name and size)' unless blk[0] == :block && blk[1] == 0
      name, size = xy_block0(blk[2])
      @link.put(ACK)
      break if name.empty?                        # block 0 without a name: the end
      base = File.basename(name)
      raise XYModemError, "bad file name: #{name}" if base.empty? || base == '.' || base == '..'
      crc, blk = start(true, [1], 0)
      data = blk[0] == :eot ? (@link.put(ACK); '') : receive_data(crc, blk, base, size)
      File.open(File.join(dir, base), 'wb') { |f| f.write(data) }
      count += 1
    end
    count
  end

  def cancel
    @link.put(CAN, CAN, CAN, CAN, CAN)
  end
end

# ------------------------------------------------------------------------------- command line
def xy_usage
  puts <<~EOS
    usage: ekit xmodem send [-b 128|256|1024] [-t MS] [-r N] [-q] PORT FILE
           ekit xmodem recv [-s] [-t MS] [-r N] [-q] PORT FILE
           ekit ymodem send [-b 128|256|1024] [-t MS] [-r N] [-q] PORT FILE...
           ekit ymodem recv [-t MS] [-r N] [-q] PORT [DIR]
           ekit xmodem -x DIR       write this script (xymodem.rb) to DIR

    PORT: as for ekit mon, e.g. /dev/ttyUSB0,115200,none or COM5,115200,none
    -b SIZE  block size of send: 128 (XMODEM default), 1024 (XMODEM-1K, YMODEM default),
             256 (not in the standard: the block starts with 0x#{format('%02X', HEAD_256)})
    -s       recv: checksum instead of CRC
    -t MS    time out of an answer [ms] (default 10000)
    -r N     retries of a block (default 10)
    -q       no progress
  EOS
end

def xy_main(args)
  proto = args.shift
  opt = { size: nil, checksum: false, timeout: 10_000, first: 60_000, retry: 10, quiet: false }
  pos = []
  while (a = args.shift)
    case a
    when '-b' then opt[:size] = args.shift.to_i
    when '-s' then opt[:checksum] = true
    when '-t' then opt[:timeout] = args.shift.to_i
    when '-r' then opt[:retry] = args.shift.to_i
    when '-q' then opt[:quiet] = true
    when '-h', '--help' then xy_usage; return 0
    else pos << a
    end
  end
  mode = pos.shift
  unless %w[xmodem ymodem].include?(proto) && %w[send recv].include?(mode)
    xy_usage
    return proto.nil? ? 0 : 1
  end
  if opt[:size] && !HEADS[opt[:size]]
    raise XYModemError, "-b #{opt[:size]}: 128, 256 or 1024"
  end
  opt[:ymodem] = (proto == 'ymodem')
  port = pos.shift
  raise XYModemError, 'no PORT' unless port
  case [proto, mode]
  when %w[xmodem send], %w[ymodem send]
    raise XYModemError, 'no FILE' if pos.empty?
    raise XYModemError, 'xmodem sends one FILE' if proto == 'xmodem' && pos.size > 1
    pos.each { |f| raise XYModemError, "no such file: #{f}" unless File.exist?(f) }
  when %w[xmodem recv]
    raise XYModemError, 'give one FILE' unless pos.size == 1
  end
  link = XYLink.new(port)
  begin
    case [proto, mode]
    when %w[xmodem send] then XYSender.new(link, opt).xmodem(pos[0])
    when %w[ymodem send] then XYSender.new(link, opt).ymodem(pos)
    when %w[xmodem recv] then XYReceiver.new(link, opt).xmodem(pos[0])
    when %w[ymodem recv]
      n = XYReceiver.new(link, opt).ymodem(pos[0] || '.')
      puts "#{n} files" unless opt[:quiet]
    end
  ensure
    link.close
  end
  0
end

if Core.args[0] != 'xymodem-library'        # a test loads this file to call the functions
  begin
    status = xy_main(Core.args.dup)
  rescue XYModemError => e
    print "\n" if $xy_open_line                # end the progress line
    puts "error: #{e.message}"
    status = 1
  end
  exit(status) if status != 0
end
