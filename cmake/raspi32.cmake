# Raspberry Pi (armv7, 32 bit Linux: Pi 2/3/3+/4 on a 32-bit OS) cross build with crossdev
set(CMAKE_SYSTEM_NAME      Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)

set(CMAKE_C_COMPILER   armv7a-unknown-linux-gnueabihf-gcc)
set(CMAKE_CXX_COMPILER armv7a-unknown-linux-gnueabihf-g++)

set(CMAKE_FIND_ROOT_PATH  /usr/armv7a-unknown-linux-gnueabihf)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
