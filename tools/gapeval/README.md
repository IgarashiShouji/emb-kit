# gapeval: how well ekit cuts the frames (#7)

Programs of the GAP timer measurements of issue #7 (the results are in the issue and in the
README of ekit, "Frame gaps and real time"). They are not built by `make`.

| File | What it does |
| --- | --- |
| `gapsend.c` | sends packets (4 bytes, or 4 .. 256: `wire LEN [LEN2]`, LEN2 for the odd packets, mixed lengths) with exact gaps (a busy wait on the monotonic clock); `pty:FILE` makes a pty itself (its name in FILE); `wire`: a real UART, the gaps on the line (10 bits a byte); Windows too (com0com) |
| `gaprecv.rb` | `ekit run gaprecv.rb PORT BAUD GAP_MS PACKETS OUT.csv`: the frames that ekit cuts with `GAP=`, with their times; `GAPOPT=cpu=3`: more port settings |
| `gapana.py` | `gapana.py inter\|intra GAP_MS SEND.csv RECV.csv [--latency] [--len=N]`: separated / merged packets, splits inside a packet, the delay of the GAP event |
| `mbjudge.py` | frames at 38400 judged by MODBUS RTU (t1.5 = 0.75 ms, t3.5 = 1.75 ms); 8 bytes, or `LEN=64,8` for mixed lengths |
| `summ.py` | one line a GAP of the outputs of `sweep*.sh` |
| `chunk.c` | `chunk PORT N [BAUD]`: writes N bytes to a looped back UART and shows when `read()` gets them |
| `run-pty.sh`, `sweep.sh` | GAP 30 10 5 3 2 1 ms on a pty; `load`: a busy loop on every CPU |
| `run-uart.sh`, `sweep-uart.sh` | the same on a UART with TX and RX connected |
| `modbus.sh`, `modbus2.sh` | 8 byte frames at 38400 with `GAP=1` and `GAP=2` (`modbus2.sh`: `GAPS="1.2 1.5"`; `mbjudge.py` takes `GAPS` too) |
| `lowlat.c` | `lowlat PORT on\|off`: `ASYNC_LOW_LATENCY` of a port (FTDI: latency timer 1 ms), as ekit does since 1.00.16 (left on at close since 1.00.18) |

Build on the PC, e.g. for the Raspberry Pi:

~~~sh
aarch64-unknown-linux-gnu-gcc -O2 -static -o gapsend tools/gapeval/gapsend.c
aarch64-unknown-linux-gnu-gcc -O2 -static -o chunk   tools/gapeval/chunk.c
~~~

On the Raspberry Pi (a directory with `gapsend`, `chunk`, the scripts and an `ekit`):

~~~sh
./sweep.sh ./ekit pi > res-pi.txt                                   # pty, no load
./sweep.sh ./ekit piload load > res-piload.txt                      # pty, a busy loop on every CPU
./sweep-uart.sh ./ekit /dev/ttyAMA0 38400 uart > res-uart.txt       # ttyAMA0, TX - RX
GAPOPT=cpu=3 ./modbus.sh ./ekit /dev/ttyAMA0 mb load > res-mb.txt   # MODBUS like, receiver on CPU 3
python3 summ.py res-pi.txt res-piload.txt
python3 mbjudge.py mb
./chunk /dev/ttyAMA0 64 38400                                       # when the UART gives the bytes
~~~

Notes:

- With `load` the sender runs late too (it has no real time priority): the results under load are
  the worst of the sender and of ekit.
- Do not give the sender SCHED_FIFO: its busy wait keeps the kernel worker that gives the pty data
  from running (the data came once a second).
- On a UART the "split too early" of `gapana.py` is mostly the UART itself: it gives a frame only
  32 bit times after its end, so the gap that a program sees is the gap and the next frame.
