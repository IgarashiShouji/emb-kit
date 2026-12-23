# gaprecv: the frames that the GAP timer of ekit cuts (#7 evaluation)
#   ekit run gaprecv.rb PORT BAUD GAP_MS PACKETS OUT.csv
# OUT.csv: t_us,len,hex  (t_us: Time.now when the script gets the GAP event)
port, baud, gap, packets, out = Core.args
expect = packets.to_i * 4
rows = []
got = 0
extra = ENV['GAPOPT'] ? ",#{ENV['GAPOPT']}" : ''     # e.g. GAPOPT=cpu=3
Smon.open(["#{port},#{baud},none,one,GAP=#{gap},TO1=5000,rts=false#{extra}"]) do |smon|
  bin = BinEdit.new
  loop do
    state = smon.read_wait(bin)
    t = Time.now
    if state == Smon::GAP || state == Smon::CACHE_FULL
      rows << "#{t.to_i * 1000000 + t.usec},#{bin.length},#{bin.dump}#{state == Smon::CACHE_FULL ? ',full' : ''}"
      got += bin.length
      break if got >= expect
    elsif state == Smon::TO1 || state == Smon::CLOSE
      break
    end
  end
end
File.open(out, 'w') { |f| f.write("t_us,len,hex\n" + rows.join("\n") + "\n") }
puts "#{out}: #{rows.size} frames, #{got} / #{expect} bytes"
