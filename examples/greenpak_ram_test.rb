# GreenPAK SLG46826: check the chip over I2C with the Test library; only the registers are changed
#
#   ekit run ekit:test.rb,ekit:devices/greenpak_slg46826.rb,greenpak_ram_test.rb BUS[,CODE] FILE [RESULT.csv]
#
# BUS: the I2C bus (1: /dev/i2c-1), CODE: the control code (default 1, addresses 0x08-0x0B).
# FILE: a circuit, the "NVM data" export of Go Configure (e.g. SLG46826V_nvm.txt).
# Needs I2C and power only. The circuit of FILE runs until the reset at the end: its outputs must fit
# the wiring of the other pins. The NVM is read before and after: it must be the same.

GP = GreenpakSlg46826

def text(addresses)
  addresses.empty? ? 'none' : addresses.map { |a| sprintf('%02X', a) }.join(' ')
end

def refused?(gp, reg)
  gp.write_reg(reg, 0)
  false
rescue ArgumentError
  true
end

bus, file, csv = Core.args
if nil == file
  print "usage: ekit run ekit:test.rb,ekit:devices/greenpak_slg46826.rb,greenpak_ram_test.rb BUS[,CODE] FILE [RESULT.csv]\n"
  exit(1)
end
bus, code = bus.split(',')

Test.run('GreenPAK SLG46826, registers', csv: csv) do
  design = GP.load(file)
  GP.open(bus, code ? code.to_i(0) : GP::CODE) do |gp|
    Test.expect('the four addresses answer', gp.ack?, true)
    nvm = gp.nvm
    Test.expect('NVM: the same 20 times', (0...20).all? { nvm == gp.nvm }, true)

    gp.reset
    Test.expect('reset: registers = NVM, differences', text(GP.differences(gp.registers, nvm)), 'none')

    changed = GP.differences(nvm, design).size
    Test.record('bytes that FILE changes', changed, 'byte')
    Test.expect('FILE is another circuit than the NVM', changed, 1..256)
    begin
      t = Test.now_ms
      diff = gp.ram(design)
      Test.record('write and read back', (Test.now_ms - t).round(1), 'ms')
      Test.expect('registers = FILE, differences', text(diff), 'none')
      Test.expect('registers outside the circuit are refused', [0x74, 0xC8, 0xCA, 0xE3].all? { |r| refused?(gp, r) }, true)
    ensure
      gp.reset                            # the circuit of the NVM again, after an error too
    end
    Test.expect('after the reset: registers = NVM, differences', text(GP.differences(gp.registers, nvm)), 'none')
    Test.expect('the NVM is as before', gp.nvm == nvm, true)
  end
end
