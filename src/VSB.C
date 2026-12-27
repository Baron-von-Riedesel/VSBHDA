
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>

#include "CONFIG.H"
#include "PLATFORM.H"
#include "VSB.H"
#include "VIRQ.H"
#include "VDMA.H"
#include "PTRAP.H"
#include "VOPL3.H"
#if VMPU
#include "VMPU.H"
#endif
#include "AU_CARDS.H"
#include "ADPCM.H"

/* compatibility switches */
#define FASTCMD14     1 /* 1=DSP cmd 0x14 for SB detection is handled instantly */
#define SBMIDIUART    1 /* support DSP cmds 0x34-0x37 */
#define CMD10NOWAIT   1 /* 1=don't set busy flag if DSP cmd==0x10 (both cmd & data) */
#define CMD10LASTSMPL 1 /* 1=save last sample and supply it as first in next read */
#define CMDPORTMASK 0x3 /* mask to determine when a cmd port is to be "busy" */
#define DISPSTAT      0 /* 1=support displaying DSP status - obsolete */
#define TCADJ         0 /* 1=adjust rate 10989 (TC 165) to 11025 */
#define MODMIXER81    1 /* 1=allow to modify mixer reg 0x81 (DMA channels) */

#define MIXERREADLOG /* enable mixer read log */
#define MIXERWRITELOG /* enable mixer write log */

extern struct globalvars gvars;

#if REINITOPL
extern void MAIN_ReinitOPL( void );
#endif
extern void MAIN_Uninstall( void );

static const uint16_t VSB_DSPVersion[] =
{
    0,
    0x0100,
    0x0105, /* type 2: SB 1.5?  */
    0x0202, /* type 3: SB 2.01  */
    0x0302, /* type 4: SB Pro 2 */
    0x0302, /* type 5: ?        */
    0x0405, /* type 6: SB16     */
};

static const uint8_t VSB_IRQMap[] = {2,5,7,10};
#if 0
static const int VSB_TimeConstantMapMono[][2] = {
    0xA5, 11025,
    0xD2, 22050,
    0xE9, 44100,
};
#endif

// number of bytes in input for commands (sb1/sb2/sbpro)
static const uint8_t DSP_cmd_len_sb[256] = {
  0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,  // 0x00 /* 4 for non-SB16 is supposed to return a value! */
//1,0,0,0, 2,0,2,2, 0,0,0,0, 0,0,0,0,  // 0x10
  1,0,0,0, 2,2,2,2, 0,0,0,0, 0,0,0,0,  // 0x10 Wari hack
  0,0,0,0, 2,0,0,0, 0,0,0,0, 0,0,0,0,  // 0x20
  0,0,0,0, 0,0,0,0, 1,0,0,0, 0,0,0,0,  // 0x30

//1,2,2,0, 0,0,0,0, 2,0,0,0, 0,0,0,0,  // 0x40
  1,0,0,0, 0,0,0,0, 2,0,0,0, 0,0,0,0,  // 0x40 v1.9 (cmds 41/42 are SB16 only)
  0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,  // 0x50
  0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,  // 0x60
  0,0,0,0, 2,2,2,2, 0,0,0,0, 0,0,0,0,  // 0x70

  2,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,  // 0x80
  0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,  // 0x90
  0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,  // 0xa0
  0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,  // 0xb0

  0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,  // 0xc0
  0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,  // 0xd0
  1,0,1,0, 1,0,0,0, 0,0,0,0, 0,0,0,0,  // 0xe0
  0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0   // 0xf0
};

#if SB16
// number of bytes in input for commands (sb16)
static const uint8_t DSP_cmd_len_sb16[256] = {
  0,0,0,0, 1,2,0,0, 1,0,0,0, 0,0,2,1,  // 0x00 /* 4,5,8,E & F are ASP cmds */
//  1,0,0,0, 2,0,2,2, 0,0,0,0, 0,0,0,0,  // 0x10
  1,0,0,0, 2,2,2,2, 0,0,0,0, 0,0,0,0,  // 0x10 Wari hack
  0,0,0,0, 2,0,0,0, 0,0,0,0, 0,0,0,0,  // 0x20
  0,0,0,0, 0,0,0,0, 1,0,0,0, 0,0,0,0,  // 0x30

  1,2,2,0, 0,0,0,0, 2,0,0,0, 0,0,0,0,  // 0x40
  0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,  // 0x50
  0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,  // 0x60
  0,0,0,0, 2,2,2,2, 0,0,0,0, 0,0,0,0,  // 0x70

  2,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,  // 0x80
  0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,  // 0x90
  0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,  // 0xa0
  3,3,3,3, 3,3,3,3, 3,3,3,3, 3,3,3,3,  // 0xb0

  3,3,3,3, 3,3,3,3, 3,3,3,3, 3,3,3,3,  // 0xc0
  0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,  // 0xd0
  1,0,1,0, 1,0,0,0, 0,0,0,0, 0,0,0,0,  // 0xe0
  0,0,0,0, 0,0,0,0, 0,1,0,0, 0,0,0,0   // 0xf0
};
/* SB Pro mixer CT1345 registers (2/6/C/E);
 * register 2 actually is a CT1335 register, it's r/o on a SB Pro.
 */
static const uint16_t CT1345_Regs = 1 << 2 | 1 << 6 | 1 << 12 | 1 << 14;
#endif

/* bitfield for SB16-only DSP cmds */
static const uint16_t DSP_cmd_sb16only[16] = {
    0xC000,0x0,        // 0x00-0x1f  0E, 0F
    0x0000,0x0,        // 0x20-0x3f
    0x00A6,0x0,        // 0x40-0x5f  41, 42, 45, 47
    0x0000,0x0,        // 0x60-0x7f
    0x0000,0x0,        // 0x80-0x9f
    0x0000,0xffff,     // 0xA0-0xBf  Bx
    0xffff,0x0260,     // 0xC0-0xDf  Cx, D5, D6, D9
    0x0000,0x3808      // 0xE0-0xFf  F3, FB, FC, FD
};

#define SB16_ONLY() /* now dummy, replaced by DSP_cmd_sb16only[] */

static const uint8_t SB_Copyright[] = "COPYRIGHT (C) CREATIVE TECHNOLOGY LTD, 1992.";

#define VSB_DIRECTBUFFER_SIZE 256  /* max is 256 so long as DirIdxR/W is uint8_t */

struct VSB_Status {
    int SampleRate;        /* sample rate current op */
    unsigned int Length;   /* the (sound buffer) length argument, unmodified */
    unsigned int BytesPlayed; /* bytes read from sound buffer */
    unsigned int Bits;     /* bits of current play op */
    unsigned int Channels;
#if FASTCMD14
    unsigned int Cmd14Cnt;
#endif
    void *hAU;
    uint16_t DSPVer;

    uint8_t dsp_cmd;
    uint8_t dsp_cmd_len;
    uint8_t dsp_in_pos;
    uint8_t dsp_in_data[4];
    uint8_t Irq;      /* IRQ, set by Init (2/5/7) */
    //uint8_t Dma8;     /* 8-bit DMA channel */
    //uint8_t Dma16;    /* 16-bit DMA channel */
    uint8_t MixerMax;
    uint8_t MixerRegIndex;
    uint8_t DirIdxW; /* current write index to DirectBuffer */
    uint8_t DirIdxR; /* v1.9: current read index to DirectBuffer */
#if CMD10LASTSMPL
    uint8_t DirLastSmpl;
#endif
    uint8_t Started;  /* 1=DMA transfer started */
    uint8_t Auto; /* 1=auto-initialize mode active */
    uint8_t Silent;
    uint8_t Signed;
    uint8_t HighSpeed;
#if SBMIDIUART
    uint8_t UARTMode;
    //uint8_t SavedStarted;
#endif
    uint8_t ResetState;
    uint8_t TestReg;
    uint8_t bWS;        /* count for cmd port status return value */
    uint8_t DMAID_A;
    uint8_t DMAID_X;
    uint8_t last_dsp_cmd;
    uint8_t DataBytes; /* # of bytes to read from DataBuffer */
    uint8_t DataBuffer[48];
    uint8_t bSpeaker;
    uint8_t bTimeConst;
    uint8_t MixerRegs[SB_MIXERREG_MAX16+1];

    uint8_t DirectBuffer[VSB_DIRECTBUFFER_SIZE];
};

static struct VSB_Status vsb;

/* search item in table, return index if found, else -1 */

static int FindItem(const uint8_t* array, int count, uint8_t  val)
//////////////////////////////////////////////////////////////////
{
    int i;
    for( i = 0; i < count; ++i ) {
        if(array[i] == val)
            return i;
    }
    return -1;
}

/* write port 2x4 - set mixer index register */

static void VSB_Mixer_SetIndex( uint8_t value )
///////////////////////////////////////////////
{
    //dbgprintf(("VSB_Mixer_SetIndex(%u)\n", value));
    vsb.MixerRegIndex = value;
}

static void VSB_MixerReset( void )
//////////////////////////////////
{
	/* reg 02: it's a CT1335 register;
	 * some docs claim it's SB Pro only, L&R, default 0x99 - probably a mistake!?
	 * VSBHDA reads it if type < 4 ( SB 2 or below );
	 * reg 06: for SB Pro, it's called FMCTL - bits 5+6 used to mute FM left/right;
	 * reg 0A: it's voice volume for SB only, for SBPro/SB16 it's MIC level (2/3 bits);
	 */
	vsb.MixerRegs[SB_MIXERREG_MASTERVOL] = 0xD; /* 02: bits 1-3 */
	vsb.MixerRegs[SB_MIXERREG_MIDIVOL] = 0xD;   /* 06: bits 1-3 */
	vsb.MixerRegs[SB_MIXERREG_VOICEVOL] = 0x6;  /* 0A: bits 1-2, default ? */

	/* v2.1: set SB Pro output mode filter ( previously it was set in DSP reset ) */
	vsb.MixerRegs[SB_MIXERREG_MODEFILTER] = 0x11; /* SB Pro: mono, no filter */

	vsb.MixerRegs[SB_MIXERREG_VOICESTEREO] = 0xCC;  /* 04: */
	vsb.MixerRegs[SB_MIXERREG_MASTERSTEREO] = 0xCC; /* 22: */
	vsb.MixerRegs[SB_MIXERREG_MIDISTEREO] = 0xCC;   /* 26: */
#if SB16
	if(vsb.DSPVer >= 0x0400) { //SB16
		vsb.MixerRegs[SB16_MIXERREG_MASTERL] = 0xC0; /* 5 bits only (3-7) */
		vsb.MixerRegs[SB16_MIXERREG_MASTERR] = 0xC0;
		vsb.MixerRegs[SB16_MIXERREG_VOICEL] = 0xC0;
		vsb.MixerRegs[SB16_MIXERREG_VOICER] = 0xC0;
		vsb.MixerRegs[SB16_MIXERREG_MIDIL] = 0xC0;
		vsb.MixerRegs[SB16_MIXERREG_MIDIR] = 0xC0;
		vsb.MixerRegs[SB16_MIXERREG_OUTCTRL] = 0x1F; /* v1.8 */
		vsb.MixerRegs[SB16_MIXERREG_INPCTRLL] = 0x15; /* v1.8 */
		vsb.MixerRegs[SB16_MIXERREG_INPCTRLR] = 0x0B; /* v1.8 */
		vsb.MixerRegs[SB16_MIXERREG_TREBLEL] = 0x80;
		vsb.MixerRegs[SB16_MIXERREG_TREBLER] = 0x80;
		vsb.MixerRegs[SB16_MIXERREG_BASSL] = 0x80;
		vsb.MixerRegs[SB16_MIXERREG_BASSR] = 0x80;
	}
#endif
}

/* write port 2x5 */

static void VSB_Mixer_Write( uint8_t value )
////////////////////////////////////////////
{
#ifdef MIXERWRITELOG
    dbgprintf(("VSB_Mixer_Write(idx=%u, data=0x%x)\n", vsb.MixerRegIndex, value));
#endif
    if ( vsb.MixerRegIndex > vsb.MixerMax )
        return;

    if ( vsb.MixerRegIndex == SB_MIXERREG_RESET )
        VSB_MixerReset();
    /* INT and DMA setup are readonly */
#if MODMIXER81
    if ( vsb.MixerRegIndex == SB_MIXERREG_INT_SETUP )
#else
    if ( vsb.MixerRegIndex == SB_MIXERREG_INT_SETUP || vsb.MixerRegIndex == SB_MIXERREG_DMA_SETUP )
#endif
        return;
    if ( vsb.MixerRegIndex < 0x30 && (vsb.MixerRegIndex & 0x11) )
        return;
#if SB16
    if( vsb.DSPVer >= 0x0400 ) { //SB16
        if( vsb.MixerRegIndex >= SB16_MIXERREG_MASTERL && vsb.MixerRegIndex <= SB16_MIXERREG_CDR ) {
            //5bits, drop lowest bit
            uint8_t mask;
            if ( vsb.MixerRegIndex & 1 ) { /* right? */
                value >>= 4;
                mask = 0xF0;
            } else {
                value &= 0xF0;
                mask = 0x0F;
            }
            switch(vsb.MixerRegIndex) {
            case SB16_MIXERREG_MASTERL: /* translate 30/31 to 22 */
            case SB16_MIXERREG_MASTERR:
                vsb.MixerRegs[SB_MIXERREG_MASTERSTEREO] &= mask;
                vsb.MixerRegs[SB_MIXERREG_MASTERSTEREO] |= value;
                break;
            case SB16_MIXERREG_VOICEL: /* translate 32/33 to 04 */
            case SB16_MIXERREG_VOICER:
                vsb.MixerRegs[SB_MIXERREG_VOICESTEREO]  &= mask;
                vsb.MixerRegs[SB_MIXERREG_VOICESTEREO]  |= value;
                break;
            case SB16_MIXERREG_MIDIL: /* translate 34/35 to 26 */
            case SB16_MIXERREG_MIDIR:
                vsb.MixerRegs[SB_MIXERREG_MIDISTEREO]   &= mask;
                vsb.MixerRegs[SB_MIXERREG_MIDISTEREO]   |= value;
                break;
            case SB16_MIXERREG_CDL: /* translate 36/37 to 28 */
            case SB16_MIXERREG_CDR:
                vsb.MixerRegs[SB_MIXERREG_CDSTEREO]     &= mask;
                vsb.MixerRegs[SB_MIXERREG_CDSTEREO]     |= value;
                AU_setmixer_one( vsb.hAU, AU_MIXCHAN_CDIN, AU_MIXCHANFUNC_VOLUME, MIXER_SETMODE_ABSOLUTE, (vsb.MixerRegs[SB_MIXERREG_CDSTEREO] & 0xF) * 100 / 16 );
                break;
            }
        } else {
            /* map registers:
             * SB16: auto update MASTERL/MASTERR if MASTERSTEREO is set
             * SB16: auto update VOICEL/VOICER   if VOICESTEREO is set
             * SB16: auto update MIDIL/MIDIR     if MIDISTEREO is set
             */
            switch ( vsb.MixerRegIndex ) {
            case SB_MIXERREG_MASTERSTEREO: /* 22 - SB Pro+ */
                vsb.MixerRegs[SB16_MIXERREG_MASTERR] = ((value & 0xF) << 4) | 8;
                vsb.MixerRegs[SB16_MIXERREG_MASTERL] = (value & 0xF0) | 8;
                break;
            case SB_MIXERREG_VOICESTEREO: /* 04 - SB Pro+ */
                vsb.MixerRegs[SB16_MIXERREG_VOICER]  = ((value & 0xF) << 4) | 8;
                vsb.MixerRegs[SB16_MIXERREG_VOICEL]  = (value & 0xF0) | 8;
                break;
            case SB_MIXERREG_MIDISTEREO: /* 26 - SB Pro+ */
                vsb.MixerRegs[SB16_MIXERREG_MIDIR]   = ((value & 0xF) << 4) | 8;
                vsb.MixerRegs[SB16_MIXERREG_MIDIL]   = (value & 0xF0) | 8;
                break;
            case SB_MIXERREG_CDSTEREO: /* 28 - SB Pro+ */
                vsb.MixerRegs[SB16_MIXERREG_CDR]     = ((value & 0xF) << 4) | 8;
                vsb.MixerRegs[SB16_MIXERREG_CDL]     = (value & 0xF0) | 8;
                AU_setmixer_one( vsb.hAU, AU_MIXCHAN_CDIN, AU_MIXCHANFUNC_VOLUME, MIXER_SETMODE_ABSOLUTE, (vsb.MixerRegs[SB_MIXERREG_CDSTEREO] & 0xF) * 100 / 16 );
                break;
            default:
                /* v2.1: if SB16 DSP, protect all CT1345 registers ( not just 14 ); enabled by /CF16 */
                if ((gvars.compatflags & CF_CT1345) && vsb.MixerRegIndex < 16 && (CT1345_Regs & (1 << vsb.MixerRegIndex )))
                    return;
                break;
            }
        }
    }
#endif
    vsb.MixerRegs[vsb.MixerRegIndex] = value;
    return;
}

/* read port 2x5 */

static uint8_t VSB_Mixer_Read( void )
/////////////////////////////////////
{
#ifdef MIXERREADLOG
    dbgprintf(("VSB_Mixer_Read(%u)=0x%x\n", vsb.MixerRegIndex, vsb.MixerRegIndex <= vsb.MixerMax ? vsb.MixerRegs[vsb.MixerRegIndex] : 0xFF ));
#endif
    if ( vsb.MixerRegIndex <= vsb.MixerMax ) {
        /* v1.8: mixer reg 1 returns value of last (valid) register read op */
        vsb.MixerRegs[SB_MIXERREG_STATUS] = vsb.MixerRegs[vsb.MixerRegIndex];
        return vsb.MixerRegs[vsb.MixerRegIndex];
    }
    return(0xFF);
}

static void DSP_AddData( uint8_t data )
///////////////////////////////////////
{
    vsb.DataBytes %= sizeof vsb.DataBuffer;
    vsb.DataBuffer[vsb.DataBytes] = data;
    vsb.DataBytes++;
    return;
}

#if DISPSTAT
static void VSB_DispStatus( void )
//////////////////////////////////
{
	printf("VSB Length/Played/Bits: %u/0x%X/%u\n", vsb.Length, vsb.BytesPlayed, vsb.Bits );
	printf("VSB Started/Auto/Silent/Signed: %u/%u/%u/%u\n", vsb.Started, vsb.Auto, vsb.Silent, vsb.Signed );
# if !HOSTRT
    VIRQ_Check();
# endif
    return;
}
#endif

/* write port 2x6 */

static void DSP_Reset( uint8_t value )
//////////////////////////////////////
{
    dbgprintf(("DSP_Reset: %u\n",value));
    if(value == 1) {
#if SBMIDIUART
        /* DSP reset does nothing specific if UART mode is on */
        //if (vsb.UARTMode) {
            vsb.UARTMode = false;
            //vsb.Started = vsb.SavedStarted;
            //return;
        //}
#endif
        vsb.ResetState = true;
        /* v1.5: bits 4-7 are rsvd, set to 1? DosBox sets to 0 - check a real SB16! */
        /* v1.7: now done in VSB_Init() - INT_SETUP and DMA_SETUP are r/o registers */
        //vsb.MixerRegs[SB_MIXERREG_INT_SETUP] = 0xF0 | (1 << FindItem(VSB_IRQMap, countof(VSB_IRQMap), vsb.Irq));
        vsb.MixerRegs[SB_MIXERREG_IRQ_STATUS] &= ~0x7;
        /* v2.1: don't reset mixer regs on DSP reset! */
        //vsb.MixerRegs[SB_MIXERREG_MODEFILTER] = 0x11; //SB Pro: mono, no filter
        vsb.MixerRegIndex = 0;
        vsb.dsp_cmd = SB_DSP_NOCMD;
        vsb.DataBytes = 0;
        VSB_Stop();
        vsb.SampleRate = 0;
        vsb.Length = 0;
        vsb.HighSpeed = false;
        vsb.Auto = false;
        vsb.Signed = false;
        vsb.Silent = false;
        vsb.Bits = 8;
        vsb.DMAID_A = 0xAA;
        vsb.DMAID_X = 0x96;
        vsb.DirIdxW = 0;
        vsb.DirIdxR = 0;
#if CMD10LASTSMPL
        vsb.DirLastSmpl = 0x80;
#endif
        vsb.bWS = 0; /* init port 0c status count */
        vsb.bTimeConst = 0xD2; /* = 22050 */
#if FASTCMD14
        vsb.Cmd14Cnt = 4;
#endif
        vsb.last_dsp_cmd = SB_DSP_NOCMD;
        /* v1.8: no auto-reset of the mixer */
        //VSB_Mixer_SetIndex( SB_MIXERREG_RESET );
        //VSB_Mixer_Write( 1 );
        /* v1.8: check if SB int vector is still valid */
#if !HOSTRT
        VIRQ_Check();
#endif
#if REINITOPL
        MAIN_ReinitOPL();
#endif
    } else if ( vsb.ResetState ) {
        switch (value) {
        case 0:
            DSP_AddData( 0xAA );
            break;
        case 0x55:  /* uninstall */
            MAIN_Uninstall();
            break;
#if DISPSTAT
        case 0x56:
            VSB_DispStatus();
            break;
#endif
        }
        vsb.ResetState = false;
    }
    return;
}

static void VSB_SetIRQStatus( uint8_t flag )
////////////////////////////////////////////
{
    vsb.MixerRegs[SB_MIXERREG_IRQ_STATUS] |= flag;
    return;
}

/* translate time constant to frequency
 * magic limit values:
 * 234: 1.000.000 / 22 = 45454
 * 212: 1.000.000 / 44 = 22727
 * 210: 1.000.000 / 46 = 21739
 * 189: 1.000.000 / 67 = 14925
 * 179: 1.000.000 / 77 = 12987
 * 172: 1.000.000 / 84 = 11904
 * 165: 1.000.000 / 91 = 10989
 */

static int CalcSampleRate( uint16_t value )
///////////////////////////////////////////
{
    int rc;
    uint8_t limit;

    if ( vsb.DSPVer < 0x300 )
        limit = ( vsb.Bits == 2 ? 189 : (vsb.Bits <= 4 ? 172 : 210));
    else if ( vsb.Bits < 8 )
        limit = ( vsb.Bits == 2 ? 165 : (vsb.Bits == 3 ? 179 : 172));
    else
        limit = ((vsb.DSPVer >= 0x0400) || vsb.HighSpeed ) ? 234 : 212;

    value = min(value, limit);
    //rc = 256000000u / (( 65536u - (value << 8) ) << shift );
    rc = 1000000u / ( 256 - value );
    if (vsb.Bits == 8 && (vsb.MixerRegs[SB_MIXERREG_MODEFILTER] & 2))
        rc >>= 1;
#if TCADJ
    if ( rc == 10989 ) rc = 11025;
#endif
    return rc;
}

static void DSP_DoCommand( uint32_t );

/* write port 2xC */

static void DSP_Write0C( uint8_t value, uint32_t flags )
////////////////////////////////////////////////////////
{
    /* some progs want the cmd port 0x0C to be busy after the port has been written */
    vsb.bWS = CMDPORTMASK;  /* v1.9: next read of port 0x0C will return status "busy" */
    if ( vsb.dsp_cmd == SB_DSP_NOCMD ) {
        if( vsb.HighSpeed ) { /* highspeed mode rejects further cmds until reset (flag never set for SB16) */
            dbgprintf(("DSP_Write: cmd %X ignored, HighSpeed active\n", value ));
            return;
        }
#if SBMIDIUART
        if ( vsb.UARTMode ) {
            VMPU_SBMidi_RawWrite( value );
            return;
        }
#endif
        vsb.dsp_cmd = value;
#if CMD10NOWAIT
        /* for direct cmd don't set busy flag; this cmd is (usually) handled during
         * timer interrupts and if the program detects the busy flag set it may just
         * exit.
         */
        if ( value == 0x10 ) vsb.bWS = 0;
#endif
#if SB16
        if (vsb.DSPVer >= 0x400)
            vsb.dsp_cmd_len = DSP_cmd_len_sb16[value];
        else
#endif
            vsb.dsp_cmd_len = DSP_cmd_len_sb[value];
        vsb.dsp_in_pos = 0;
    } else {
        vsb.dsp_in_data[vsb.dsp_in_pos] = value;
        vsb.dsp_in_pos++;
    }
    if ( vsb.dsp_in_pos >= vsb.dsp_cmd_len ) {
        DSP_DoCommand( flags );
        vsb.dsp_cmd = SB_DSP_NOCMD;
    }
}

#define GetLowDMA() BSF(vsb.MixerRegs[SB_MIXERREG_DMA_SETUP])

static void DSP_DoCommand( uint32_t flags )
///////////////////////////////////////////
{
    /* check if cmd is SB16-only */
#if SB16
    if ( ( vsb.DSPVer < 0x400 ) && ( DSP_cmd_sb16only[vsb.dsp_cmd >> 4] & (1 << (vsb.dsp_cmd & 0xf) ) ) )
#else
    if ( DSP_cmd_sb16only[vsb.dsp_cmd >> 4] & (1 << (vsb.dsp_cmd & 0xf) ) )
#endif
        return;


    switch ( vsb.dsp_cmd ) {
    case SB_DSP_SPEAKER_ON: /* D1 */
        vsb.bSpeaker = 0xff;
        dbgprintf(("DSP_DoCommand(%X): speaker on\n", vsb.dsp_cmd ));
        break;
    case SB_DSP_SPEAKER_OFF: /* D3 */
        vsb.bSpeaker = 0;
        dbgprintf(("DSP_DoCommand(%X): speaker off\n", vsb.dsp_cmd ));
        break;
    case SB_DSP_SPEAKER_STATUS: /* D8 */
        DSP_AddData( vsb.bSpeaker );
        dbgprintf(("DSP_DoCommand(%X): speaker status, databytes=%u\n", vsb.dsp_cmd, vsb.DataBytes ));
        break;
    case SB_DSP_HALT_DMA16: SB16_ONLY(); /* D5 */
    case SB_DSP_HALT_DMA: /* D0 */
        vsb.Started = false;
        dbgprintf(("DSP_DoCommand(%X): stop DMA\n", vsb.dsp_cmd ));
        break;
    case SB_DSP_CONTINUE_DMA16: SB16_ONLY(); /* D6 */
    case SB_DSP_CONTINUE_DMA: /* D4 */
        vsb.Started = true;
        dbgprintf(("DSP_DoCommand(%X): continue DMA\n", vsb.dsp_cmd ));
        break;
    case SB_DSP_CONT_16BIT_AUTO: /* 47 - SB16 only */
    case SB_DSP_CONT_8BIT_AUTO: SB16_ONLY(); /* 45 - SB16 only */
        vsb.Auto = true;
        dbgprintf(("DSP_DoCommand(%X): continue autoinit\n", vsb.dsp_cmd ));
        break;
    case SB_DSP_EXIT_16BIT_AUTO: SB16_ONLY(); /* D9 */
    case SB_DSP_EXIT_8BIT_AUTO:  /* DA */
        //if( vsb.Auto ) {
            vsb.Auto = false;
        //  vsb.Started = false;
        //}
        dbgprintf(("DSP_DoCommand(%X): stop autoinit\n", vsb.dsp_cmd ));
        break;
    case SB_DSP_8BIT_OUT_SNGL: /* 14 - single cycle 8-bit DMA transfer */
    case 0x15: /* 15 */
        vsb.MixerRegs[SB_MIXERREG_IRQ_STATUS] &= ~0x7;
        vsb.Length = vsb.dsp_in_data[0] | ( vsb.dsp_in_data[1] << 8 );
#if FASTCMD14
        /* v1.7: IRQ detection routines may have a very short wait loop;
         * the sound hardware interrupt may have a latency of several ms.
         */
        if ( ( vsb.Length < 32 ) && ( flags & TRAPF_IF ) ) {
            if ( vsb.Cmd14Cnt ) {
                vsb.Cmd14Cnt--;
                VIRQ_WaitForSndIrq();
            }
        }
#endif
        vsb.Auto = false; /* v1.7: added */
        vsb.Bits = 8;
        vsb.Channels = 1 + ((vsb.MixerRegs[SB_MIXERREG_MODEFILTER] >> 1) & 1);
        vsb.Signed = false;
        vsb.Silent = false;
        vsb.Started = true;
        vsb.BytesPlayed = 0;
        dbgprintf(("DSP_DoCommand(%X): single cycle, length=%u (0x%x), Rate=%u, started\n", vsb.dsp_cmd, vsb.Length, vsb.Length, vsb.SampleRate ));
        break;
    case SB_DSP_8BIT_OUT_SNGL_HS: /* 91 - SB2+ */
        /* HS mode exits when block transfer ends.
         * Unlike DSP cmd 0x14, this cmd doesn't expect to be followed by 2 bytes for the length;
         * instead, the length is defined with DSP cmd 0x48.
         */
    case SB_DSP_8BIT_OUT_AUTO_HS: /* 90 - SB2+, HS mode exit with reset (on SBPro) */
    case SB_DSP_8BIT_OUT_AUTO: /* 1C - SB2+ */
        vsb.MixerRegs[SB_MIXERREG_IRQ_STATUS] &= ~0x7;
        vsb.Auto = ( vsb.dsp_cmd == SB_DSP_8BIT_OUT_AUTO || vsb.dsp_cmd == SB_DSP_8BIT_OUT_AUTO_HS );
        vsb.Bits = 8;
        vsb.Channels = 1 + ((vsb.MixerRegs[SB_MIXERREG_MODEFILTER] >> 1) & 1);
        if ( vsb.DSPVer < 0x400 )
            vsb.HighSpeed = ( vsb.dsp_cmd == SB_DSP_8BIT_OUT_SNGL_HS || vsb.dsp_cmd == SB_DSP_8BIT_OUT_AUTO_HS );
        vsb.Signed = false;
        vsb.Silent = false;
        vsb.Started = true; //start transfer
        vsb.BytesPlayed = 0;
        dbgprintf(("DSP_DoCommand(%X): 8bit, autoinit=%u, HS=%u, channels=%u, started\n", vsb.dsp_cmd, vsb.Auto, vsb.HighSpeed, VSB_GetChannels() ));
        break;
#if ADPCM
    case SB_DSP_2BIT_OUT_SNGL_NREF: /* 16; NREF: bit 0=0 */
    case SB_DSP_2BIT_OUT_SNGL:      /* 17 */
    case SB_DSP_2BIT_OUT_AUTO:      /* 1F; AUTO: bit 3=1 */
    case SB_DSP_4BIT_OUT_SNGL_NREF: /* 74; 4bit: cmd 0111xx0x */
    case SB_DSP_4BIT_OUT_SNGL:      /* 75 */
    case SB_DSP_3BIT_OUT_SNGL_NREF: /* 76; 3bit: cmd 0111xx1x */
    case SB_DSP_3BIT_OUT_SNGL:      /* 77 */
    case SB_DSP_4BIT_OUT_AUTO:      /* 7D the autoinit variants are with ref byte - is useRef handled correctly then? */
    case SB_DSP_3BIT_OUT_AUTO:      /* 7F */
        vsb.MixerRegs[SB_MIXERREG_IRQ_STATUS] &= ~0x7;
        if ( vsb.dsp_cmd & 8 )
            vsb.Auto = true;
        else {
            vsb.Auto = false;
            vsb.Length = vsb.dsp_in_data[0] | ( vsb.dsp_in_data[1] << 8 );
        }
        vsb.Bits = (vsb.dsp_cmd <= SB_DSP_2BIT_OUT_AUTO) ? 2 : ( vsb.dsp_cmd & 0x2 ) ? 3 : 4;
        vsb.Channels = 1;
        adpcm_state.useRef = ( vsb.dsp_cmd & 1 );
        /* v2.0: scale (=stepsize) is cleared only when useRef changes from 1 to 0! */
        //adpcm_state.scale = 0;
        vsb.Silent = false;
        vsb.Signed = false;
        vsb.Started = true;
        vsb.BytesPlayed = 0;
        dbgprintf(("DSP_DoCommand(%X): ADPCM autoinit=%u, bits=%u, ref=%u, length=0x%X (%u), started\n", vsb.dsp_cmd, vsb.Auto, vsb.Bits, adpcm_state.useRef, vsb.Length, vsb.Length ));
        break;
#endif
    case 0xb0:  case 0xb1:  case 0xb2:  case 0xb3:  case 0xb4:  case 0xb5:  case 0xb6:  case 0xb7:
    case 0xb8:  case 0xb9:  case 0xba:  case 0xbb:  case 0xbc:  case 0xbd:  case 0xbe:  case 0xbf:
    case 0xc0:  case 0xc1:  case 0xc2:  case 0xc3:  case 0xc4:  case 0xc5:  case 0xc6:  case 0xc7:
    case 0xc8:  case 0xc9:  case 0xca:  case 0xcb:  case 0xcc:  case 0xcd:  case 0xce:  case 0xcf:
        SB16_ONLY();
#if 1 /* v1.9 */
        /* cmd bit3=1? ADC - ignore cmd! */
        if ( vsb.dsp_cmd & 8 ) {
            dbgprintf(("DSP_DoCommand(%X): SB16 mode=%X (ADC)\n", vsb.dsp_cmd, vsb.dsp_in_data[0] ));
            break;
        }
#endif
        vsb.MixerRegs[SB_MIXERREG_IRQ_STATUS] &= ~0x7;
        /* bit1=0: nofifo
        /* bit2=1: auto (B4, C4, B6, C6)
         */
        vsb.Auto = ( ( vsb.dsp_cmd & 0x4 ) ? true : false );
        vsb.Bits = ( ( vsb.dsp_cmd & 0x40 ) ? 8 : 16 );
        /* bit 5 of value: 1=stereo */
        vsb.Channels = ( vsb.dsp_in_data[0] & 0x20 ) ? 2 : 1;
        /* bit 4 of value: 1=signed */
        vsb.Signed = ( vsb.dsp_in_data[0] & 0x10 ) ? true : false;
        vsb.Length = vsb.dsp_in_data[1] | ( vsb.dsp_in_data[2] << 8 );
        vsb.Silent = false;
        vsb.Started = true;
        vsb.BytesPlayed = 0;
        dbgprintf(("DSP_DoCommand(%X): SB16 mode=%X, length=%u, started\n", vsb.dsp_cmd, vsb.dsp_in_data[0], vsb.Length ));
        break;
    case SB_DSP_SET_TIMECONST: /* 40 */
        vsb.SampleRate = 0;
        vsb.bTimeConst = vsb.dsp_in_data[0];
        dbgprintf(("DSP_DoCommand(%X): set time constant=%X\n", vsb.dsp_cmd, vsb.bTimeConst ));
        break;
    case SB_DSP_SET_SAMPLERATE: /* 41 - SB16 only; set output sample rate */
    case SB_DSP_SET_SAMPLERATE_I: SB16_ONLY(); /* 42 - SB16 only; set input sample rate */
        vsb.SampleRate = ( vsb.dsp_in_data[0] << 8 ) | vsb.dsp_in_data[1]; /* hibyte first */
        dbgprintf(("DSP_DoCommand(%X): set sample rate=%u\n", vsb.dsp_cmd, vsb.SampleRate ));
        break;
    case SB_DSP_8BIT_DIRECT: /* 10 */
        vsb.DirectBuffer[vsb.DirIdxW++] = vsb.dsp_in_data[0];
#if CMD10NOWAIT
        vsb.bWS = 0;
#endif
        dbgprintf(("DSP_DoCommand(%X): 8Bit Direct mode, data=%X\n", vsb.dsp_cmd, vsb.dsp_in_data[0] ));
        break;
    case SB_DSP_SET_SIZE: /* 48 - set block size for autoinit/highspeed cmds (cmd 91?) */
        vsb.Length = vsb.dsp_in_data[0] | ( vsb.dsp_in_data[1] << 8 );
        dbgprintf(("DSP_DoCommand(%X): set block size for autoinit mode, size=0x%X\n", vsb.dsp_cmd, vsb.dsp_in_data[0] | ( vsb.dsp_in_data[1] << 8 ) ));
        break;
    case SB_DSP_SILENCE_DAC: /* 80 - output silence */
        vsb.MixerRegs[SB_MIXERREG_IRQ_STATUS] &= ~0x7;
        vsb.Length = vsb.dsp_in_data[0] | ( vsb.dsp_in_data[1] << 8 );
        vsb.Channels = 1; /* always mono */
        vsb.Signed = false;
        vsb.Bits = 8;
        vsb.Silent = true;
        vsb.Started = true;
        vsb.BytesPlayed = 0;
        dbgprintf(("DSP_DoCommand(%X): emit silence, length=%u, started\n", vsb.dsp_cmd, vsb.Length ));
        break;
    case 0x0E: /* SB16 "ASP set register" - used by diagnose.exe, expect 2 bytes */
        SB16_ONLY();
        dbgprintf(("DSP_DoCommand(%X): ASP set register, data[0]=%X data[1]=%X\n", vsb.dsp_cmd, vsb.dsp_in_data[0], vsb.dsp_in_data[1] ));
        /* data[0] is index for "ASP register table", data[1] is value of that register; */
#if 0 /* no data is expected to be returned here! */
        DSP_AddData(0);
        dbgprintf(("DSP_DoCommand(%X): databytes=%u\n", vsb.dsp_cmd, vsb.DataBytes ));
#endif
        break;
    case 0x0F: SB16_ONLY(); /* SB16 "ASP get register" - used by diagnose.exe, expect 1 byte */
        dbgprintf(("DSP_DoCommand(%X): ASP get register, byte[0]=%X\n", vsb.dsp_cmd, vsb.dsp_in_data[0] ));
        /* data[0] is index of "ASP register" to read */
        DSP_AddData(0); /* should return ASP register value */
        dbgprintf(("DSP_DoCommand(%X): databytes=%u\n", vsb.dsp_cmd, vsb.DataBytes ));
        break;
#if VMPU
# if SBMIDIUART
    case 0x34: case 0x35: case 0x36: case 0x37:
        dbgprintf(("DSP_DoCommand(%X): enter SBMIDI UART mode\n", vsb.dsp_cmd ));
        vsb.UARTMode = true;
        /* a running DMA op is NOT interrupted by SBMIDI UART mode! */
        //vsb.SavedStarted = vsb.Started;
        //vsb.Started = false;
        break;
# endif
    case 0x38: /* write SB MIDI data ("normal" mode) */
        VMPU_SBMidi_RawWrite( vsb.dsp_in_data[0] );
        break;
        /* todo: support "UART" mode cmds 0x34-0x37; also "read" modes 0x30-0x33?
         * 0x34: polling mode; 0x35: interrupt mode; 0x36:polling with time stamping; 0x37: interrupt with time stamping;
         * polling/interrupt is for reads only.
         * to exit UART mode a reset is required.
         */
#endif
    case SB_DSP_ID: /* E0: supposed to return bitwise NOT of data byte */
        DSP_AddData( vsb.dsp_in_data[0] ^ 0xFF );
        dbgprintf(("DSP_DoCommand(%X): DSP ID, data=%X, databytes=%u\n", vsb.dsp_cmd, vsb.dsp_in_data[0], vsb.DataBytes ));
        break;
    case SB_DSP_GETVER: /* E1 */
        DSP_AddData( vsb.DSPVer >> 8 );
        DSP_AddData( vsb.DSPVer & 0xFF );
        dbgprintf(("DSP_DoCommand(%X): get DSP version, databytes=%u\n", vsb.dsp_cmd, vsb.DataBytes ));
        break;
    case SB_DSP_DMA_ID: /* E2 - undocumented */
        vsb.DMAID_A += vsb.dsp_in_data[0] ^ vsb.DMAID_X;
        vsb.DMAID_X = (vsb.DMAID_X >> 2u) | (vsb.DMAID_X << 6u);
        dbgprintf(("DSP_DoCommand(%X): DMA ID, data=%X\n", vsb.dsp_cmd, vsb.DMAID_A ));
        VDMA_WriteData( GetLowDMA(), vsb.DMAID_A, 0 ); /* write to low dma channel */
        break;
    case SB_DSP_COPYRIGHT: /* E3: supported by DSP v4.x; status v3 unclear */
        strcpy( vsb.DataBuffer, SB_Copyright );
        vsb.DataBytes = sizeof( SB_Copyright );
        dbgprintf(("DSP_DoCommand(%X): Copyright, databytes=%u\n", vsb.dsp_cmd, vsb.DataBytes ));
        break;
    case SB_DSP_WRITE_TESTREG: /* E4 */
        vsb.TestReg = vsb.dsp_in_data[0];
        dbgprintf(("DSP_DoCommand(%X): write testreg, data=%X\n", vsb.dsp_cmd, vsb.TestReg ));
        break;
    case SB_DSP_READ_TESTREG: /* E8 */
        DSP_AddData( vsb.TestReg );
        dbgprintf(("DSP_DoCommand(%X): read testreg, databytes=%u\n", vsb.dsp_cmd, vsb.DataBytes ));
        break;
    case SB_DSP_TRIGGER_IRQ: /* F2 */
        VSB_SetIRQStatus( SB_MIXERREG_IRQ_STAT8BIT );
        dbgprintf(("DSP_DoCommand(%X): trigger IRQ, flags=%X\n", vsb.dsp_cmd, flags ));
        /* there are games that emit this DSP cmd, but don't expect that the IRQ is triggered
         * instantly. They won't detect the SB if CF_INSTANTIRQ is set.
         */
        if ( gvars.compatflags & CF_INSTANTIRQ )
            VIRQ_WaitForSndIrq();
        break;
    case SB_DSP_TRIGGER_IRQ16: /* F3 - SB16 only */
        VSB_SetIRQStatus( SB_MIXERREG_IRQ_STAT16BIT );
        dbgprintf(("DSP_DoCommand(%X): trigger IRQ16, flags=%X\n", vsb.dsp_cmd, flags ));
        if ( gvars.compatflags & CF_INSTANTIRQ )
            VIRQ_WaitForSndIrq();
        break;
    case SB_DSP_STATUS: /* FB - SB16 only */
        DSP_AddData( vsb.Started ? (( vsb.Bits <= 8 ? 1 : 4 ) ) : 0 );
        dbgprintf(("DSP_DoCommand(%X): get status, databytes=%u\n", vsb.dsp_cmd, vsb.DataBytes ));
        break;
    case SB_DSP_DSP_AUX_STATUS: /* FC - SB16 only */
        /* aux status:
         b1: DAC/ADC DMA
         b2: Autoinit 8-bit
         b4: Autoinit 16-bit
         */
        DSP_AddData( (vsb.Bits > 8 ? (vsb.Auto << 4) : 0) | (vsb.Auto << 2) | (vsb.Started << 1) );
        dbgprintf(("DSP_DoCommand(%X): get aux status, databytes=%u\n", vsb.dsp_cmd, vsb.DataBytes ));
        break;
    case SB_DSP_DSP_CMD_STATUS: /* FD - SB16 only; added in v1.9 */
        DSP_AddData( vsb.last_dsp_cmd );
        dbgprintf(("DSP_DoCommand(%X): get cmd status, databytes=%u\n", vsb.dsp_cmd, vsb.DataBytes ));
        break;
#if 0
    case 0x04: 
        if ( vsb.DSPVer >= 0x400 ) {/* SB16? */
            dbgprintf(("DSP_DoCommand(%X): ASP init\n", vsb.dsp_cmd ));
            ; /* ASP init */
        } else {
            dbgprintf(("DSP_DoCommand(%X)\n", vsb.dsp_cmd ));
            /* SB,SB2,SPPro: supposed to return a byte */
            DSP_AddData( vsb.DSPVer >= 0x300 ? 0x7b : vsb.DSPVer >= 0x201 ? 0x00 : 0xff );
        }
#endif
    case 0x05: /* SB16 ASP cmd */
        dbgprintf(("DSP_DoCommand(%X): ASP cmd\n", vsb.dsp_cmd ));
        break;
    default:
        dbgprintf(("DSP_DoCommand(%X): unhandled cmd\n", vsb.dsp_cmd ));
        return; /* don't update last_dsp_cmd */
    }
    vsb.last_dsp_cmd = vsb.dsp_cmd;
    return;
}

/* read port 02xA */

static uint8_t DSP_Read0A( void )
/////////////////////////////////
{
    if ( vsb.DataBytes ) {
        uint8_t rc;
        rc = vsb.DataBuffer[0];
        vsb.DataBytes--;
        if (vsb.DataBytes) memcpy( vsb.DataBuffer, &vsb.DataBuffer[1], vsb.DataBytes );
        return( rc );
    }
    dbgprintf(("DSP_Read0A: read buffer empty, returning %X\n", vsb.DataBuffer[0] ));
    return vsb.DataBuffer[0];
}

/* read port 02xC
 * bit 7=0 means DSP is ready to receive cmd/data
 */

static uint8_t DSP_Read0C( void )
/////////////////////////////////
{
    /* v1.9: cmd port status will be returned as busy "every now and then" */
    vsb.bWS++;
    return ((vsb.bWS & CMDPORTMASK) == 0 ) ? 0xff : 0x7f;
}

/* read status register 02xE;
 * 8-bit ack
 */

static uint8_t DSP_Read0E( void )
/////////////////////////////////
{
    vsb.MixerRegs[SB_MIXERREG_IRQ_STATUS] &= ~SB_MIXERREG_IRQ_STAT8BIT;

    /* bit 7=1 of port 0x0E indicates data available at port 0x0A */
    return (vsb.DataBytes ? 0xff : 0x7f);
}

/* read port 02xF;
 * 16-bit int ack
 */

static uint8_t DSP_Read0F( void )
/////////////////////////////////
{
    //dbgprintf(("DSP_INT16ACK\n"));
    vsb.MixerRegs[SB_MIXERREG_IRQ_STATUS] &= ~SB_MIXERREG_IRQ_STAT16BIT;
    return 0xFF;
}

uint8_t VSB_GetIRQ()
////////////////////
{
    if( !( vsb.MixerRegs[SB_MIXERREG_INT_SETUP] & 0xF ) )
        return 0xFF;
    return VSB_IRQMap[BSF(vsb.MixerRegs[SB_MIXERREG_INT_SETUP])];
}

/* get current DMA channel
 * v2.1: mixer register DMA setup ( 0x81 ) is now writeable;
 */

int VSB_GetDMA()
////////////////
{
#if SB16
    if ( vsb.Bits > 8 )
        if( vsb.MixerRegs[SB_MIXERREG_DMA_SETUP] & 0xE0 )
            return( BSF(vsb.MixerRegs[SB_MIXERREG_DMA_SETUP] & 0xE0 ) );
#endif
    if( vsb.MixerRegs[SB_MIXERREG_DMA_SETUP] )
        return( BSF(vsb.MixerRegs[SB_MIXERREG_DMA_SETUP] ) );
    return 1; /* v2.1: return channel 1 if none is set in mixer */
}

/* check if a DSP sound cmd is active;
 * this is either a DSP DMA cmd with the DMA channel unmasked
 * or the "emit silence" DSP cmd.
 */

int VSB_Running()
/////////////////
{
    /* v2.0: check if DMA channel is masked */
    if ( (!vsb.Silent) && VDMA_IsMasked( VSB_GetDMA() ) )
        return 0;
    return vsb.Started;
}

int VSB_IsSilent()
/////////////////
{
    return vsb.Silent;
}

void VSB_Stop()
///////////////
{
    vsb.Started = false;
    vsb.HighSpeed = false;
    /* v1.8: no need to reset position */
    //vsb.BytesPlayed = 0;
}

#if 0
int VSB_GetDACSpeaker()
///////////////////////
{
    return vsb.DACSpeaker;
}
#endif

unsigned int VSB_GetBits()
//////////////////////////
{
    return vsb.Bits;
}

int VSB_IsSigned()
//////////////////
{
    return vsb.Signed;
}

int VSB_GetChannels()
/////////////////////
{
    return vsb.Channels;
}

int VSB_GetSampleRate()
///////////////////////
{
    if ( !vsb.SampleRate ) {
        vsb.SampleRate = CalcSampleRate( vsb.bTimeConst );
        dbgprintf(("VSB_GetSampleRate()=%u (time const=%X)\n", vsb.SampleRate, vsb.bTimeConst ));
    }
    return vsb.SampleRate;
}

int VSB_IsAuto()
////////////////
{
    return vsb.Auto;
}

/* for ADPCM, the length is always in bytes! for 16-bit, the length is in samples!
 * 2 >> 4 = 0
 * 3 >> 4 = 0
 * 4 >> 4 = 0
 * 8 >> 4 = 0
 * 16 >> 4 = 1
 */
static inline uint32_t GetBuffSizeBytes( void )
///////////////////////////////////////////////
{
    return((vsb.Length + 1) << (vsb.Bits >> 4));
}

/* v2.0: returns remaining size of sample buffer in bytes */

uint32_t VSB_GetBuffSpace( void )
/////////////////////////////////
{
    return( GetBuffSizeBytes() - vsb.BytesPlayed );
}

/* v2.0: reduce remaining buffer space (and set IRQ status if space becomes <= 0);
 */

void VSB_ReduceBuffSpace( uint32_t bytes )
//////////////////////////////////////////
{
    vsb.BytesPlayed += bytes;
    /* remaining space <= 0? */
    if( vsb.BytesPlayed >= GetBuffSizeBytes() )
        VSB_SetIRQStatus( ( vsb.Bits <= 8 ) ? SB_MIXERREG_IRQ_STAT8BIT : SB_MIXERREG_IRQ_STAT16BIT );
    return;
}

/* v2.0: called only if vsb.Auto is set */

void VSB_ResetBuffSpace( void )
///////////////////////////////
{
    vsb.BytesPlayed = 0;
#if ADPCM
    if ( vsb.Bits < 8 )
        adpcm_state.useRef = 1; /* v2.0: ADPCM autoinit always expects a ref byte! */
#endif
    return;
}

int VSB_GetIRQStatus( void )
////////////////////////////
{
    /* Probably should also check the VPIC mask flags? */
    //if ( VPIC_Acc( 0x21, 0, 0 ) & (1 << vsb.Irq ) )
    //    return 0;
    return( vsb.MixerRegs[SB_MIXERREG_IRQ_STATUS] & ( SB_MIXERREG_IRQ_STAT8BIT | SB_MIXERREG_IRQ_STAT16BIT ) );
}

/* v1.9: rewritten, now using a read and a write index
 */

int VSB_ReadDirectSamples( uint8_t *pBuffer )
/////////////////////////////////////////////
{
    int rc;
    uint8_t tmp = vsb.DirIdxW; /* the write pointer is volatile, may change */
    if ( tmp == vsb.DirIdxR )
        return 0;

    rc = ( tmp > vsb.DirIdxR ? tmp : VSB_DIRECTBUFFER_SIZE ) - vsb.DirIdxR;
#if CMD10LASTSMPL
    *pBuffer++ = vsb.DirLastSmpl;
#endif
    memcpy( pBuffer, &vsb.DirectBuffer[vsb.DirIdxR], rc );
    if ( tmp && tmp < vsb.DirIdxR ) {
        memcpy( pBuffer + rc, vsb.DirectBuffer, tmp );
        rc += tmp;
    }
#if CMD10LASTSMPL
    vsb.DirLastSmpl = *(pBuffer+rc-1);
    rc++; /* seems to reduce noise a bit */
#endif
    vsb.DirIdxR = tmp;
    return rc;
}

uint8_t VSB_GetMixerReg(uint8_t index)
//////////////////////////////////////
{
    return vsb.MixerRegs[index];
}

static uint8_t DSP_Acc04( uint16_t port, uint8_t val, uint16_t flags )
//////////////////////////////////////////////////////////////////////
{
    return (flags & TRAPF_OUT) ? (VSB_Mixer_SetIndex( val ), val) : 0xff;
}
static uint8_t DSP_Acc05( uint16_t port, uint8_t val, uint16_t flags )
//////////////////////////////////////////////////////////////////////
{
    return (flags & TRAPF_OUT) ? (VSB_Mixer_Write( val ), val) : VSB_Mixer_Read();
}
static uint8_t DSP_Acc06( uint16_t port, uint8_t val, uint16_t flags )
//////////////////////////////////////////////////////////////////////
{
    return (flags & TRAPF_OUT) ? (DSP_Reset( val ), val) : 0xff;
}

/* read/write DSP "read data"
 * port offset 0Ah
 * data is available if "read status" bit 7=1
 */

static uint8_t DSP_Acc0A( uint16_t port, uint8_t val, uint16_t flags )
//////////////////////////////////////////////////////////////////////
{
    return (flags & TRAPF_OUT) ? val : DSP_Read0A();
}

/* read/write DSP "write data or command"
 * port offset 0Ch
 */

static uint8_t DSP_Acc0C( uint16_t port, uint8_t val, uint16_t flags )
//////////////////////////////////////////////////////////////////////
{
    return (flags & TRAPF_OUT) ? (DSP_Write0C( val, flags ), val) : DSP_Read0C();
}

/* read/write DSP "read status"
 * port offset 0Eh
 * data is available if read status bit 7=1
 * a read also works as 8-bit "IRQ ack"
 */
static uint8_t DSP_Acc0E( uint16_t port, uint8_t val, uint16_t flags )
//////////////////////////////////////////////////////////////////////
{
    return (flags & TRAPF_OUT) ? val : DSP_Read0E();
}
static uint8_t DSP_Acc0F( uint16_t port, uint8_t val, uint16_t flags )
//////////////////////////////////////////////////////////////////////
{
    return (flags & TRAPF_OUT) ? val : DSP_Read0F();
}

static PORT_TRAP_HANDLER SB_ph[] = {
	VOPL3_388, VOPL3_389, VOPL3_38A, VOPL3_38B, /* 0x220-0x223 */
	DSP_Acc04, DSP_Acc05,						/* 0x224-0x225 */
	DSP_Acc06,                                  /* 0x226 */
	VOPL3_388, VOPL3_389,                       /* 0x228, 0x229 */
	DSP_Acc0A, DSP_Acc0C,                       /* 0x22a, 0x22c */
	DSP_Acc0E, DSP_Acc0F,                       /* 0x22e, 0x22f */
};

void VSB_Init(int addr, int irq, int ldma, int hdma, int type, void *hAU )
//////////////////////////////////////////////////////////////////////////
{
    //unsigned int portmap = 0xd77f; /* 0x220-0x223 0x224-0x226 0x228-0x22a 0x22c 0x22e-0x22f */
    vsb.Irq = irq;
    /* v2.1: dma channels are set in mixer register 0x81 only */
    //vsb.Dma8 = ldma;
    //vsb.Dma16 = hdma;
    vsb.DSPVer = VSB_DSPVersion[type];
    vsb.hAU = hAU;
    if ( vsb.DSPVer >= 0x400 ) {
        vsb.MixerMax = SB_MIXERREG_MAX16; /* CT1745 */
        switch ( vsb.DSPVer & 0xFF ) {
        case 0x5: vsb.MixerRegs[SB_MIXERREG_IRQ_STATUS] |= 0x20; break;
        case 0x12: vsb.MixerRegs[SB_MIXERREG_IRQ_STATUS] |= 0x80; break;
        default: vsb.MixerRegs[SB_MIXERREG_IRQ_STATUS] |= 0x10;
        }
    } else if ( vsb.DSPVer >= 0x300 )
        vsb.MixerMax = SB_MIXERREG_MAXPRO; /* CT1345 */
    else
        vsb.MixerMax = SB_MIXERREG_MAXV2; /* CT1335 ( SB 2 with CD ) */
    /* mixer regs INT_SETUP/DMA_SETUP must be initialized no matter what SB type has been set */
    vsb.MixerRegs[SB_MIXERREG_INT_SETUP] = 0xF0 | (1 << FindItem(VSB_IRQMap, countof(VSB_IRQMap), vsb.Irq));
#if SB16
    vsb.MixerRegs[SB_MIXERREG_DMA_SETUP] = ( (1 << ldma) | (( hdma >= 4 ) ? (1 << hdma) : 0)) & 0xEB;
#else
    vsb.MixerRegs[SB_MIXERREG_DMA_SETUP] = (1 << ldma) & 0xB;
#endif

    VDMA_PortTrap( ldma, hdma );

    if ( !gvars.opl3 ) {
        /* to disable opl3 remove ports 0x220-0x223 and 0x228-0x229;
         * the port handler array is compressed, so handlers for 0x228-0x229
         * have to be removed.
         */
        memcpy( &SB_ph[7], &SB_ph[9], 4 * sizeof( PORT_TRAP_HANDLER ));
        PTRAP_AddRange( addr, 0xd470, &SB_ph[4] );
    } else
        PTRAP_AddRange( addr, 0xd77f, SB_ph );

    VSB_Mixer_SetIndex( SB_MIXERREG_RESET );
    VSB_Mixer_Write( 1 );
    dbgprintf(("VSB_Init: dsp ver=%X, Irq=%u, lDma=%u, hDma=%d\n", vsb.DSPVer, vsb.Irq, ldma, hdma));
    return;
}
