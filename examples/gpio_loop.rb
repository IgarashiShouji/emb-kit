# GPIO loop check: drive one pin and watch another pin that is wired to it
#
#   ekit run gpio_loop.rb OUT IN [COUNT]
#
# OUT, IN: the GPIO numbers (BCM), e.g. 23 24 with a jumper from GPIO23 to GPIO24.
# It toggles OUT COUNT times (default 10), and for each change reads IN and waits for its edge,
# then prints the level and the time from the change to the edge.
# Only use pins that are free: OUT is driven.

out_pin = Core.args[0]
in_pin  = Core.args[1]
count   = (Core.args[2] || '10').to_i
if nil == in_pin
  print "usage: ekit run gpio_loop.rb OUT IN [COUNT]\n"
else
  out_pin = out_pin.to_i
  in_pin  = in_pin.to_i
  ng = 0
  Gpio.open do |gpio|
    gpio.input(in_pin, 'off')
    gpio.out(out_pin, 0)
    gpio.wait(in_pin, 'both', 10)             # start watching the edges of IN
    count.times do |idx|
      level = (idx + 1) % 2
      t0 = Time.now.to_f
      gpio.out(out_pin, level)
      edge = gpio.wait(in_pin, 'both', 100)   # keep the same edge: a new edge type restarts the watch
      t1 = Time.now.to_f
      read = gpio.read(in_pin)
      ok = (read == level) && (nil != edge) && (edge[0] == (1 == level ? 'rising' : 'falling'))
      ng += 1 unless ok
      printf("%2d: GPIO%d=%d -> GPIO%d=%d, %s %s\n", idx + 1, out_pin, level, in_pin, read,
             (nil == edge ? 'no edge' : sprintf('%s edge in %.3f ms', edge[0], (t1 - t0) * 1000)),
             (ok ? 'OK' : 'NG'))
    end
    gpio.out(out_pin, 0)
    gpio.release(out_pin)
    gpio.release(in_pin)
  end
  print(0 == ng ? "all OK\n" : "NG #{ng}: check the wiring\n")
end
