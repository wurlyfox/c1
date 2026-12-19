/*
 * psx seq/vab conversion
 */
#include "util.h"
#include "formats/psx.h"
#include "formats/smf.h"
#include "formats/sf2.h"

static inline int _setnc(char *dst, char *src, int slen) {
  int i;

  for (i=0;i<slen;i++)
    *(dst++) = *(src++);
  if (slen % 2) { /* str must be uint16_t aligned */
    *(dst++) = 0; /* pad with additional null term */
    ++slen;
  }
  return slen;
}

static inline void _padnc(char *dst, char *src, int dlen, int slen) {
  int i;

  for (i=0;i<slen;i++)
    *(dst++) = *(src++);
  for (;i<dlen;i++)
    *(dst++) = 0;
}

static inline void zeromem(void *dst, int size) {
  uint8_t *b;
  int i;

  b = (uint8_t*)dst;
  for (i=0;i<size;i++)
    *(b++) = 0;
}

#define setnc(d,s) _setnc(d,s,sizeof(s))
#define padnc(d,s) _padnc(d,s,sizeof(d),sizeof(s))

#define Next(g,t,d) \
d = (t*)g; \
g += sizeof(t)

size_t ADPCMToPCM16(uint8_t *adpcm, size_t size, uint8_t *pcm,
                    int *loop) {
  const int f0[16] ={ 0,60,115, 98,122,0,0,0,0,0,0,0,0,0,0,0 };
  const int f1[16] ={ 0, 0,-52,-55,-60,0,0,0,0,0,0,0,0,0,0,0 };
  VagLine *line;
  double s0, s1, tmp;
  int16_t *ld;
  uint8_t *start;
  int i, j, ended;

  start = pcm;
  s0 = 0; s1 = 0;
  ended = 0;
  if (loop) { *loop = -1; }
  for (i=0;i<(int)(size/sizeof(VagLine));i++) {
    Next(adpcm, VagLine, line);
    if ((line->flags & 4) && loop)
      *loop = (int)(pcm - start);
    for (j=0;j<14;j++) {
      Next(pcm, int16_t, ld);
      tmp = s0*(double)f0[line->predict]+s1*(double)f1[line->predict];
      *ld=((int16_t)(line->data[j].adl<<12))>>line->factor;
      s1 = s0;
      s0 = (double)(*ld)+(tmp/64);
      *ld=(int16_t)s0;
      Next(pcm, int16_t, ld);
      tmp = s0*(double)f0[line->predict]+s1*(double)f1[line->predict];
      *ld=((int16_t)(line->data[j].adh<<12))>>line->factor;
      s1 = s0;
      s0 = (double)(*ld)+(tmp/64);
      *ld=(int16_t)s0;
    }
    if (line->flags & 1) {
      ended = 1;
      if (!(line->flags & 2) && loop)
        *loop = -1; 
      break;
    }
  }
  if (!ended && loop) { *loop = -1; }
  size = pcm - start;
  return size;
}

#define MB(d,i) ((d)&(255<<((i)*8)))
#define SB(d,a,b) ((MB(d,a)<<(b*8))|(MB(d,a+b)>>(b*8)))
#define SwapEndian(d,f) \
(sizeof(f)==2?SB(d,0,1): \
 sizeof(f)==4?(SB(d,0,3)|SB(d,1,1)): \
 d)

#define SeqNext(s,t,d) Next(s,t,d)
#define MidNext(m,t,d) Next(m,t,d)

size_t SeqToMid(uint8_t *seq, uint8_t *mid, size_t *seq_size) {
  MThd *mthd; SThd *sthd;
  MTrk *mtrk;
  MMev *mmev; SMev *smev;
  MEvt *mevt; SEvt *sevt;
  MEvr *mevr; SEvr *sevr;
  MMed m;
  size_t size;
  int i, type, length, dcount;
 
  type = 7;
  SeqNext(seq, SThd, sthd);
  MidNext(mid, MThd, mthd);
  set4c(mthd->type, "MThd");
  mthd->length = SwapEndian(6, mthd->length);
  mthd->format = SwapEndian(0, mthd->format);
  mthd->tracks = SwapEndian(1, mthd->tracks); /* single track */
  mthd->tpqn = sthd->tpqn;
  MidNext(mid, MTrk, mtrk);
  set4c(mtrk->type, "MTrk");
  MidNext(mid, MMev, mmev);
  mmev->hdr = SwapEndian(MMEV_HDR_SET_TEMPO, mmev->hdr);
  mmev->length = SwapEndian(sizeof(MTmp), mmev->length);
  mmev->delta_time = 0;
  MidNext(mid, MTmp, m.tmp);
  set3b(*m.tmp, sthd->init_tempo);
  MidNext(mid, MMev, mmev);
  mmev->hdr = SwapEndian(MMEV_HDR_TIME_SIGNATURE, mmev->hdr);
  mmev->length = SwapEndian(sizeof(MTsg), mmev->length);
  mmev->delta_time = 0;
  MidNext(mid, MTsg, m.tsg);
  m.tsg->num = sthd->tsg_num;
  m.tsg->denom = sthd->tsg_denom;
  m.tsg->cpt = 24;
  m.tsg->npc = 8;
  length = 0;
  while (1) { 
    if (seq[0]==0 && seq[1]==0 && seq[2]==0xFF && seq[3]==0x2F) {
      seq++;
    }
    dcount = 1;
    while (*seq & 0x80) {
      if (++dcount > 4) { return 0; }
      *(mid++) = *(seq++);
    }
    SeqNext(seq, SEvt, sevt);
    if (!sevt->has_status && type < 7) {
      sevr = (SEvr*)sevt;
      MidNext(mid, MEvr, mevr);
      *mevr = *((MEvr*)sevr);
      length = (type != 4 && type != 5) ? 2: 1;
      --seq;
    }
    else if (sevt->has_status && sevt->type < 7) {
      type = sevt->type;
      MidNext(mid, MEvt, mevt);
      *mevt = *((MEvt*)sevt);
      length = (type != 4 && type != 5) ? 2: 1;
    }
    else if (sevt->status == 0xFF) {
      smev = (SMev*)sevt;
      ++seq;
      MidNext(mid, MMev, mmev);
      switch (smev->type) {
      case 0x2F:
        length = 0;
        break;
      case 0x51:
        length = sizeof(MTmp);
        break;
      case 0x54:
        length = 5;
        break;
      case 0x58:
        length = sizeof(MTsg);
        break;
      case 0x59:
        length = sizeof(MKsg);
        break;
      default:
        return 0;
      }
      mmev->delta_time = smev->delta_time;
      mmev->hdr = smev->hdr;
      mmev->length = length;
      if (smev->type == 0x2F) { break; }
    }
    else { return 0; }
    /* copy data */
    for (i=0;i<length;i++)
      *(mid++) = *(seq++);
  }
  
  length = mid - mtrk->data;
  mtrk->length = SwapEndian(length, mtrk->length);
  size = mid - (uint8_t*)mthd;
  if (seq_size)
    *seq_size = (size_t)(seq - (uint8_t*)sthd) + 1;
  return size;
}

#define Sf2Next(s,t,d) Next(s,t,d)

#define Sf2NextCc(s,c,t,n) \
Sf2Next(s,CK,c); \
set4c(c->ckID,t); \
set4c((char*)s,n); \
s += sizeof(char)*4; 

#define Sf2NextCk(s,c,n) \
Sf2Next(s,CK,c); \
set4c(c->ckID,n)

#define Sf2NextCd(s,c,n,t,d) \
Sf2NextCk(s,c,n); \
c->ckSize = sizeof(t); \
Sf2Next(s,t,d)

#define Sf2NextCs(s,c,n,a) \
Sf2NextCk(s,c,n); \
c->ckSize = setnc((char*)s,a); \
s += c->ckSize

#define VabNext(v,t,d) Next(v,t,d)

typedef struct {
  ProgAtr *atr;
  VagAtr *vagatr[16];
  VagBody *waves[16];
} VabProg;

extern double log10(double x);
extern double log2(double x);
extern double pow(double x, double y);

static int VabAttenuation(int master, int program, int tone, double atten) {
  double gain;
  
  /* multiply volumes (converted from fixed to floating point) */
  gain = (double)master * program * tone / (127.0 * 127.0 * 127.0);
  if (gain <= 0.0) return 1440;
  /* SF2 attenuation is in centibels; 
     convert to centibels and apply input attenuation;
     limit to 1440 centibels */
  gain = (-200.0 * log10(gain)) / atten;
  if (gain > 1440.0) 
    gain = 1440.0;
  /* return rounded integer quantity */
  return (int)(gain + 0.5);
}

static int VabRate(int rate, double time_scale, int increasing) {
  double step, seconds;
  
  /* https://psx-spx.consoledev.net/soundprocessingunitspu/#envelope-operation-depending-on-shiftstepmodedirection 
     format of rate is: hhhhhss; s = step, h = shift;
     convert the rate to a step value in terms of
     of units/sample, where 1 unit = 32768 */
  step = (double)(7-(rate&3)+(!increasing))*pow(2.0,11-(rate>>2));
  /* convert the step value to seconds
     44100.0 samples/s * S units/sample = 44100*S units/s =>
     1 unit / (44100.0 * S) units/s = 
     (32768.0 / (44100.0 * S)) seconds */
  seconds = 32768.0 / (44100.0 * step);
  seconds *= time_scale;
  /* convert seconds to timecents;
     limit between -6 2/3 octaves to +10 octaves relative to 1 second */
  return (int)limit(1200.0*log2(seconds), -12000, 8000);
} 

size_t VabToSf2(uint8_t *vab, uint8_t *sf2) {
  VabProg *prog, progs[128];
  VagBody *wave;
  VagAtr *atr;
  VabA *va; VabB *vb;
  CK *ck0, *ck1, *ck2;
  iRC irc; hRC hrc;
  sfPresetBag *pbags[128], *tpbag;
  sfInst *insts[128], *tinst;
  sfInstBag *ibags[128][17], *tibag;
  size_t size, pcm_size;
  uint32_t wave_offs;
  uint8_t *waves[255], *wave_ends[255];
  uint32_t loop_starts[255], loop_ends[255];
  int vag, loop;
  int i, j, prog_count, zone_count;

  va = (VabA*)vab;
  vb = (VabB*)&va->vagatrs[va->hdr.ps];
  wave_offs = 0;
  for (i=0;i<va->hdr.vs;i++) {
    waves[i] = &vb->body[wave_offs];
    wave_offs += vb->wave_sizes[i] << 3;
  }
  prog_count = 0;
  for (i=0;i<128;i++) { 
    prog = &progs[i];
    prog->atr = &va->atrs[i];
    if (prog->atr->tones == 0) { continue; }
    for (j=0;j<prog->atr->tones;j++) {
      prog->vagatr[j] = &va->vagatrs[prog_count][j];
      prog->waves[j] = 0;
      vag = prog->vagatr[j]->vag;
      if (vag > 0 && vag <= va->hdr.vs)
        prog->waves[j] = waves[vag-1];
    }
    ++prog_count;
  }
  Sf2NextCc(sf2, ck0, "RIFF", "sfbk");
  Sf2NextCc(sf2, ck1, "LIST", "INFO");
  Sf2NextCd(sf2, ck2, "ifil", sfVersionTag, irc.ifil);
  irc.ifil->wMajor = 2;
  irc.ifil->wMinor = 8; /* 2.08 */
  Sf2NextCs(sf2, ck2, "isng", "EMU8080");
  Sf2NextCs(sf2, ck2, "INAM", "General MIDI");
  ck1->ckSize = (sf2 - (uint8_t*)ck1) - 8;
  Sf2NextCc(sf2, ck1, "LIST", "sdta");
  Sf2NextCk(sf2, ck2, "smpl");
  for (i=0;i<va->hdr.vs;i++) {
    wave = waves[i];
    waves[i] = sf2;
    pcm_size = ADPCMToPCM16(wave, vb->wave_sizes[i]<<3, sf2, &loop);
    loop_starts[i] = loop >= 0 ? loop / sizeof(int16_t) : 0;
    loop_ends[i] = loop >= 0 ? pcm_size / sizeof(int16_t) : 0;
    sf2 += pcm_size;
    wave_ends[i] = sf2;
    zeromem(sf2, 46 * sizeof(int16_t));
    sf2 += 46 * sizeof(int16_t);
  }
  ck2->ckSize = (sf2 - (uint8_t*)ck2) - 8;
  ck1->ckSize = (sf2 - (uint8_t*)ck1) - 8;
  Sf2NextCc(sf2, ck1, "LIST", "pdta");
  Sf2NextCk(sf2, ck2, "phdr");
  prog_count = 0;
  for (i=0;i<128;i++) {
    prog = &progs[i];
    prog->atr = &va->atrs[i];
    if (prog->atr->tones == 0) { continue; }
    Sf2Next(sf2, sfPresetHeader, hrc.phdr);
    padnc(hrc.phdr->achPresetName, "preset");
    hrc.phdr->achPresetName[6] = '0'+(i/100);
    hrc.phdr->achPresetName[7] = '0'+((i/10)%10);
    hrc.phdr->achPresetName[8] = '0'+(i%10);
    hrc.phdr->wPreset = i;
    hrc.phdr->wBank = 0;
    hrc.phdr->wPresetBagNdx = prog_count;
    hrc.phdr->dwLibrary = 0;
    hrc.phdr->dwGenre = 0;
    hrc.phdr->dwMorphology = 0;
    ++prog_count;
  }
  Sf2Next(sf2, sfPresetHeader, hrc.phdr);
  hrc.phdr->wPreset = -1;
  hrc.phdr->wBank = -1;
  hrc.phdr->wPresetBagNdx = prog_count;
  ck2->ckSize = (sf2 - (uint8_t*)ck2) - 8;
  Sf2NextCk(sf2, ck2, "pbag");
  for (i=0;i<128;i++) {
    prog = &progs[i];
    if (prog->atr->tones == 0) { continue; }
    Sf2Next(sf2, sfPresetBag, hrc.pbag);
    pbags[i] = hrc.pbag;
  }
  Sf2Next(sf2, sfPresetBag, hrc.pbag);
  tpbag = hrc.pbag;
  ck2->ckSize = (sf2 - (uint8_t*)ck2) - 8;
  Sf2NextCk(sf2, ck2, "pmod");
  Sf2Next(sf2, sfModList, hrc.pmod);
  *((uint16_t*)hrc.pmod) = 0;
  ck2->ckSize = (sf2 - (uint8_t*)ck2) - 8;
  Sf2NextCk(sf2, ck2, "pgen");
  prog_count = 0;
  for (i=0;i<128;i++) {
    prog = &progs[i];
    if (prog->atr->tones == 0) { continue; }
    pbags[i]->wModNdx = 0;
    pbags[i]->wGenNdx = ((sf2 - (uint8_t*)ck2) - 8) / sizeof(sfGenList);
    Sf2Next(sf2, sfGenList, hrc.pgen);
    hrc.pgen->sfGenOper = instrument;
    hrc.pgen->genAmount.shAmount = prog_count; /* instr idx */
    ++prog_count;
  }
  tpbag->wModNdx = 0;
  tpbag->wGenNdx = ((sf2 - (uint8_t*)ck2) - 8) / sizeof(sfGenList);
  Sf2Next(sf2, sfGenList, hrc.pgen);  
  *((uint16_t*)hrc.pgen) = 0; 
  ck2->ckSize = (sf2 - (uint8_t*)ck2) - 8;
  Sf2NextCk(sf2, ck2, "inst");
  prog_count = 0;
  for (i=0;i<128;i++) {
    prog = &progs[i];
    if (prog->atr->tones == 0) { continue; }
    Sf2Next(sf2, sfInst, hrc.inst);
    padnc(hrc.inst->achInstName, "inst");
    hrc.inst->achInstName[4] = '0'+(i/100);
    hrc.inst->achInstName[5] = '0'+((i/10)%10);
    hrc.inst->achInstName[6] = '0'+(i%10);
    insts[i] = hrc.inst;
    ++prog_count;
  }
  Sf2Next(sf2, sfInst, hrc.inst);
  zeromem(hrc.inst, sizeof(sfInst));
  tinst = hrc.inst;
  ck2->ckSize = (sf2 - (uint8_t*)ck2) - 8;
  zone_count = 0;
  Sf2NextCk(sf2, ck2, "ibag");
  for (i=0;i<128;i++) {
    prog = &progs[i];
    if (prog->atr->tones == 0) { continue; }
    insts[i]->wInstBagNdx = zone_count;
    for (j=0;j<prog->atr->tones;j++) {
      Sf2Next(sf2, sfInstBag, hrc.ibag);
      ibags[i][j] = hrc.ibag;
      ++zone_count;
    }
  }
  tinst->wInstBagNdx = zone_count;
  Sf2Next(sf2, sfInstBag, hrc.ibag);
  tibag = hrc.ibag;
  ck2->ckSize = (sf2 - (uint8_t*)ck2) - 8;
  Sf2NextCk(sf2, ck2, "imod");
  for (i=0;i<128;i++) {
    prog = &progs[i];
    if (prog->atr->tones == 0) { continue; }
    for (j=0;j<prog->atr->tones;j++) {
      atr = prog->vagatr[j];
      ibags[i][j]->wInstModNdx = ((sf2 - (uint8_t*)ck2) - 8) / sizeof(sfInstModList);
      /* set multipliers for CCs that affect amplitude */
      Sf2Next(sf2, sfInstModList, hrc.imod);
      zeromem(hrc.imod, sizeof(sfInstModList));
      setsfm(hrc.imod->sfModSrcOper, noteOnVel, 0, 1, 0, concave);
      hrc.imod->sfModDestOper = initialAttenuation;
      hrc.imod->modAmount = 480;
      Sf2Next(sf2, sfInstModList, hrc.imod);
      zeromem(hrc.imod, sizeof(sfInstModList));
      setsfm(hrc.imod->sfModSrcOper, 7, 1, 1, 0, concave);
      hrc.imod->sfModDestOper = initialAttenuation;
      hrc.imod->modAmount = 480;
      Sf2Next(sf2, sfInstModList, hrc.imod);
      zeromem(hrc.imod, sizeof(sfInstModList));
      setsfm(hrc.imod->sfModSrcOper, 11, 1, 1, 0, concave);
      hrc.imod->sfModDestOper = initialAttenuation;
      hrc.imod->modAmount = 480;
      /* override FluidSynth's default wiring of velocity to filter cutoff */
      Sf2Next(sf2, sfInstModList, hrc.imod);
      zeromem(hrc.imod, sizeof(sfInstModList));
      setsfm(hrc.imod->sfModSrcOper, noteOnVel, 0, 1, 0, linear);
      setsfm(hrc.imod->sfModAmtSrcOper, noteOnVel, 0, 0, 0, _switch);
      hrc.imod->sfModDestOper = initialFilterFc;
      /* pbmin 0-127, 127=1 octave
         1 = 12/127 semitone
         (pbmin*12)/127 = semitones
         (((pbmin*12)%127)*100)/127) = cents */
      // Sf2Next(sf2, sfInstModList, hrc.imod);
      // setsfm(hrc.imod->sfModSrcOper, pitchWheel, 0, 1, 0, linear); /* - unipolar */
      // hrc.imod->sfModDestOper = coarseTune;
      // hrc.imod->modAmount = (atr->pbmin*12)/127; /* semitones */
      // setsfm(hrc.imod->sfModAmtSrcOper, pitchWheelSens, 0, 0, 0, linear);
      // hrc.imod->sfModTransOper = linear;
      // Sf2Next(sf2, sfInstModList, hrc.imod);
      // setsfm(hrc.imod->sfModSrcOper, pitchWheel, 0, 1, 0, linear); /* - unipolar */
      // hrc.imod->sfModDestOper = fineTune;
      // hrc.imod->modAmount = (((atr->pbmin*12)%127)*100)/127; /* cents */
      // setsfm(hrc.imod->sfModAmtSrcOper, pitchWheelSens, 0, 0, 0, linear);
      // hrc.imod->sfModTransOper = linear;
      // Sf2Next(sf2, sfInstModList, hrc.imod);
      // setsfm(hrc.imod->sfModSrcOper, pitchWheel, 0, 0, 0, linear); /* + unipolar */
      // hrc.imod->sfModDestOper = coarseTune;
      // hrc.imod->modAmount = (atr->pbmax*12)/127; /* semitones */
      // setsfm(hrc.imod->sfModAmtSrcOper, pitchWheelSens, 0, 0, 0, linear);
      // hrc.imod->sfModTransOper = linear;
      // Sf2Next(sf2, sfInstModList, hrc.imod);
      // setsfm(hrc.imod->sfModSrcOper, pitchWheel, 0, 0, 0, linear); /* + unipolar */
      // hrc.imod->sfModDestOper = fineTune;
      // hrc.imod->modAmount = (((atr->pbmax*12)%127)*100)/127; /* cents */
      // setsfm(hrc.imod->sfModAmtSrcOper, pitchWheelSens, 0, 0, 0, linear);
      // hrc.imod->sfModTransOper = linear;
    }
  }
  tibag->wInstModNdx = ((sf2 - (uint8_t*)ck2) - 8) / sizeof(sfInstModList);
  Sf2Next(sf2, sfInstModList, hrc.imod);
  zeromem(hrc.imod, sizeof(sfInstModList));
  ck2->ckSize = (sf2 - (uint8_t*)ck2) - 8;
  Sf2NextCk(sf2, ck2, "igen");
  for (i=0;i<128;i++) {
    prog = &progs[i];
    for (j=0;j<prog->atr->tones;j++) {
      atr = prog->vagatr[j];
      ibags[i][j]->wInstGenNdx = ((sf2 - (uint8_t*)ck2) - 8) / sizeof(sfInstGenList);
      Sf2Next(sf2, sfInstGenList, hrc.igen);
      hrc.igen->sfGenOper = keyRange;
      hrc.igen->genAmount.ranges.byLo = atr->min;
      hrc.igen->genAmount.ranges.byHi = atr->max;
      if (!va->hdr.mvol || !prog->atr->mvol || !atr->vol) {
        Sf2Next(sf2, sfInstGenList, hrc.igen);
        hrc.igen->sfGenOper = velRange;
        hrc.igen->genAmount.ranges.byLo = 0;
        hrc.igen->genAmount.ranges.byHi = 0;
      }
      Sf2Next(sf2, sfInstGenList, hrc.igen);
      hrc.igen->sfGenOper = pan;
      hrc.igen->genAmount.shAmount = ((atr->pan-64)*500)/64;
      Sf2Next(sf2, sfInstGenList, hrc.igen);
      hrc.igen->sfGenOper = overridingRootKey;
      hrc.igen->genAmount.shAmount = atr->center;
      Sf2Next(sf2, sfInstGenList, hrc.igen);
      hrc.igen->sfGenOper = fineTune;
      hrc.igen->genAmount.shAmount = (atr->shift*100 + 64)/128;
      Sf2Next(sf2, sfInstGenList, hrc.igen);
      hrc.igen->sfGenOper = initialAttenuation;
      hrc.igen->genAmount.shAmount = VabAttenuation(va->hdr.mvol, prog->atr->mvol, atr->vol, 0.4);
      /* approximate SPU envelope curves */
      Sf2Next(sf2, sfInstGenList, hrc.igen);
      hrc.igen->sfGenOper = attackVolEnv;
      hrc.igen->genAmount.shAmount = VabRate(atr->ar, 
        atr->a_mode ? 1.75 : 1.0, 1);
      if (atr->sl < 15) {
        /* atr->dr does not include the lower 2 step bits
           unlike atr->ar, so we need to shift left by 2;
           those bits default to 0 for decay;
           decay time in seconds is specified in terms of a 
           100 dB amplitude change, so scale by 11.5129 = ln(100000) */
        Sf2Next(sf2, sfInstGenList, hrc.igen);
        hrc.igen->sfGenOper = decayVolEnv;
        hrc.igen->genAmount.shAmount = VabRate(atr->dr<<2,
          11.5129, 0);
        /* sustain level is specified in centibels;
           sl = 15 corresponds to 0 cB (no attenuation)
           sl = 0 cannot correspond to -inf, so it must be that
           susVol = -200 * log10((sl + 1) / 16.0); */
        Sf2Next(sf2, sfInstGenList, hrc.igen);
        hrc.igen->sfGenOper = sustainVolEnv;
        hrc.igen->genAmount.shAmount = (int)(-200.0 * log10((atr->sl + 1) / 16.0) + 0.5);
      }
      /* again, atr->rr does not include the lower 2 step bits;
         SF2 specifies that this is in terms of a 100 dB
         amplitude change, but FluidSynth internally uses a
         96 dB amplitude change (this explains the 11.0524 vs 11.5129) */
      Sf2Next(sf2, sfInstGenList, hrc.igen);
      hrc.igen->sfGenOper = releaseVolEnv;
      hrc.igen->genAmount.shAmount = VabRate(atr->rr<<2,
        atr->r_mode ? 11.0524 : 7.9726, 0);
      /* set sample loop mode */
      vag = atr->vag;
      if (vag > 0 && vag <= va->hdr.vs 
       && loop_ends[vag-1] > loop_starts[vag-1]) {
        Sf2Next(sf2, sfInstGenList, hrc.igen);
        hrc.igen->sfGenOper = sampleModes;
        hrc.igen->genAmount.shAmount = 1;
      }
      Sf2Next(sf2, sfInstGenList, hrc.igen);
      hrc.igen->sfGenOper = sampleID;
      hrc.igen->genAmount.shAmount = atr->vag-1;
    }
  }
  tibag->wInstGenNdx = ((sf2 - (uint8_t*)ck2) - 8) / sizeof(sfInstGenList);
  Sf2Next(sf2, sfInstGenList, hrc.igen);
  zeromem(hrc.igen, sizeof(sfInstGenList));
  ck2->ckSize = (sf2 - (uint8_t*)ck2) - 8;
  Sf2NextCk(sf2, ck2, "shdr");
  for (i=0;i<va->hdr.vs;i++) {
    Sf2Next(sf2, sfSample, hrc.shdr);
    padnc(hrc.shdr->achSampleName, "sample");
    hrc.shdr->achSampleName[6] = '0'+(i/100);
    hrc.shdr->achSampleName[7] = '0'+((i/10)%10);
    hrc.shdr->achSampleName[8] = '0'+(i%10);
    hrc.shdr->dwStart = (waves[i] - waves[0]) / sizeof(int16_t);
    hrc.shdr->dwEnd = (wave_ends[i] - waves[0]) / sizeof(int16_t); 
    hrc.shdr->dwStartloop = hrc.shdr->dwStart + loop_starts[i];
    hrc.shdr->dwEndloop = hrc.shdr->dwStart + loop_ends[i];
    hrc.shdr->dwSampleRate = 44100;
    hrc.shdr->byOriginalKey = 60;
    hrc.shdr->chCorrection = 0;
    hrc.shdr->sfSampleType = monoSample;
    hrc.shdr->wSampleLink = 0;
  }
  Sf2Next(sf2, sfSample, hrc.shdr);
  zeromem(hrc.shdr, sizeof(sfSample));
  ck2->ckSize = (sf2 - (uint8_t*)ck2) - 8;
  ck1->ckSize = (sf2 - (uint8_t*)ck1) - 8;
  ck0->ckSize = (sf2 - (uint8_t*)ck0) - 8;
  size = ck0->ckSize + 8;  
  return size;
}
