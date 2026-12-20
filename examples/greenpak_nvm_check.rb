# GreenPAK check with the sample designs SLG46826V_nvm and SLG46582V_nvm: SPI data inverted
#
#   ekit run greenpak_nvm_check.rb [DEVICE [RESET_PIN [OUT_PIN [COUNT]]]]
#
# The design is one DFF: D <- MOSI, CLK <- SCLK, nQ -> MISO, nRESET (active low) <- RESET_PIN,
# nQ -> OUT_PIN. SLG46826V_nvm: D Pin.2, CLK Pin.3, nRESET Pin.4, nQ Pin.6 and Pin.5;
# SLG46582V_nvm: D Pin.1, CLK Pin.2, nRESET Pin.3, nQ Pin.4 and Pin.5.
# DEVICE: SPI device (default 0.0), RESET_PIN: GPIO driven (default 24), OUT_PIN: GPIO read (default 23),
# COUNT: transfers for each speed and mode (default 20).
#
# The DFF takes MOSI at the rising edge of SCLK, and the master reads MISO at the same edge:
# MISO is the inverted MOSI one bit late. While RESET_PIN is 0, nQ stays 1 (MISO: FF).
# OUT_PIN is an output of the GreenPAK: it is only read. It is compared in the SPI modes 0 and 3;
# in the modes 1 and 2 MOSI changes at the rising edge of SCLK, so only MISO is compared there.

dev       = Core.args[0] || '0.0'
reset_pin = (Core.args[1] || '24').to_i
out_pin   = (Core.args[2] || '23').to_i
count     = (Core.args[3] || '20').to_i

# the MISO data expected: inverted, one bit late (prev: the last bit sent before)
def expect(tx, prev)
  bits = tx.scan(/../).map { |s| s.to_i(16) }.map { |b| (0..7).map { |k| (b >> (7 - k)) & 1 } }.flatten
  out  = ([prev] + bits[0...-1]).map { |b| 1 - b }
  out.each_slice(8).map { |s| sprintf('%02X', s.inject(0) { |v, b| (v << 1) | b }) }.join
end

def last_bit(tx)
  tx[-2, 2].to_i(16) & 1
end

ng = 0
Gpio.open do |gpio|
  gpio.input(out_pin, 'off')

  # reset: nQ stays 1
  gpio.out(reset_pin, 0)
  Spi.open(dev, '1M', 0) do |spi|
    rx  = spi.transfer('00FF55AA').dump
    out = gpio.read(out_pin)
    ok  = ('FFFFFFFF' == rx) && (1 == out)
    ng += 1 unless ok
    printf("reset   : tx 00FF55AA rx %s GPIO%d=%d %s\n", rx, out_pin, out, ok ? 'OK' : 'NG')
  end

  # run: MISO = inverted MOSI, one bit late; OUT_PIN = nQ
  gpio.out(reset_pin, 1)
  ['100k', '1M', '10M'].each do |speed|
    (0..3).each do |mode|
      bad = 0
      check_out = (0 == mode || 3 == mode)
      Spi.open(dev, speed, mode) do |spi|
        spi.transfer('00')
        prev = 0
        count.times do
          tx  = (0...16).map { sprintf('%02X', rand(256)) }.join
          rx  = spi.transfer(tx).dump
          out = gpio.read(out_pin)
          # OUT_PIN: nQ of the last bit in the modes 0 and 3 (MOSI is stable at the rising edge);
          # in the modes 1 and 2 MOSI changes at the rising edge, so only MISO is compared
          ok  = (rx == expect(tx, prev)) && (!check_out || out == 1 - last_bit(tx))
          printf("  tx  %s\n  rx  %s\n  exp %s GPIO%d=%d\n", tx, rx, expect(tx, prev), out_pin, out) if !ok && 0 == bad
          bad += 1 unless ok
          prev = last_bit(tx)
        end
      end
      printf("%-4s mode%d: %s (%d x 16 bytes)\n", speed, mode, 0 == bad ? 'OK' : "NG #{bad}", count)
      ng += bad
    end
  end
  gpio.out(reset_pin, 0)
  gpio.release(reset_pin)
  gpio.release(out_pin)
end
print(0 == ng ? "all OK\n" : "NG #{ng}: check the design and the wiring\n")
exit(1) if 0 < ng
