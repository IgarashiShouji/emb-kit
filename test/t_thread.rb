# WorkerThread class

t_group('thread')

test('start / join', 3) do
  count = 0
  th = WorkerThread.new
  th.start(3) { count += 1 }
  th.join
  count
end
test('fifo_push (Integer): false, no crash', false) { WorkerThread.new.fifo_push(1) }
test('fifo between threads', ['a', 'b', 'c']) do
  th = WorkerThread.new
  th.start(1) do
    ['a', 'b', 'c'].each { |v| th.fifo_push(v) }
  end
  th.join
  list = []
  bin = BinEdit.new
  while 0 < th.fifo_len && list.size < 10
    list.push(th.fifo_pop(bin))
  end
  list
end
test('fifo with BinEdit', ['data', '0102']) do
  th = WorkerThread.new
  th.fifo_push('data', BinEdit.new('0102'))
  bin = BinEdit.new
  [th.fifo_pop(bin), bin.dump]
end
test('ms_sleep', ->(ms) { 40 <= ms && ms < 1000 }) do
  Core.tick
  WorkerThread.ms_sleep(50)
  Core.tick
end
