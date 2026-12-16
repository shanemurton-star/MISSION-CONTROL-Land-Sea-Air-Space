#!/usr/bin/env python3
"""Capture panel logs without DTR/RTS IOCTLs or serial writes.

macOS restores 9600/cooked settings on reopening this adapter, so explicitly
set speed/raw decoding without pyserial's modem-line handling. This does not
send a reset command; platform/driver behavior still needs runtime checking.
"""
import argparse
import os
from pathlib import Path
import select
import termios
import time
import tty

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('output',type=Path)
p.add_argument('--seconds',type=int,default=180)
p.add_argument('--port',choices=['/dev/cu.usbmodem5B910080691','/dev/cu.usbmodem1123201'],default='/dev/cu.usbmodem5B910080691')
a=p.parse_args()
if not 1<=a.seconds<=600:p.error('seconds must be 1..600')
fd=os.open(a.port,os.O_RDONLY|os.O_NONBLOCK|os.O_NOCTTY)
try:
 attributes=termios.tcgetattr(fd)
 tty.cfmakeraw(attributes)
 attributes[2]|=termios.CREAD|termios.CLOCAL
 attributes[2]&=~termios.HUPCL
 attributes[4]=attributes[5]=termios.B115200
 termios.tcsetattr(fd,termios.TCSANOW,attributes)
 print('Passive capture started; 115200/raw; no DTR/RTS changes or serial writes.',flush=True)
 deadline=time.monotonic()+a.seconds
 pending=b''
 with a.output.open('wb') as out:
  while time.monotonic()<deadline:
   if not select.select([fd],[],[],.25)[0]:continue
   try:chunk=os.read(fd,4096)
   except BlockingIOError:continue
   if not chunk:continue
   out.write(chunk);out.flush();pending+=chunk
   while b'\n' in pending:
    line,pending=pending.split(b'\n',1)
    s=line.decode('utf-8','replace').rstrip()
    if any(k in s for k in ['spotting:','PSK Reporter','radio_spots:','rst:','panic','assert failed','stability: uptime','allocation_failures','disconnect']):
     print(s,flush=True)
finally:os.close(fd)
print('Passive capture complete.',flush=True)
