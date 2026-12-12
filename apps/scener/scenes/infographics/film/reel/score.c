/* Original stereo cue for Byte Rivals, 120 BPM. Writes a file only. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>

enum { RATE = 44100, LENGTH = 120 * RATE };
static float track[LENGTH][2];
static const double tau = 6.283185307179586;
static uint32_t seed = 3921;

static double noise(void) {
  seed = seed * 1664525u + 1013904223u;
  return (double)seed / 2147483648.0 - 1;
}

static double limit(double x) {
  return fmin(1.0, fmax(0.0, x));
}

enum { PAD, BASS, KEYS, BELL, KICK, CLAP, HAT, BLEEP, SWELL, ERROR_TONE };

static void note(int voice, double start, double length, double pitch, double gain, double pan) {
  double f = 440 * exp2((pitch - 69) / 12);
  double prev = 0, lp = 0;
  int first = lround(start * RATE), count = lround(length * RATE);
  double left = gain * sqrt(.5 * (1 - pan)), right = gain * sqrt(.5 * (1 + pan));
  for (int i = 0; i < count && first + i < LENGTH; i++) {
    double t = (double)i / RATE, p = tau * f * t, s = 0, v = noise();
    double hp = v - prev;
    prev = v;
    lp += .13 * (v - lp);
    switch (voice) {
      case PAD:
        s = (.45 * sin(p) + .28 * sin(p * 1.004) + .27 * sin(.996 * p) + .14 * sin(2 * p))
            * limit(t / .23) * limit((length - t) / .55);
        break;
      case BASS:
        s = (sin(p + .28 * sin(p)) + .29 * sin(2 * p) + .1 * sin(3 * p)) * exp(-2.2 * t);
        break;
      case KEYS:
        s = sin(p + 1.3 * exp(-8 * t) * sin(2 * p)) * exp(-4.4 * t) + .17 * sin(p * 2.003) * exp(-7 * t);
        break;
      case BELL:
        s = (sin(p) + .34 * sin(2.01 * p) * exp(-7 * t) + .13 * sin(4.09 * p) * exp(-16 * t)) * exp(-3.2 * t);
        break;
      case KICK:
        s = sin(tau * (51 * t + 2.9 * (1 - exp(-48 * t)))) * exp(-11 * t);
        break;
      case CLAP:
        s = (hp * .34 + lp + .27 * sin(tau * 183 * t)) * exp(-18 * t) * (.8 + .2 * cos(375 * t));
        break;
      case HAT: s = hp * exp(-54 * t); break;
      case BLEEP: s = sin(p + .13 * sin(p * 3)) * exp(-6 * t); break;
      case SWELL: s = lp * pow(sin(3.14159265 * t / length), 3); break;
      case ERROR_TONE: s = tanh(3 * sin(p * (1 - .5 * t))) * (sin(56 * t) > 0) * exp(-4 * t); break;
    }
    s *= limit(t / (voice == KICK ? .001 : .005)) * limit((length - t) / .026);
    track[first+i][0] += left * s;
    track[first+i][1] += right * s;
  }
}

static void compose(void) {
  static const int chords[][5] = {
    {38,57,60,64,65}, {34,53,57,60,62}, {41,57,60,64,67}, {36,55,60,62,64},
    {31,53,57,58,62}, {33,52,55,61,64}, {29,53,57,60,65}
  };
  static const char *bars[] = {
    "0123","1423","0123","0045","0145","1423","0405","1223",
    "6123","1423","0145","6123","0405","0123","4166"
  };
  static const int pattern[4][8] = {
    {2,-1,3,4,-1,3,-1,1}, {1,2,-1,-1,4,-1,3,-1},
    {3,-1,-1,2,1,-1,-1,2}, {4,-1,3,-1,2,-1,-1,-1}
  };
  for (int bar = 0; bar < 60; bar++) {
    int scene = bar / 4, local = bar % 4;
    int chord = bars[scene][local] - '0';
    const int *c = chords[chord];
    double t = 2 * bar;
    int thin = scene == 3 || scene == 7 || scene == 12;
    int quiet = thin || scene == 14 || bar < 2;
    for (int i = 1; i < 5; i++)
      note(PAD,t,2.38,c[i],.069,(i-2.5)*.49);
    note(BASS,t,quiet ? 1.62 : .78,c[0],.255,0);
    if (!quiet) {
      note(BASS,t+.77,.21,c[0]+12,.14,0);
      note(BASS,t+1,.49,c[0],.18,0);
      note(BASS,t+1.63,.32,c[0]+7,.13,0);
      for (int i = 0; i < 4; i++) {
        if (i % 2 == 0) note(KICK,t+i*.5,.34,0,.39,0);
        else note(CLAP,t+i*.5,.29,0,.156,.12);
        note(HAT,t+.255+i*.5,.11,0,.086,-.36);
        if (scene > 4) note(HAT,t+.13+i*.5,.08,0,.036,.42);
      }
      if (local == 3) note(KICK,t+1.74,.23,0,.215,0);
    }
    if (!thin && bar < 58) for (int i = 0; i < 8; i++) {
      int k = pattern[(local + scene / 3) % 4][i];
      if (k < 0) continue;
      double beat = t + .25*i + .012*(i%2);
      note(KEYS,beat,.72,c[k]+12,.105,i%2 ? -.38 : .38);
      if (i == 0 || (i == 3 && scene % 2)) {
        note(BELL,beat,.97,c[k]+12,.077,-.12);
        note(BELL,beat+.375,.73,c[k]+12,.027,.55);
      }
    }
    if (local == 3 && bar < 59) note(SWELL,t+1.42,.84,0,.115,-.2);
  }
  static const double chimes[] = {1.8,18.4,24.77,35.35,37.65,50.95,58.8,68,76,84.7,97.6,112.8};
  for (unsigned i = 0; i < sizeof(chimes)/sizeof(chimes[0]); i++) {
    note(BLEEP,chimes[i],.29,81,.082,-.21);
    note(BLEEP,chimes[i]+.095,.4,88,.077,.24);
  }
  note(ERROR_TONE,27.23,.52,58,.129,0);
  note(ERROR_TONE,28.5,.4,52,.106,.12);
  for (int i = 0; i < 6; i++) {
    int scale[] = {65,69,72,76,79,81};
    note(BELL,89.86+i*.57,.76,scale[i]+12,.116,(i%3-1)*.54);
    note(BLEEP,106.52+i*.36,.48,scale[i],.095,(i-2.5)*.28);
  }
  for (int i = 1; i < 5; i++) note(BELL,116.5+i*.23,2.2,chords[6][i]+12,.17,.22*(i-2.5));
}

int main(int argc, char **argv) {
  if (argc != 2) return 1;
  FILE *fp = fopen(argv[1],"wb");
  if (!fp) return 1;
  compose();
  uint32_t header[] = {0x46464952,36+4*LENGTH,0x45564157,0x20746d66,16,0x20001,RATE,4*RATE,0x100004,0x61746164,4*LENGTH};
  if (fwrite(header,sizeof(header),1,fp) != 1) return 1;
  double peak = 0, sum = 0;
  for (int i = 0; i < LENGTH; i++) {
    int16_t out[2];
    for (int j = 0; j < 2; j++) {
      double sample = track[i][j];
      if (i >= 16538) sample += .147 * track[i-16538][1-j];
      if (i >= 27562) sample += .081 * track[i-27562][j];
      double a = .87 * tanh(1.9 * sample) * limit((LENGTH-i) / (RATE*1.6));
      peak = fmax(peak,fabs(a));
      sum += a * a;
      out[j] = lround(32767 * a);
    }
    if (fwrite(out,sizeof(out),1,fp) != 1) return 1;
  }
  printf("peak %.2f dBFS, RMS %.2f dBFS\n",20*log10(peak),10*log10(sum/(2*LENGTH)));
  return fclose(fp) != 0;
}
