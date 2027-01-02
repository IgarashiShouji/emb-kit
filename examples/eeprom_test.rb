# I2C EEPROM: write test with the Test library; the data of the range is written back at the end
#
#   ekit run ekit:test.rb,ekit:devices/eeprom_24xx.rb,eeprom_test.rb CHIP BUS[,ADDR] ADDRESS LENGTH [RESULT.csv]
#
# CHIP: AT24CM01. BUS: the I2C bus (1: /dev/i2c-1), ADDR: the I2C address (default 0x50).
# ADDRESS, LENGTH: the bytes to test, decimal or 0x hex. Each page of the range is written twice: the
# test uses write cycles. If the power fails during the test, the old data of the range is lost.

chip, bus, address, length, csv = Core.args
if nil == length
  print "usage: ekit run ekit:test.rb,ekit:devices/eeprom_24xx.rb,eeprom_test.rb CHIP BUS[,ADDR] ADDRESS LENGTH [RESULT.csv]\n"
  exit(1)
end
unless [address, length].all? { |s| s =~ /\A(0[xX][0-9A-Fa-f]+|[0-9]+)\z/ }
  print "ADDRESS and LENGTH are numbers, decimal or 0x hex\n"
  exit(1)
end
bus, addr = bus.split(',')
address = address.to_i(0)
length  = length.to_i(0)

Test.run("EEPROM #{chip}, #{length} bytes from #{sprintf('%05X', address)}", csv: csv) do
  Eeprom24xx.open(bus, chip, addr ? addr.to_i(0) : Eeprom24xx::ADDRESS) do |eep|
    if Test.expect('the chip answers', eep.ack?, true)
      saved = eep.read(address, length)
      Test.expect('two reads are the same', eep.read(address, length) == saved, true)
      # each byte differs from the data, and the pattern from page to page
      pattern = (0...length).map do |i|
        a = address + i
        b = (a ^ (a >> 8) ^ (a >> 16) ^ 0x5A) & 0xFF
        b ^= 0xFF if b == saved[i * 2, 2].to_i(16)
        sprintf('%02X', b)
      end.join
      begin
        Test.record('pages written', eep.write(address, pattern), 'page')
        Test.record('longest write of a page', eep.write_ms.round(1), 'ms')
        Test.expect('the pattern is there', eep.read(address, length) == pattern, true)
      ensure                              # the old data, after an error too
        back = false
        begin
          eep.write(address, saved)
          back = eep.read(address, length) == saved
        rescue => e
          print e.message, "\n"
        end
        print "the old data: #{saved}\n" unless Test.expect('the old data is back', back, true)
      end
    end
  end
end
