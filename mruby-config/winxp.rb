# Windows XP (32 bit): the same gems as Windows x86_64 (mruby-config/windows.rb), built with
#   MRB_INT64, MRB_NO_BOXING: 64-bit integers as on the other targets (the scripts in the binary
#                             are compiled by the mrbc of the host and the values are the same)
#   _WIN32_WINNT=0x0501       the API of XP (Source/xp-compat.c has what libgit2 and mruby need more)
#   WC_ERR_INVALID_CHARS=0    not in XP (mruby-dir): UTF-16 to UTF-8 without the check
# host build (mrbc etc.) uses the same settings as the Linux build
load File.expand_path('host.rb', __dir__)

MRuby::CrossBuild.new("cross-winxp") do |conf|
  conf.toolchain :gcc

  conf.host_target = "i686-w64-mingw32.static"
  conf.exts.executable = ".exe"
  conf.ports :win                    # HAL ports of mruby-io, -socket, -dir, ... (mruby 4.1)

  conf.cc.command = "#{conf.host_target}-gcc"
  conf.cc.flags = [ '-static', '-Os', '-pipe', "-ffile-prefix-map=#{File.dirname(MRUBY_ROOT)}=." ]
  conf.cxx.flags << "-ffile-prefix-map=#{File.dirname(MRUBY_ROOT)}=."
  conf.cc.defines  << %w(MRB_UTF8_STRING MRB_INT64 MRB_NO_BOXING _WIN32_WINNT=0x0501 WINVER=0x0501 WC_ERR_INVALID_CHARS=0)
  conf.cxx.defines << %w(MRB_UTF8_STRING MRB_INT64 MRB_NO_BOXING)

  conf.archiver.command = "#{conf.host_target}-gcc-ar"

  conf.linker.command   = conf.cc.command
  conf.linker.flags     += [ '-static', '-Os', '-pipe' ]
  conf.linker.libraries += [ 'setupapi', 'ksguid', 'ole32', 'winmm', 'dsound', 'ws2_32', 'iphlpapi' ]

  # same gems as Linux / Raspberry Pi / Windows (no mruby test: no 32-bit wine here)
  conf.gembox 'default'
  conf.gem :core => 'mruby-exit'     # Kernel#exit (not in the default gem box)
end
