# OpenXLSX class

t_group('xlsx')

xlsx_file = t_work('テスト.xlsx')       # a file name with Japanese characters
test('create', true) do
  xls = OpenXLSX.new
  xls.create(xlsx_file) do
    xls.sheet('Sheet1') do
      xls.setSheetName('test sheet')
      xls.set_value('A1', 'text')
      xls.set_value('A2', 10)
      xls.set_value('A3', 0.5)
      xls.set_value('A4', 'あいう')
    end
  end
  Core.exists(xlsx_file)
end
test('open / read', ['text', 10, 0.5, 'あいう']) do
  list = nil
  OpenXLSX.openBook(xlsx_file) { |xls| list = xls.readArray('test sheet', 'A', 1, 4) }
  list
end
test('sheet_names', ['test sheet']) do
  names = nil
  OpenXLSX.openBook(xlsx_file) { |xls| names = xls.sheet_names }
  names
end
test('write / save / read', [1, 2.5, 'abc']) do
  OpenXLSX.openBook(xlsx_file) do |xls|
    xls.writeArray('test sheet', 'B', 1, [1, 2.5, 'abc'])
    xls.save
  end
  list = nil
  OpenXLSX.openBook(xlsx_file) { |xls| list = xls.readArray('test sheet', 'B', 1, 3) }
  list
end
test_raise('open (no file): RuntimeError', RuntimeError) { OpenXLSX.openBook(t_work('no-such-file.xlsx')) { |xls| } }
