Prebuilt from this exact tree (make OPT="-O2 -g", arm-none-eabi-gcc 13.2.1).
Includes the Ethernet/TCP link and the ADC3 power monitor (protocol v2).
Flash both: CM7 -> 0x08000000, CM4 -> 0x08100000 (addresses are inside the .hex/.elf).
Static IP 192.168.1.10, TCP port 5000, A1 divider 10k/10k (+5V rail).
Rebuild if you change CM7/Net/Inc/amr_config.h.
