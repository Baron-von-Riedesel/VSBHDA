
# Create vsbhda.exe with Open Watcom and JWasm.
# Enter
#   wmake
# Optionally, for a debug version, enter
#   wmake debug=1

# 1. Adjust WATCOM - directory where Open Watcom is installed.
# 2. Adjust USE19  - should be 1 if OW v1.9 is to be used.
# 3. Adjust USEJWL - should be 0 if JWLink isn't available
#                    and OW's WLink is to be used.
#
# The Makefile assumes that the OW Win32 branch is used.
# To use it unmodified in DOS requires the HX DOS extender and
# to setup HX for full Win32 emulation:
#  C:\>HDPMI32 -a -r
#  C:\>SET DPMILDR=8
#  C:\>HXLDR32
#
# A few modules from the HX DOS extender development package are used.
# They are included as binaries in directory res:
#
# 1. loadpero.bin  pe loader stub attached to binary.
# 2. patchpe.exe   patches PE signature to PX; only needed if
#                  OW WLink is used instead of JWLink.

!ifndef DEBUG
DEBUG=0
!endif

!ifndef WATCOM
WATCOM=\ow20
!endif

# use OW v2 (0) or OW v1.9 (1)
!ifndef USE19
USE19=0
!endif

# use jwlink (1) or wlink (0)
!ifndef USEJWL
USEJWL=1
!endif

# set to 0 to create the (deprecated) monolithic variant
!ifndef DYNAMIC
DYNAMIC=1
!endif

# activate next line if FM synth should be deactivated
#NOFM=1

CC=$(WATCOM)\binnt\wcc386.exe
CPP=$(WATCOM)\binnt\wpp386.exe
LIB=$(WATCOM)\binnt\wlib.exe
ASM=jwasm.exe

NAME=VSBHDA

!if $(USEJWL)
LINK=jwlink.exe
FMTHX=hx
CONSTATTR=segment CONST readonly
CONST2ATTR=segment CONST2 readonly
!else
LINK=$(WATCOM)\binnt\wlink.exe
FMTHX=
!endif

!if $(DEBUG)
OUTD=owd
OUTD16=ow16d
C_DEBUG_FLAGS=-D_DEBUG -DSNDISRLOG
A_DEBUG_FLAGS=-D_DEBUG -Fl$* -Sg
!else
OUTD=ow
OUTD16=ow16
C_DEBUG_FLAGS=
A_DEBUG_FLAGS=
!endif

!if $(USE19)
OW19=-DOW19
!endif

C_EXTRA_FLAGS=

!if $(DYNAMIC)
LOADDRVOBJ=$(OUTD)/loaddrv.obj
MAKE16=ow16.mak
!else
MAKE16=ow16l.mak
C_EXTRA_FLAGS=-DFLAT -DNODYN
!endif

!ifndef NOFM
FMOBJS=$(OUTD)/dbopl.obj	$(OUTD)/vopl3.obj
!endif

OBJFILES = &
	$(OUTD)/main.obj	$(OUTD)/sndisr.obj		$(OUTD)/ptrap.obj	$(OUTD)/linear.obj	$(OUTD)/pic.obj &
	$(OUTD)/vsb.obj		$(OUTD)/vdma.obj		$(OUTD)/virq.obj	$(OUTD)/vmpu.obj	$(OUTD)/tsf.obj &
	$(OUTD)/adpcm.obj	$(OUTD)/au_cards.obj	$(FMOBJS)			$(LOADDRVOBJ) &
	$(OUTD)/stackio.obj	$(OUTD)/stackisr.obj	$(OUTD)/sbisr.obj	$(OUTD)/int31.obj	$(OUTD)/rmwrap.obj	$(OUTD)/mixer.obj &
	$(OUTD)/hapi.obj	$(OUTD)/dprintf.obj		$(OUTD)/vioout.obj	$(OUTD)/dpmi.obj	$(OUTD)/uninst.obj	$(OUTD)/getenv.obj &
	$(OUTD)/malloc.obj	$(OUTD)/sbrk.obj		$(OUTD)/fileacc.obj	$(OUTD)/logfile.obj	$(OUTD)/strtol.obj	$(OUTD)/_matherr.obj &
	$(OUTD)/dpmiisr.obj

!if !$(DYNAMIC)
OBJFILES += &
	$(OUTD)/ac97mix.obj		$(OUTD)/dmabuff.obj		$(OUTD)/pcibios.obj		$(OUTD)/physmem.obj		$(OUTD)/timer.obj &
	$(OUTD)/sc_e1371.obj	$(OUTD)/sc_ich.obj		$(OUTD)/sc_inthd.obj	$(OUTD)/sc_via82.obj &
	$(OUTD)/sc_sbgen.obj	$(OUTD)/sblive.obj		$(OUTD)/sblive24.obj &
	$(OUTD)/sc_sbxfi.obj	$(OUTD)/cthw20k1.obj	$(OUTD)/cthw20k2.obj &
	$(OUTD)/sc_e1370.obj	$(OUTD)/sc_cs4281.obj &
!endif

	
C_OPT_FLAGS=-q -mf -oxa -ecc -5s -fp5 -fpi87 -wcd=111
# OW's wpp386 doesn't like the -ecc option
CPP_OPT_FLAGS=-q -oxa -mf -bc -5s -fp5 -fpi87 
!ifdef NOFM
C_EXTRA_FLAGS=$(C_EXTRA_FLAGS) -DNOFM
!endif
LD_FLAGS=
LD_EXTRA_FLAGS=op M=$(OUTD)/$(NAME).map

INCLUDES=-I$(WATCOM)\h -Iinclude
LIBS=

{src}.asm{$(OUTD)}.obj
	@$(ASM) -q -D?MODEL=flat -Isrc\startup $(A_DEBUG_FLAGS) -Fo$@ $<

{src}.c{$(OUTD)}.obj
	@$(CC) $(C_DEBUG_FLAGS) $(C_OPT_FLAGS) $(C_EXTRA_FLAGS) -Isrc $(INCLUDES) -fo=$@ $<

{src}.cpp{$(OUTD)}.obj
	@$(CPP) $(C_DEBUG_FLAGS) $(CPP_OPT_FLAGS) $(C_EXTRA_FLAGS) $(CPPFLAGS) -Isrc $(INCLUDES) -fo=$@ $<

!if !$(DYNAMIC)
{srcdrv}.c{$(OUTD)}.obj
	@$(CC) $(C_DEBUG_FLAGS) $(C_OPT_FLAGS) $(C_EXTRA_FLAGS) -Isrcdrv $(INCLUDES) -fo=$@ $<
!endif

{src\startup}.asm{$(OUTD)}.obj
	@$(ASM) -q -zcw -D?MODEL=flat $(OW19) $(A_DEBUG_FLAGS) -Fo$@ $<

all: $(OUTD) $(OUTD)\$(NAME).exe $(OUTD16)\$(NAME)16.exe

$(OUTD):
	@mkdir $(OUTD)

$(OUTD)\$(NAME).EXE: $(OUTD)\$(NAME).lib $(OUTD)\cstrtdhx.obj
	@$(LINK) @<<
format win pe $(FMTHX) runtime console
file { $(OUTD)\cstrtdhx $(OUTD)\main $(OUTD)\linear $(LOADDRVOBJ) } name $*.EXE
libpath $(WATCOM)\lib386\dos;$(WATCOM)\lib386
lib $(OUTD)\$(NAME).lib
op q,m=$(OUTD)\$(NAME).map,stub=res\loadpero.bin,stack=0x10000,heap=0x1000
$(CONSTATTR) $(CONST2ATTR)
<<
!if !$(USEJWL)
	@res\patchpe $*.EXE
!endif

$(OUTD16)\$(NAME)16.EXE: .always
	@wmake -h -f $(MAKE16) debug=$(DEBUG) watcom=$(WATCOM) use19=$(USE19) usejwl=$(USEJWL)

$(OUTD)\$(NAME).lib: $(OBJFILES)
	@$(LIB) -q -b -n $(OUTD)\$(NAME).lib $(OBJFILES)

!if !$(DYNAMIC)
$(OUTD)/ac97mix.obj:   srcdrv\ac97mix.c
$(OUTD)/cthw20k1.obj:  srcdrv\cthw20k1.c
$(OUTD)/cthw20k2.obj:  srcdrv\cthw20k2.c
$(OUTD)/dmabuff.obj:   srcdrv\dmabuff.c
$(OUTD)/physmem.obj:   srcdrv\physmem.c
$(OUTD)/pcibios.obj:   srcdrv\pcibios.c
$(OUTD)/sblive24.obj:  srcdrv\sblive24.c
$(OUTD)/sblive.obj:    srcdrv\sblive.c
$(OUTD)/sc_cs4281.obj: srcdrv\sc_cs4281.c
$(OUTD)/sc_e1370.obj:  srcdrv\sc_e1370.c
$(OUTD)/sc_e1371.obj:  srcdrv\sc_e1371.c
$(OUTD)/sc_ich.obj:    srcdrv\sc_ich.c
$(OUTD)/sc_inthd.obj:  srcdrv\sc_inthd.c
$(OUTD)/sc_sbgen.obj:  srcdrv\sc_sbgen.c
$(OUTD)/sc_sbxfi.obj:  srcdrv\sc_sbxfi.c
$(OUTD)/sc_via82.obj:  srcdrv\sc_via82.c
$(OUTD)/timer.obj:     srcdrv\timer.c
!else
$(OUTD)/loaddrv.obj:   src\loaddrv.asm
	@$(ASM) -q -D?MODEL=flat -Iinclude -Isrc\startup $(A_DEBUG_FLAGS) -Fo$@ $<
!endif

$(OUTD)/adpcm.obj:     src\adpcm.c
$(OUTD)/au_cards.obj:  src\au_cards.c
$(OUTD)/dpmi.obj:      src\dpmi.asm
$(OUTD)/dpmiisr.obj:   src\dpmiisr.asm
$(OUTD)/fileacc.obj:   src\fileacc.asm
$(OUTD)/hapi.obj:      src\hapi.asm
$(OUTD)/int31.obj:     src\int31.asm
$(OUTD)/linear.obj:    src\linear.c
$(OUTD)/logfile.obj:   src\logfile.asm
$(OUTD)/main.obj:      src\main.c
$(OUTD)/mixer.obj:     src\mixer.asm
$(OUTD)/pic.obj:       src\pic.c
$(OUTD)/ptrap.obj:     src\ptrap.c
$(OUTD)/sbisr.obj:     src\sbisr.asm
$(OUTD)/sndisr.obj:    src\sndisr.c
$(OUTD)/stackio.obj:   src\stackio.asm
$(OUTD)/stackisr.obj:  src\stackisr.asm
$(OUTD)/tsf.obj:       src\tsf.c
$(OUTD)/uninst.obj:    src\uninst.asm
$(OUTD)/vdma.obj:      src\vdma.c
$(OUTD)/virq.obj:      src\virq.c
$(OUTD)/vmpu.obj:      src\vmpu.c
$(OUTD)/vsb.obj:       src\vsb.c
!ifndef NOFM
$(OUTD)/dbopl.obj:     src\dbopl.cpp
$(OUTD)/vopl3.obj:     src\vopl3.cpp
	@$(CPP) $(C_DEBUG_FLAGS) -q -oxa -mf -bc -ecc -5s -fp5 -fpi87 $(C_EXTRA_FLAGS) $(CPPFLAGS) $(INCLUDES) -fo=$@ $<
!endif
$(OUTD)/cstrtdhx.obj:  src\startup\cstrtdhx.asm
$(OUTD)/dprintf.obj:   src\startup\dprintf.asm
$(OUTD)/getenv.obj:    src\startup\getenv.asm
$(OUTD)/malloc.obj:    src\startup\malloc.asm
$(OUTD)/sbrk.obj:      src\startup\sbrk.asm
$(OUTD)/strtol.obj:    src\startup\strtol.asm
$(OUTD)/vioout.obj:    src\startup\vioout.asm
$(OUTD)/_matherr.obj:  src\startup\_matherr.asm

# to avoid any issues with 16-bit relocations in PE binaries,
# the 16-bit code is included in binary format into rmwrap.asm.

$(OUTD)/rmwrap.obj:    src\rmwrap.asm src\rmcode1.asm src\rmcode2.asm
	@$(ASM) -q -bin -Fl$(OUTD)\ -Fo$(OUTD)\rmcode1.bin src\rmcode1.asm
	@$(ASM) -q -bin -Fl$(OUTD)\ -Fo$(OUTD)\rmcode2.bin src\rmcode2.asm
	@$(ASM) -q -D?MODEL=flat $(OW19) -Fo$@ -DOUTD=$(OUTD) src\rmwrap.asm

clean: .SYMBOLIC
	@wmake -h -f $(MAKE16) debug=$(DEBUG) clean
	@del $(OUTD)\$(NAME).EXE
	@del $(OUTD)\$(NAME).lib
	@del $(OUTD)\*.obj
	@del $(OUTD)\*.lst
	@del $(OUTD)\*.map
	@del $(OUTD)\rmcode?.bin
