# host build (mrbc etc.) uses the same settings as the Linux build
load File.expand_path('host.rb', __dir__)

MRuby::CrossBuild.new("cross-mingw") do |conf|
  conf.toolchain :gcc

  conf.host_target = "x86_64-w64-mingw32.static"
  conf.exts.executable = ".exe"
  conf.ports :win                    # HAL ports of mruby-io, -socket, -dir, ... (mruby 4.1)

  conf.cc.command = "#{conf.host_target}-gcc"
  conf.cc.flags = [ '-static', '-Os', '-pipe', "-ffile-prefix-map=#{File.dirname(MRUBY_ROOT)}=." ]
  conf.cxx.flags << "-ffile-prefix-map=#{File.dirname(MRUBY_ROOT)}=."
  conf.cc.defines << %w(MRB_UTF8_STRING)

  conf.archiver.command = "#{conf.host_target}-gcc-ar"

  conf.linker.command   = conf.cc.command
  conf.linker.flags     += [ '-static', '-Os', '-pipe' ]
  #conf.linker.libraries += [ 'setupapi', 'ksguid', 'ole32', 'winmm', 'dsound', 'ws2_32', 'readline', 'tinfo' ]
  # MXE has no readline: mirb is built without it
  # iphlpapi: GetAdaptersAddresses in mruby-socket (mruby 4.1)
  conf.linker.libraries += [ 'setupapi', 'ksguid', 'ole32', 'winmm', 'dsound', 'ws2_32', 'iphlpapi' ]

  conf.test_runner do |t|
    thisdir = File.absolute_path( File.dirname(__FILE__) )
    t.command = File.join(thisdir, * %w{ helpers wine_runner.rb})
  end

  # same gems as Linux / Raspberry Pi (Regexp comes from mruby-regexp in the default gem box)
  conf.gembox 'default'
  conf.gem :core => 'mruby-exit'     # Kernel#exit (not in the default gem box)

  conf.enable_bintest
  conf.enable_test
end
