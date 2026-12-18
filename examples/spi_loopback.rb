# SPI loop back check: connect MOSI and MISO, then send random data and compare what comes back
#
#   ekit run spi_loopback.rb DEVICE [SIZE [COUNT]]
#
# DEVICE: e.g. 0.0 (/dev/spidev0.0). SIZE: bytes per transfer (default 64), COUNT: transfers
# for each speed and mode (default 10). It tries 100k, 1M and 10M Hz in the modes 0-3.

dev   = Core.args[0]
size  = (Core.args[1] || '64').to_i
count = (Core.args[2] || '10').to_i
if nil == dev
  print "usage: ekit run spi_loopback.rb DEVICE [SIZE [COUNT]]\n"
else
  ng_total = 0
  ['100k', '1M', '10M'].each do |speed|
    (0..3).each do |mode|
      ng = 0
      Spi.open(dev, speed, mode) do |spi|
        count.times do
          tx = (0...size).map { sprintf('%02X', rand(256)) }.join
          rx = spi.transfer(tx).dump
          ng += 1 if rx != tx
        end
      end
      printf("%-4s mode%d: %s (%d x %d bytes)\n", speed, mode, (0 == ng ? 'OK' : "NG #{ng}"), count, size)
      ng_total += ng
    end
  end
  print(0 == ng_total ? "all OK\n" : "NG: check the wiring of MOSI and MISO\n")
end
