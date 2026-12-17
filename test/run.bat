@echo off
rem embkit self test (Windows): runs ..\smon.exe -m run.rb, the result is also in result.txt
rem   run.bat                  without serial ports
rem   run.bat COM3             COM3 with TX-RX loop back
rem   run.bat COM3 COM4        two connected ports
cd /d "%~dp0"
..\smon.exe -m run.rb %*
