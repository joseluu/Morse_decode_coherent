// soft_morse.h : Viterbi morse branche directement sur I/Q (aucun seuil), pour Teensy 4.x. Aucune dependance Arduino.
//
//  Entree  : une tranche I/Q par T/8 (integration simple du signal melange a la porteuse), via push(re, im).
//  Etats   : (noeud de l'arbre morse, attend une marque | marque finie). Semi-markovien : chaque element est evalue
//            sur toute sa duree (point 1T, trait 3T, espaces 1T/3T/7T, durees gaussiennes).
//  Par etat survivant : gain complexe h (Kalman : amplitude + phase), ecart de frequence, vitesse, poids du langage.
//  Bruit, niveau et frequence residuelle : periodogramme des 1024 dernieres tranches.
//  Sortie  : read() rend les caracteres avec un retard fixe. Memoire fixe, aucun malloc.
#ifndef SOFT_MORSE_H
#define SOFT_MORSE_H
#include <math.h>
#include <stdint.h>
#include <string.h>
#ifndef SOFT_LM_NONE
#include "soft_lm.h"      // const uint8_t SOFT_LM[43*43*43] : -16 ln P(c | 2 caracteres precedents)
#endif

class SoftMorse {
public:
  enum { U = 8, RING = 64, NS = 43, MAXN = 50, MAXK = 29, NTR = 4096, NZ = 1024, NF = 512, MAXOUT = 64 };
  // ---- reglages
  float lagS = 4.0f;       // retard de decision (s)
  float tau = 20.0f;       // temps de coherence du canal (s) : 10 = stable, 1 a 3 = fading
  float sig0 = 0.6f;       // ecart-type des durees, en tranches
  float rho = 0.09f;       // gigue relative de la manipulation
  float muT = 0.05f;       // adaptation de la vitesse
  float muF = 0.10f;       // adaptation de la frequence par survivant
  float lmW = 1.0f;        // poids du langage (0 : aucun)
  float clip = 2.0f;       // limiteur de craquements : amplitude max = niveau + clip (en ecarts-types du bruit) ; 0 = arrete
  float squelch = 2.0f;    // puissance signal/bruit par point (E/N0) minimale pour ecrire
  // ---- mode enveloppe (note dont la frequence bouge d'un trait a l'autre, ex. SAQ) : la phase est inconnue sur chaque troncon d'une marque
  //      (envSeg par duree de point), somme de ln I0 ; seule l'amplitude (hr, reelle) est suivie. env = 0 : phase constante par marque.
  int env = 0, envSeg = 2; float envHz = 3.0f, envN = 0.7f;   // troncons par point ; demi-largeur (Hz) du lissage qui centre la note ; poids du bruit mesure dans les pauses
  // ---- etat observable
  float snrSlot = 0, level = -1, noise = 0, fcorr = 0; bool ready = false; uint32_t nChars = 0, overrun = 0;
  float wpm() const { return 1.2f / (Tg * slotS); }

  SoftMorse() { build(); setSpeed(20); }
  void setSpeed(float w) { slotS = 1.2f / w / U; reset(); }
  int nodes() const { return nN; } int kids() const { return nK; }
  float slotSeconds() const { return slotS; }
  void reset() { t = 0; nz = 0; done = 0; ready = false; fcorr = 0; ph = 0; Tg = U; ntr = 1; lastEmit = 0; no = ho = 0; since = 0; snrSlot = noise = 0; level = -1; memset(cum, 0, sizeof(cum)); for (int i = 0; i < RING; i++) clearRow(i); tr[0].prev = 0; tr[0].sym = 0; tr[0].t = 0; }
  // une tranche : integrale de x*exp(-j w t) sur T/8 (echelle quelconque, constante)
  void push(float re, float im) { if (nz - done >= NZ - 8) { overrun++; done++; } if (clip > 0 && ready) { float m2 = (re * re + im * im) / noise, l = sqrtf(snrSlot) + clip; if (m2 > l * l) { float g = l / sqrtf(m2); re *= g; im *= g; } }
    zr[nz % NZ] = re; zi[nz % NZ] = im; nz++; }
  // a appeler dans loop() : traite au plus `maxSlots` tranches ; rend le nombre traite
  int run(int maxSlots = 4) { if (nz < 384) return 0; if (!ready || nz - since >= 64) { estimate(); since = nz; ready = true; } int k = 0; while (done < nz && k < maxSlots) { step(); k++; } return k; }
  int read() { if (ho == no) return -1; return out[ho++ % MAXOUT]; }
  void flush() { while (done < nz) step(); emit(true); }     // fin de message (essais sur PC)

private:
  struct S { float s, hr, hi, P, w, T, v; uint16_t ctx, tr; };
  struct Tr { uint16_t prev; uint8_t sym, sp; uint32_t t; };
  static constexpr float NEG = -1e30f;
  S M[RING][MAXK + 1], Q[RING][MAXN];    // M : attend une marque (noeuds internes seulement ; [nK] : repos apres un mot) ; Q : marque finie
  float rowBest[RING]; uint16_t rowTr[RING];
  float cr[RING], ci[RING]; double cum[2];
  float zr[NZ], zi[NZ]; Tr tr[NTR]; char out[MAXOUT];
  float fr_[NF], fi_[NF], pw[NF], twr[NF / 2], twi[NF / 2], elut[256];
  uint8_t child[MAXN][2], symOf[MAXN], hasKid[MAXN], kid[MAXN], nodeOf[MAXK]; int nN = 0, nK = 0;
  uint32_t t, nz, done, since, lastEmit; uint16_t ntr; unsigned no, ho; float slotS, Tg, ph;

  static const char* syms() { return " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/?.,=+"; }
  void build() { static const char* const C[NS] = {"", ".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-", ".-..", "--", "-.", "---", ".--.", "--.-", ".-.", "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--..", "-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----.", "-..-.", "..--..", ".-.-.-", "--..--", "-...-", ".-.-."};
    memset(child, 255, sizeof(child)); memset(symOf, 255, sizeof(symOf)); memset(hasKid, 0, sizeof(hasKid)); nN = 1;
    for (int k = 1; k < NS; k++) { int n = 0; for (const char* p = C[k]; *p; p++) { int b = *p == '-'; if (child[n][b] == 255) { child[n][b] = nN++; hasKid[n] = 1; } n = child[n][b]; } symOf[n] = k; }
    nK = 0; for (int n = 0; n < nN; n++) if (hasKid[n]) { kid[n] = nK; nodeOf[nK++] = n; } else kid[n] = 255;
    for (int i = 0; i < NF / 2; i++) { twr[i] = cosf(-2 * (float)M_PI * i / NF); twi[i] = sinf(-2 * (float)M_PI * i / NF); } for (int i = 0; i < 256; i++) elut[i] = expf(-i / 16.f); }
  void clearRow(int r) { for (int i = 0; i <= MAXK; i++) M[r][i].s = NEG; for (int i = 0; i < MAXN; i++) Q[r][i].s = NEG; rowBest[r] = NEG; rowTr[r] = 0; }

  // ---- FFT 512 complexe
  void fft() { for (int i = 1, j = 0; i < NF; i++) { int b = NF >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { float a = fr_[i]; fr_[i] = fr_[j]; fr_[j] = a; a = fi_[i]; fi_[i] = fi_[j]; fi_[j] = a; } }
    for (int l = 2; l <= NF; l <<= 1) { int h = l / 2, st = NF / l; for (int i = 0; i < NF; i += l) for (int k = 0; k < h; k++) { float wr = twr[k * st], wi = twi[k * st], *ar = fr_ + i + k, *ai = fi_ + i + k; float xr = ar[h] * wr - ai[h] * wi, xi = ar[h] * wi + ai[h] * wr; ar[h] = ar[0] - xr; ai[h] = ai[0] - xi; ar[0] += xr; ai[0] += xi; } } }
  // k-ieme plus petite valeur (reordonne b)
  static float quant(float* b, int m, int k) { int lo = 0, hi = m - 1; while (lo < hi) { float pv = b[k]; int i = lo, j = hi; do { while (b[i] < pv) i++; while (pv < b[j]) j--; if (i <= j) { float x = b[i]; b[i] = b[j]; b[j] = x; i++; j--; } } while (i <= j); if (j < k) lo = i; if (k < i) hi = j; } return b[k]; }
  // bruit, puissance du signal, frequence
  void estimate() { uint32_t n = nz < NZ ? nz : NZ; memset(pw, 0, sizeof(pw)); int nw = 0; float tot = 0; for (uint32_t i = 0; i < n; i++) { float a = zr[(nz - 1 - i) % NZ], b = zi[(nz - 1 - i) % NZ]; tot += a * a + b * b; } tot /= n;
    for (uint32_t o = 0; nw == 0 || o + NF <= n; o += NF / 2) { int L = n < NF ? n : NF; for (int i = 0; i < NF; i++) { if (i < L) { uint32_t q = (nz - n + o + i) % NZ; float w = 0.5f - 0.5f * cosf(2 * (float)M_PI * i / L); fr_[i] = zr[q] * w; fi_[i] = zi[q] * w; } else fr_[i] = fi_[i] = 0; } fft(); for (int i = 0; i < NF; i++) pw[i] += (fr_[i] * fr_[i] + fi_[i] * fi_[i]) / (0.375f * L); nw++; }
    // bruit : mediane des raies eloignees (|f| > 2,5/T)
    float* b = fr_; int m = 0; for (int i = 160; i <= NF - 160; i++) b[m++] = pw[i] / nw; int k = m / 2; quant(b, m, k);
    float pt2 = -1; const float medP = b[k]; float N = medP / (nw >= 3 ? 0.88f : nw == 2 ? 0.83f : 0.69f);
    if (env && envN > 0) {     // recepteur a filtre etroit : le bruit loin de la note ne dit rien de celui qui l'entoure. 20e centile de la puissance sur
      // T/2 (pauses : environ 55 % du temps, donc 36e centile d'une loi exponentielle : 0,45 fois la moyenne) ; la plus grande des deux estimations
      float* e = fi_; int ne = 0; float se = 0; for (uint32_t i = 0; i + 4 <= n && ne < NF; i += 4) { float a = 0, c = 0; for (int j = 0; j < 4; j++) { uint32_t q = (nz - n + i + j) % NZ; float x = 2 * (float)M_PI * (fcorr * slotS) * j, u = cosf(x), v = sinf(x); a += zr[q] * u + zi[q] * v; c += zi[q] * u - zr[q] * v; } se += e[ne++] = (a * a + c * c) / 4; } pt2 = se / ne;
      float N2 = envN * quant(e, ne, ne / 5) / 0.45f; if (N2 > N) N = N2; } noise = noise <= 0 ? N : noise + 0.3f * (N - noise);
    float sp = pt2 >= 0 ? (pt2 / noise - 1.0f) / (4 * 0.45f) : (tot / noise - 1.0f) / 0.45f; if (sp < 0) sp = 0; level = level < 0 ? sp : level + 0.3f * (sp - level); snrSlot = level > 0.3f ? level : 0.3f;   // plancher : garde le decodeur pret pendant les silences
    int R = int(12.0f * slotS * NF) + 1; if (R > NF / 4) R = NF / 4; int bi = 0; float bv = -1; for (int i = -R; i <= R; i++) { float v = pw[(i + NF) % NF]; if (v > bv) { bv = v; bi = i; } }
    if (env && envHz > 0) {   // note etalee : centre de la bande la plus forte, pas la raie la plus forte
      int w = int(envHz * slotS * NF + 0.5f); if (w < 1) w = 1; float ac = 0, best = -1; int bc = 0; for (int i = -R - w; i <= -R + w; i++) ac += pw[(i + NF) % NF]; for (int i = -R; i <= R; i++) { if (ac > best) { best = ac; bc = i; } ac += pw[(i + w + 1 + NF) % NF] - pw[(i - w + NF) % NF]; }
      float sw = 0, sf = 0, nb = medP; for (int i = bc - w; i <= bc + w; i++) { float v = pw[(i + NF) % NF] - nb; if (v > 0) { sw += v; sf += v * i; } } if (sw > 4 * nb) { float f = sf / sw / (NF * slotS); fcorr = !ready ? f : fcorr + 0.2f * (f - fcorr); } return; }
    float l = sqrtf(pw[(bi - 1 + NF) % NF]), c = sqrtf(bv), r = sqrtf(pw[(bi + 1 + NF) % NF]), dn = l - 2 * c + r, d = fabsf(dn) > 1e-12f ? 0.5f * (l - r) / dn : 0; float f = (bi + d) / (NF * slotS); float med = medP; if (bv / nw > 8 * med) fcorr = !ready ? f : fabsf(f - fcorr) > 1.0f ? f : fcorr + 0.4f * (f - fcorr); }

  static inline float gauss(float d, float mu, float isd) { float z = (d - mu) * isd; return -0.5f * z * z; }
  inline float lmP(const S& q, int c, float& v) const {
#ifndef SOFT_LM_NONE
    if (lmW > 0) { float a = v * elut[SOFT_LM[(uint32_t)q.ctx * NS + c]], g = c == 0 ? 0.17f : c <= 36 ? 0.8f / 36 : 0.03f / 6, b = (1 - v) * g, s = a + b; v = 0.985f * a / s + 0.01f; return lmW * logf(s); }
#endif
    return c == 0 ? -1.8f : c <= 26 ? -3.5f : c <= 36 ? -4.2f : -5.5f; }
  // ln I0(x) et I1(x)/I0(x), approches a mieux que 0,02
  static inline float lnI0(float x) { if (x < 3.75f) { float y = x * x * (1 / 14.0625f); return logf(1 + y * (3.5156229f + y * (3.0899424f + y * (1.2067492f + y * (0.2659732f + y * (0.0360768f + y * 0.0045813f)))))); } return x - 0.5f * logf(6.2831853f * x) + 0.125f / x; }
  static inline float rI(float x) { return x < 0.01f ? 0.5f * x : x < 3.0f ? x / (1 + sqrtf(1 + x * x)) : 1 - 0.5f / x - 0.125f / (x * x); }
  void move(S& s, int d) const { float a = al[d]; if (env) { float m = sqrtf(snrSlot); s.hr = m + a * (s.hr - m); s.P = a * a * s.P + (1 - a * a) * 0.3f * snrSlot; return; } if (s.w != 0) { float x = s.w * d, c = 1 - 0.5f * x * x, n = x; float hr = s.hr * c - s.hi * n; s.hi = s.hr * n + s.hi * c; s.hr = hr; } s.hr *= a; s.hi *= a; s.P = a * a * s.P + (1 - a * a) * snrSlot; }
  float al[RING + 1];

  void step() {
    // tranche normalisee, frequence corrigee
    uint32_t q = done % NZ; float g = 1 / sqrtf(noise), cs = cosf(ph), sn = sinf(ph), a = zr[q] * g, b = zi[q] * g; cum[0] += a * cs + b * sn; cum[1] += b * cs - a * sn; ph += 2 * (float)M_PI * fcorr * slotS; if (ph > (float)M_PI) ph -= 2 * (float)M_PI; else if (ph < -(float)M_PI) ph += 2 * (float)M_PI; done++;
    if (t == 0) { cr[0] = ci[0] = 0; S& s = M[0][nK]; memset(&s, 0, sizeof(s)); s.P = env ? 0.3f * snrSlot : snrSlot; s.hr = env ? sqrtf(snrSlot) : 0; s.T = Tg; s.v = 0.6f; rowBest[0] = 0; }
    float a1 = expf(-slotS / tau); al[0] = 1; for (int i = 1; i <= RING; i++) al[i] = al[i - 1] * a1;
    t++; int r = t & (RING - 1); clearRow(r);
    cr[r] = (float)cum[0]; ci[r] = (float)cum[1];
    if (fabs(cum[0]) > 3e4 || fabs(cum[1]) > 3e4) { float x = cr[r], y = ci[r]; for (int i = 0; i < RING; i++) { cr[i] -= x; ci[i] -= y; } cum[0] -= x; cum[1] -= y; }
    float top = NEG; int D = int(3 * Tg) + 8; if (D > RING - 1) D = RING - 1; for (int d = 1; d <= D && d <= (int)t; d++) if (rowBest[(t - d) & (RING - 1)] > top) top = rowBest[(t - d) & (RING - 1)];
    const float cut = top - 40;                                  // arrivees ; les departs sont elagues par rapport a LEUR rangee
    float sd1 = sqrtf(sig0 * sig0 + rho * rho * Tg * Tg), sd3 = sqrtf(sig0 * sig0 + 9 * rho * rho * Tg * Tg), i1 = 1 / sd1, i3 = 1 / sd3, l1 = -logf(sd1) - 0.919f, l3 = -logf(sd3) - 0.919f;
    int d1a = lim(Tg * 0.93f - 2.6f * sd1), d1b = lim(Tg * 1.07f + 2.6f * sd1), d3a = lim(3 * Tg * 0.95f - 2.6f * sd3), d3b = lim(3 * Tg * 1.05f + 2.6f * sd3);
    // ---- marques finissant ici
    for (int dsh = 0; dsh < 2; dsh++) { int da = dsh ? d3a : d1a, db = dsh ? d3b : d1b; float k = dsh ? 3 : 1, is = dsh ? i3 : i1, ln = dsh ? l3 : l1;
      for (int d = da; d <= db && d <= (int)t; d++) { int o = (t - d) & (RING - 1); const float cs0 = rowBest[o] - 26; if (rowBest[o] <= NEG / 2) continue; float wr = cr[r] - cr[o], wi = ci[r] - ci[o], ww = (wr * wr + wi * wi) / d;
        float mg[9], nj[9]; int ns = 1; if (env) { ns = dsh ? 3 * envSeg : envSeg; ww = 0; int a = o, da0 = 0; for (int j = 0; j < ns; j++) { int e1 = (d * (j + 1) + ns / 2) / ns, b = (t - d + e1) & (RING - 1); float x = cr[b] - cr[a], y = ci[b] - ci[a], m2 = x * x + y * y; nj[j] = e1 - da0; mg[j] = sqrtf(m2); if (nj[j] > 0) ww += m2 / nj[j]; a = b; da0 = e1; } }
        for (int n = 0; n <= nK; n++) { const S& s = M[o][n]; if (s.s < cs0) continue; int c = child[n == nK ? 0 : nodeOf[n]][dsh]; if (c == 255) continue;
          float pr = s.s + gauss(d, k * s.T, is) + ln; if (pr + ww < Q[r][c].s || pr + ww < cut) continue;
          if (env) { const float A = s.hr; float sc = pr - d * A * A, z = 0; for (int j = 0; j < ns; j++) { float x = 2 * A * mg[j]; sc += lnI0(x); z += mg[j] * rI(x); } if (sc <= Q[r][c].s) continue;
            S& e = Q[r][c]; e = s; e.s = sc; float K = s.P / (s.P + 0.5f / d); e.hr += K * (z / d - A); e.P = (1 - K) * s.P; const float m = 0.3f * sqrtf(snrSlot); if (e.hr < m) e.hr = m; move(e, d); e.T += muT * (d - k * s.T) * k / (1 + 0.5f * (k * k - 1)); clampT(e); continue; }
          float qk = 1 + d * s.P, er = wr - d * s.hr, ei = wi - d * s.hi, sc = pr + ww - (er * er + ei * ei) / (d * qk) - logf(qk); if (sc <= Q[r][c].s) continue;
          S& e = Q[r][c]; e = s; e.s = sc; float K = s.P / qk; 
          if (muF > 0) { float im = wi * s.hr - wr * s.hi, h2 = s.hr * s.hr + s.hi * s.hi; float x = im / (d * h2 + 1e-6f); float cf = h2 / (h2 + s.P + 1.0f / d); if (x > 1) x = 1; else if (x < -1) x = -1; e.w += muF * cf * x / (2 * Tg); float wm = 6.28f * 0.6f * slotS; if (e.w > wm) e.w = wm; else if (e.w < -wm) e.w = -wm; }
          e.hr += K * er; e.hi += K * ei; e.P = K; move(e, d); e.T += muT * (d - k * s.T) * k / (1 + 0.5f * (k * k - 1)); clampT(e); } } }
    // ---- espaces finissant ici
    for (int d = d1a; d <= d1b && d <= (int)t; d++) { int o = (t - d) & (RING - 1); if (rowBest[o] <= NEG / 2) continue; const float cs0 = rowBest[o] - 26; for (int n = 1; n < nN; n++) { if (!hasKid[n]) continue; const S& s = Q[o][n]; if (s.s < cs0) continue; float sc = s.s + gauss(d, s.T, i1) + l1; if (sc > M[r][kid[n]].s) { S& e = M[r][kid[n]]; e = s; e.s = sc; move(e, d); e.T += muT * (d - s.T); clampT(e); } } }
    bestSym(r, d3a, d3b, cut, i3, l3, false); { float sd = 1.4f * sqrtf(sig0 * sig0 + 49 * rho * rho * Tg * Tg); int wa = lim(7 * Tg - 2.6f * sd), wb = lim(7 * Tg); if (wa < d3b + 1) wa = d3b + 1; bestSym(r, wa, wb, cut, 1 / sd, -logf(sd) - 0.919f, true); }
    { const S& s = M[(t - 1) & (RING - 1)][nK]; if (s.s > cut && s.s - 0.02f > M[r][nK].s) { S& e = M[r][nK]; e = s; e.s = s.s - 0.02f; e.tr = frais(s.tr); move(e, 1); } }
    // ---- meilleur etat de la rangee
    float bs = NEG; uint16_t bt = 0; float bT = Tg; for (int n = 0; n <= nK; n++) if (M[r][n].s > bs) { bs = M[r][n].s; bt = M[r][n].tr; bT = M[r][n].T; } for (int n = 1; n < nN; n++) { if (Q[r][n].s > bs) { bs = Q[r][n].s; bt = Q[r][n].tr; bT = Q[r][n].T; } } rowBest[r] = bs; rowTr[r] = bt; if (bs >= top - 3 && bs > NEG) Tg += 0.004f * (bT - Tg);
    if (top > 2000) for (int i = 0; i < RING; i++) { if (rowBest[i] > NEG / 2) rowBest[i] -= 2000; for (int n = 0; n <= nK; n++) if (M[i][n].s > NEG / 2) M[i][n].s -= 2000; for (int n = 1; n < nN; n++) if (Q[i][n].s > NEG / 2) Q[i][n].s -= 2000; }
    if (t % 4 == 0) emit(false); }

  int lim(float x) const { int i = int(x + 0.5f); return i < 1 ? 1 : i > RING - 1 ? RING - 1 : i; }
  void clampT(S& e) const { if (e.T > 10.5f) e.T = 10.5f; else if (e.T < 6.0f) e.T = 6.0f; }
  // fin de caractere : garde le meilleur (source, duree) ; le survivant garde son historique dans tr[]
  void bestSym(int r, int da, int db, float cut, float is, float ln, bool word) { float bs = cut; int bo = -1, bn = 0, bd = 0; float bv = 0; float k = word ? 7 : 3;
    for (int d = da; d <= db && d <= (int)t; d++) { int o = (t - d) & (RING - 1); if (rowBest[o] < cut) continue; for (int n = 1; n < nN; n++) { int c = symOf[n]; if (c == 255) continue; const S& s = Q[o][n]; if (s.s < bs) continue; float pr = s.s + ln + gauss(d, word ? k * Tg : k * s.T, is); if (pr < bs) continue; float v = s.v, sc = pr + lmP(s, c, v); if (word) { S x; x.ctx = (s.ctx % NS) * NS + c; sc += lmP(x, 0, v); } if (sc > bs) { bs = sc; bo = o; bn = n; bd = d; bv = v; } } }
    if (bo < 0) return;
    S& e = M[r][word ? nK : 0]; if (bs <= e.s) return; const S& s = Q[bo][bn]; int c = symOf[bn]; e = s; e.s = bs; e.v = bv; e.ctx = word ? c * NS : (s.ctx % NS) * NS + c; move(e, bd); if (!word) { e.T += muT * (bd - 3 * s.T) * 3 / 5; clampT(e); }
    Tr& x = tr[ntr]; x.prev = frais(s.tr); x.sym = c; x.sp = word; x.t = t - bd; e.tr = ntr; ntr = ntr + 1 >= NTR ? 1 : ntr + 1; }
  void emit(bool all) { float bs = NEG; uint16_t bt = 0; int D = all ? RING - 1 : int(3 * Tg) + 6; for (int d = 0; d <= D && d <= (int)t; d++) { int o = (t - d) & (RING - 1); if (rowBest[o] > bs) { bs = rowBest[o]; bt = rowTr[o]; } }
    if (all) { const S& s = M[t & (RING - 1)][nK]; if (s.s > bs - 20 && s.s > NEG / 2) bt = s.tr; }
    uint32_t lg = all ? 0 : (uint32_t)(lagS / slotS); if (lg > VIEUX - 200) lg = VIEUX - 200; uint16_t st[48]; int n = 0; uint32_t tp = t + 1;
    for (uint16_t i = bt; i && n < 48; i = tr[i].prev) { if (tr[i].t <= lastEmit || tr[i].t >= tp) break; tp = tr[i].t; if (all || tr[i].t + lg <= t) st[n++] = i; }
    while (n) { const Tr& x = tr[st[--n]]; lastEmit = x.t; if (level * U < squelch) continue; put(syms()[x.sym]); nChars++; if (x.sp) put(' '); } }
  // tr[] est circulaire (au plus 2 entrees par tranche) : un lien plus vieux que VIEUX tranches est oublie, il est deja ecrit
  enum { VIEUX = 1400 };
  uint16_t frais(uint16_t i) const { return i && tr[i].t + VIEUX > t ? i : 0; }
  void put(char c) { if (no - ho < MAXOUT) out[no++ % MAXOUT] = c; }
};
#endif
