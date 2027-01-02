# Test library (#13): compare, record and wait, count PASS / FAIL, write the results as CSV
#
#   ekit run ekit:test.rb,ekit:devices/greenpak_slg46826.rb,my_test.rb [ARG...]
#
#   Test.run('title', csv: 'result.csv') do
#     Test.expect('name', actual, expected)       PASS or FAIL
#     Test.record('name', value, 'unit')          a measured value, neither PASS nor FAIL
#     Test.wait_until(10) { dev.ack? }            wait for a condition, 10 ms at most
#   end
#
# Test.expect: EXPECTED is a value (==), a Range (5 is in 0..9), a Regexp (for a String) or a Proc
#   (true if it fits). Returns true or false; the test goes on after a FAIL.
# Test.wait_until(MS, INTERVAL_MS = 0): the block is called until it is true. Returns the ms it took,
#   nil if the time is over: Test.expect('ready', Test.wait_until(10) { ... }, 0..10).
# Test.run: prints the counts at the end and writes the CSV file (UTF-8). It ends ekit: status 0 if
#   there is at least one PASS and no FAIL, else 1. An exception in the block is a FAIL and ends the block.
#   Nothing is written without csv: (or with csv: nil).

module Test
  COLUMNS = %w(time result name value expected unit)

  @rows = []

  def self.rows
    @rows
  end

  def self.count(result)
    @rows.count { |r| result == r[1] }
  end

  def self.timestamp
    t = Time.now
    sprintf('%04d-%02d-%02d %02d:%02d:%02d.%03d', t.year, t.month, t.day, t.hour, t.min, t.sec, t.usec / 1000)
  end

  def self.match?(actual, expected)
    return true if actual == expected
    case expected
    when Range  then actual.is_a?(Numeric) && expected.include?(actual)
    when Regexp then actual.is_a?(String) && (expected =~ actual) ? true : false
    when Proc   then expected.call(actual) ? true : false
    else             false
    end
  end

  # a String as it is, another value as Ruby shows it
  def self.text(value)
    case value
    when String then value
    when Proc   then 'condition'
    else             value.inspect
    end
  end

  def self.add(result, name, value, expected, unit)
    @rows.push([timestamp, result, name.to_s, value, expected, unit])
  end

  def self.expect(name, actual, expected)
    ok = match?(actual, expected)
    add(ok ? 'PASS' : 'FAIL', name, text(actual), text(expected), '')
    if ok
      print "[PASS] #{name}\n"
    else
      print "[FAIL] #{name}: #{text(actual)} (expected: #{text(expected)})\n"
    end
    ok
  end

  def self.record(name, value, unit = '')
    add('DATA', name, text(value), '', unit.to_s)
    print "[DATA] #{name}: #{text(value)}#{'' == unit.to_s ? '' : ' ' + unit.to_s}\n"
    value
  end

  def self.now_ms
    Time.now.to_f * 1000.0
  end

  def self.wait_ms(ms)
    t = now_ms + ms
    while now_ms < t; end
  end

  def self.wait_until(ms, interval_ms = 0)
    start = now_ms
    loop do
      last = ms <= now_ms - start         # the block gets one more call when the time is over
      return now_ms - start if yield
      return nil if last
      wait_ms(interval_ms) if 0 < interval_ms
    end
  end

  def self.csv_field(value)
    s = value.to_s
    s =~ /[",\r\n]/ ? '"' + s.gsub('"', '""') + '"' : s
  end

  def self.save_csv(file)
    File.open(file, 'w') do |f|
      ([COLUMNS] + @rows).each { |r| f.write(r.map { |v| csv_field(v) }.join(',') + "\n") }
    end
  end

  def self.run(title = '', csv: nil)
    print "#{title}\n" if '' != title
    begin
      yield
    rescue => e
      add('FAIL', 'exception', "#{e.class}: #{e.message}", '', '')
      print "[FAIL] exception: #{e.class}: #{e.message}\n"
    end
    printf("%d PASS, %d FAIL\n", count('PASS'), count('FAIL'))
    ok = 0 < count('PASS') && 0 == count('FAIL')
    if csv
      begin
        save_csv(csv)
        print "saved: #{csv}\n"
      rescue => e
        print "#{csv}: not saved: #{e.message}\n"
        ok = false
      end
    end
    exit(ok ? 0 : 1)
  end
end
