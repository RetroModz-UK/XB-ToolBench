![RetroModz](docs/images/logo.png)

# XB-ToolBench

The operating system for original Xbox modchips, with hardware tests built into the chip.

**This is a beta.** Flashing a BIOS always carries some risk. Read [Installing](#installing) before you start.

| | |
|---|---|
| ![XB-ToolBench](docs/images/toolbench.png) | ![XB-Diag](docs/images/xb-diag.png) |
| ![SMBus scan](docs/images/smbus-scan.png) | ![Hard drive test](docs/images/hard-drive.png) |

## What it does

**XB-ToolBench** starts when you turn the Xbox on. From there you can:
- start the BIOS in the 512KB bank, or the one on the motherboard
- flash a BIOS from the hard drive, a disc or your home network
- lock, unlock and format hard drives
- back up, restore and edit the EEPROM
- set the fan speed, front light and video options

**XB-Diag** is built in. Open it from the Boot tab. It needs no hard drive and no other BIOS, so it works on consoles that are being repaired:
- system info
- memory tests for 64MB, 128MB and 256MB consoles, naming the chip that failed
- SMBus scan
- CPU, hard drive, fan, video and controller tests

## What it works on

| | |
|---|---|
| Tested | Jafar (Aladdin XT type, 1MB) on a 1.4/1.5 console with 128MB |
| Not tested yet | 1.6 consoles, 256MB consoles, other XBlast compatible chips |

## Download

One file: `XB-ToolBench-BIOS-…bin` from the latest release. It is a full 256KB image with XB-Diag already inside. There is nothing else to install or set up.

## Installing

You need a chip that already runs XBlast OS or an earlier XB-ToolBench. Have a way to recover the chip, such as a programmer, before you change the OS bank.

1. Copy the file to `C:\BIOS` on the Xbox.
2. Flash it to **Bank2 (OS)**. **Do not turn the Xbox off while it is writing.** It restarts by itself when it has finished.
3. If it reports a failure, leave the Xbox on and flash it again. It is running from memory, so it can still fix itself.

The 512KB bank is yours. It takes a 256KB or 512KB BIOS.

## Building it

See [HOW-TO-BUILD.txt](HOW-TO-BUILD.txt). In short, on Linux:

```
sudo apt install build-essential gcc-multilib
make clean && make
```

The result is `image/crcwell.bin`, exactly 262,144 bytes.

## Credits

| | |
|---|---|
| [XBlast OS](https://github.com/edlf/xblast) | psyko_chewbacca / bennydiamond, updates by edlf |
| XbDiag | Darkone83. The XB-Diag layout, device list and test ideas come from it |
| RAM tester | Prehistoricman |
| Cromwell | Xbox Linux Project |
| Gentoox Loader | The Gentoox team |
| Font | Chakra Petch (OFL) |

## Licence

GNU GPL version 2, see [LICENSE.md](LICENSE.md). If you pass on this BIOS, or sell chips with it on, you must offer the source code too. XbDiag is MIT licensed, see [LICENSE-XbDiag.txt](LICENSE-XbDiag.txt). There is no warranty.

Not connected with Microsoft.
