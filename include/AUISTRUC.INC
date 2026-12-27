
;--- structs SNDCARD_INFO and AUI for assembly.

if 0
FUNC1 typedef proto c :dword
PFUNC1 typedef ptr FUNC1
FUNC2 typedef proto c :dword, :dword
PFUNC2 typedef ptr FUNC2
FUNC3 typedef proto c :dword, :dword, :dword
PFUNC3 typedef ptr FUNC3
else
PFUNC1 textequ <dd>
PFUNC2 textequ <dd>
PFUNC3 textequ <dd>
endif

;--- must match struct sndcard_info_s, defined in AUISTRUC.H

SNDCARD_INFO struct
shortname dd ?
infobits  dd ?
adetect   PFUNC1 ?
start     PFUNC1 ?
stop      PFUNC1 ?
close     PFUNC1 ?
setrate   PFUNC1 ?
writedata PFUNC3 ?
getpos    PFUNC1 ?
irq       PFUNC1 ?
wrMixer   PFUNC3 ?
rdMixer   PFUNC2 ?
Mixerdata dd ?
datasize  dd ?
SNDCARD_INFO ends

;--- the member's positions must match those in struct audioout_info_s in auistruc.h

AUI struct
private_data dd ?
card_info    dd ?	;*sndcard_info 
card_pDmaBuffer dd ?
             dd ?	;freq_card
             db 8 dup (?)	;chan_card - card_outdev
bOMode       db ?
AUI ends
