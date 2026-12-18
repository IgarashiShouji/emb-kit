# I2C register tool: dump, read and write the registers of an I2C device
#
#   ekit run i2c_regs.rb BUS,ADDRESS                   dump the registers 00-FF
#   ekit run i2c_regs.rb BUS,ADDRESS r REG [N]         read N bytes (default 1) from REG
#   ekit run i2c_regs.rb BUS,ADDRESS w REG HEX         write HEX to REG, then read it back
#   ekit run i2c_regs.rb BUS,ADDRESS -i                type the commands in:
#                                                        r REG [N] / w REG HEX / d [REG [N]] / q
#
# BUS,ADDRESS: e.g. 1,0x08 (/dev/i2c-1, address 0x08). REG and HEX are hex, e.g. "w F4 0102".
# The register address is REG_SIZE bytes (1; set 2 for EEPROMs with a 2 byte address).
# Use the write command only for registers that may be written (no non volatile memory by mistake).

REG_SIZE = 1

def reg_hex(reg)
  sprintf("%0*X", REG_SIZE * 2, reg)
end

def bytes(bin)
  bin.dump.scan(/../).join(' ')
end

def read_regs(dev, reg, n)
  dev.transfer(reg_hex(reg), n)
end

def dump(dev, reg = 0, n = 256)
  print '      ', (0...16).map { |i| sprintf('%02X', i) }.join(' '), "\n"
  pos = reg
  while pos < reg + n
    cnt = [16, reg + n - pos].min
    printf("%s: %s\n", reg_hex(pos), bytes(read_regs(dev, pos, cnt)))
    pos += cnt
  end
end

def command(dev, words)
  cmd = words.shift
  case cmd
  when 'r'
    reg = words[0].to_i(16)
    n   = (words[1] || '1').to_i
    printf("%s: %s\n", reg_hex(reg), bytes(read_regs(dev, reg, n)))
  when 'w'
    reg  = words[0].to_i(16)
    data = words[1..-1].join
    dev.write(reg_hex(reg) + data)
    printf("%s: %s (read back)\n", reg_hex(reg), bytes(read_regs(dev, reg, data.size / 2)))
  when 'd'
    dump(dev, (words[0] || '0').to_i(16), (words[1] || '256').to_i)
  else
    print "commands: r REG [N] / w REG HEX / d [REG [N]] / q\n"
  end
end

args = Core.args
if args.empty?
  print "usage: ekit run i2c_regs.rb BUS,ADDRESS [r REG [N] | w REG HEX | -i]\n"
else
  begin
    I2c.open(args.shift) do |dev|
      if args.empty?
        dump(dev)
      elsif '-i' == args[0]
        print "> "
        while (line = Core.gets)
          words = line.split
          break if 'q' == words[0]
          begin
            command(dev, words) unless words.empty?
          rescue => e
            print e.message, "\n"
          end
          print "> "
        end
      else
        command(dev, args)
      end
    end
  rescue => e
    print e.message, "\n"
  end
end
