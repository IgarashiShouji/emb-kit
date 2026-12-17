#! /bin/bash

SYSTEM=`bash --norc ./check-system.sh $1`
if [ ! -d OpenXLSX ]; then
  git clone https://github.com/troldal/OpenXLSX.git
  cd OpenXLSX
  #git checkout 1f58d038aac9319026c0fd5b4efe4af2cd4b45ba -b test
  #git checkout 680267d4c5d105bf5f8e3124c1b8220b0dba06a9 -b test
  git checkout f85f7f1bd632094b5d78d4d1f575955fc3801886 -b test

  #git checkout b80da42d1454f361c29117095ebe1989437db390 -b test
  cd ..
fi
# Windows (MXE) is built in its own directory so that it does not overwrite the Linux build
BUILD_DIR=build
[ "MXE" = "$SYSTEM" ] && BUILD_DIR=build-mxe
[ "AARCH64" = "$SYSTEM" ] && BUILD_DIR=build-aarch64
[ ! -d OpenXLSX/$BUILD_DIR ] && mkdir -p OpenXLSX/$BUILD_DIR
cd OpenXLSX/$BUILD_DIR/
case $SYSTEM in
  "MXE")
    echo "MXE Build System"
    cmake -DCMAKE_TOOLCHAIN_FILE=../../mingw.cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="-include cstdint" ..
    make -j$(($(grep processor /proc/cpuinfo | wc -l) + 1))
    ;;
  "AARCH64")
    echo "aarch64 Cross Build System"
    cmake -DCMAKE_TOOLCHAIN_FILE=../../aarch64.cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="-include cstdint" ..
    make -j$(($(grep processor /proc/cpuinfo | wc -l) + 1))
    ;;
  "MINGW")
    echo "MINGW System"
    cmake .. -G 'MSYS Makefiles'
    make -j$(($(grep processor /proc/cpuinfo | wc -l) + 1))
    ;;
  *)
    echo 'Linux System'
    # cmake --target OpenXLSX --config Reselese ..
    cmake -DCMAKE_CXX_FLAGS="-include cstdint" ..
    make -j$(($(grep processor /proc/cpuinfo | wc -l) + 1))
    ;;
esac
