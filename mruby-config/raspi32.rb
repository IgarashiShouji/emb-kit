# host build (mrbc etc.) uses the same settings as the Linux build
load File.expand_path('host.rb', __dir__)

# Raspberry Pi (armv7, 32 bit Linux): same gems and defines as the Linux host build
MRuby::CrossBuild.new("cross-armv7") do |conf|
  conf.toolchain :gcc

  conf.host_target = "armv7a-unknown-linux-gnueabihf"
  conf.cc.command       = "#{conf.host_target}-gcc"
  conf.cxx.command      = "#{conf.host_target}-g++"
  conf.linker.command   = "#{conf.host_target}-gcc"
  conf.archiver.command = "#{conf.host_target}-ar"   # -gcc-ar picks up busybox ar in the sysroot
  conf.ports :posix                  # HAL ports of mruby-io, -socket, -dir, ... (mruby 4.1)

  conf.cc.defines << %w(MRB_UTF8_STRING MRB_INT64 MRB_NO_BOXING)
  # source paths relative to the repository (the same binary wherever it is built; see Makefile PREFIX_MAP)
  conf.cc.flags  << "-ffile-prefix-map=#{File.dirname(MRUBY_ROOT)}=."
  conf.cxx.flags << "-ffile-prefix-map=#{File.dirname(MRUBY_ROOT)}=."
  conf.gembox 'default'
  conf.gem :core => 'mruby-exit'     # Kernel#exit (not in the default gem box)
end
