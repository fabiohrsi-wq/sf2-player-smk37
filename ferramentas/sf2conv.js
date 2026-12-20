/* SPDX-License-Identifier: MPL-2.0
 * Conversor SF2 -> banco do player da SMK-37 ("SFB1", app/dsp/sf_bank.h). Roda no navegador e no Node.
 *   parseSF2(ArrayBuffer)            -> { presets, zones(preset) }
 *   buildBank(sf2, lista, opcoes)    -> { bytes, report }
 * Amostras: mono, ADPCM em blocos de 32 amostras / 17 bytes (4,25 bits; formato do erik37, MPL-2.0). */
(function (root) {
'use strict';
const FILT = [[0, 0], [60, 0], [122, -60], [115, -52], [126, -63], [124, -61], [118, -58], [108, -52], [98, -55], [88, -50],
    [76, -46], [60, -40], [40, -36], [16, -32], [30, 0], [-30, -24]];
const c16 = (v) => (v < -32768 ? -32768 : v > 32767 ? 32767 : v);
const clamp = (v, a, b) => (v < a ? a : v > b ? b : v);

/* ------------------------------------------------------------ leitura do SF2 */
function parseSF2(buf) {
    const dv = new DataView(buf), u8 = new Uint8Array(buf);
    const id = (o) => String.fromCharCode(u8[o], u8[o + 1], u8[o + 2], u8[o + 3]);
    if (buf.byteLength < 12 || id(0) !== 'RIFF' || id(8) !== 'sfbk') throw new Error('Este arquivo não é um SoundFont .sf2');
    const ck = {};
    const walk = (a, b) => {
        while (a + 8 <= b) {
            const t = id(a), n = dv.getUint32(a + 4, true);
            if (a + 8 + n > buf.byteLength) throw new Error('O arquivo SF2 está cortado ou danificado (' + t + ')');
            if (t === 'LIST') walk(a + 12, a + 8 + n); else ck[t] = { o: a + 8, n };
            a += 8 + n + (n & 1);
        }
    };
    walk(12, Math.min(buf.byteLength, 8 + dv.getUint32(4, true)));
    for (const k of ['smpl', 'phdr', 'pbag', 'pgen', 'inst', 'ibag', 'igen', 'shdr']) if (!ck[k]) throw new Error('SF2 incompleto: falta ' + k);
    if (ck.smpl.n && id(ck.smpl.o) === 'OggS') throw new Error('Este arquivo é SF3 (comprimido). Converta para .sf2 antes');
    const str = (o, n) => { let s = ''; for (let i = 0; i < n && u8[o + i]; i++) s += String.fromCharCode(u8[o + i]); return s.trim(); };
    const bags = (c) => { const r = []; for (let o = c.o; o + 4 <= c.o + c.n; o += 4) r.push(dv.getUint16(o, true)); return r; };
    const gens = (c) => { const r = []; for (let o = c.o; o + 4 <= c.o + c.n; o += 4) r.push([dv.getUint16(o, true), dv.getInt16(o + 2, true), u8[o + 2], u8[o + 3]]); return r; };
    const pbag = bags(ck.pbag), pgen = gens(ck.pgen), ibag = bags(ck.ibag), igen = gens(ck.igen), smp = [], inst = [], presets = [];
    for (let o = ck.shdr.o; o + 46 <= ck.shdr.o + ck.shdr.n; o += 46)
        smp.push({ name: str(o, 20), start: dv.getUint32(o + 20, true), end: dv.getUint32(o + 24, true), ls: dv.getUint32(o + 28, true), le: dv.getUint32(o + 32, true),
            rate: dv.getUint32(o + 36, true), root: u8[o + 40], corr: dv.getInt8(o + 41), link: dv.getUint16(o + 42, true), type: dv.getUint16(o + 44, true) });
    for (let o = ck.inst.o; o + 22 <= ck.inst.o + ck.inst.n; o += 22) inst.push({ name: str(o, 20), bag: dv.getUint16(o + 20, true) });
    const ph = [];
    for (let o = ck.phdr.o; o + 38 <= ck.phdr.o + ck.phdr.n; o += 38) ph.push({ name: str(o, 20), prog: dv.getUint16(o + 20, true), bank: dv.getUint16(o + 22, true), bag: dv.getUint16(o + 24, true) });
    for (let i = 0; i + 1 < ph.length; i++) presets.push({ name: ph[i].name, prog: ph[i].prog, bank: ph[i].bank, i });
    presets.sort((a, b) => a.bank - b.bank || a.prog - b.prog);
    /* zonas de uma lista de bags; a primeira sem o gerador terminal é a global */
    const read = (bag, gen, a, b, term) => {
        let glob = {}; const out = [];
        for (let z = a; z < b && z + 1 < bag.length; z++) {
            const g = {};
            for (let k = bag[z]; k < bag[z + 1] && k < gen.length; k++) { const e = gen[k]; g[e[0]] = e[0] === 43 || e[0] === 44 ? [e[2], e[3]] : e[1]; }
            if (g[term] === undefined) { if (z === a) glob = g; continue; }
            out.push(Object.assign({}, glob, g));
        }
        return out;
    };
    const DEF = { 5: 0, 6: 0, 8: 13500, 9: 0, 11: 0, 17: 0, 21: -12000, 22: 0, 23: -12000, 24: 0, 25: -12000, 26: -12000, 27: -12000, 28: -12000, 29: 0, 30: -12000,
        33: -12000, 34: -12000, 35: -12000, 36: -12000, 37: 0, 38: -12000, 48: 0, 51: 0, 52: 0, 56: 100 };
    const zones = (p) => {
        const out = [];
        for (const pz of read(pbag, pgen, ph[p.i].bag, ph[p.i + 1].bag, 41)) {
            const ii = pz[41] & 0xFFFF;
            if (ii + 1 >= inst.length) continue;
            for (const iz of read(ibag, igen, inst[ii].bag, inst[ii + 1].bag, 53)) {
                const s = smp[iz[53] & 0xFFFF];
                if (!s || (s.type & 0x8000) || s.end <= s.start + 32) continue;
                const k1 = pz[43] || [0, 127], k2 = iz[43] || [0, 127], v1 = pz[44] || [0, 127], v2 = iz[44] || [0, 127];
                const z = { klo: Math.max(k1[0], k2[0]), khi: Math.min(k1[1], k2[1]), vlo: Math.max(v1[0], v2[0]), vhi: Math.min(v1[1], v2[1]), smp: s, si: iz[53] & 0xFFFF, g: {} };
                if (z.klo > z.khi || z.vlo > z.vhi) continue;
                for (const k in DEF) z.g[k] = (iz[k] !== undefined ? iz[k] : DEF[k]) + (pz[k] !== undefined ? pz[k] : 0);
                z.excl = iz[57] || 0; z.mode = (iz[54] || 0) & 3;
                z.root = iz[58] !== undefined && iz[58] >= 0 ? iz[58] : s.root <= 127 ? s.root : 60;
                const off = (f, c) => (iz[f] || 0) + (iz[c] || 0) * 32768;
                z.a = clamp(s.start + off(0, 4), 0, ck.smpl.n / 2); z.b = clamp(s.end + off(1, 12), z.a, ck.smpl.n / 2);
                z.ls = s.ls + off(2, 45); z.le = s.le + off(3, 50);
                if (!(z.mode & 1) || z.le - z.ls < 8 || z.ls < z.a || z.le > z.b + 8) { z.ls = z.le = 0; }
                out.push(z);
            }
        }
        return out;
    };
    const pcm = (a, b) => { const r = new Float32Array(Math.max(0, b - a)); for (let i = 0; i < r.length; i++) r[i] = dv.getInt16(ck.smpl.o + 2 * (a + i), true); return r; };
    return { presets, zones, pcm };
}

/* ------------------------------------------------------------ áudio */
/* reamostra x para round(n * ratio) amostras: sinc com janela, passa-baixa abaixo da nova metade da taxa */
function resample(x, ratio) {
    const n = Math.max(1, Math.round(x.length * ratio)), y = new Float32Array(n), fc = Math.min(1, ratio) * 0.94, H = Math.ceil(16 / Math.min(1, ratio));
    if (Math.abs(ratio - 1) < 1e-9) return Float32Array.from(x);
    for (let i = 0; i < n; i++) {
        const c = i / ratio, k0 = Math.max(0, Math.ceil(c - H)), k1 = Math.min(x.length - 1, Math.floor(c + H)); let s = 0, w = 0;
        for (let k = k0; k <= k1; k++) { const d = k - c, t = Math.PI * fc * d, h = (Math.abs(t) < 1e-6 ? 1 : Math.sin(t) / t) * (0.5 + 0.5 * Math.cos(Math.PI * d / (H + 1))); s += x[k] * h; w += h; }
        y[i] = k0 > 0 && k1 < x.length - 1 ? s / w : s * fc;
    }
    return y;
}
const rms = (x, a, b) => { let s = 0; a = Math.max(0, a | 0); b = Math.min(x.length, b | 0); for (let i = a; i < b; i++) s += x[i] * x[i]; return Math.sqrt(s / Math.max(1, b - a)); };
/* um som longo cortado em `end` amostras e repetido em laço: o laço fica plano (a queda natural passa para o envelope) */
function makeLoop(x, sr, end, lsec) {
    const W = Math.round(0.05 * sr), t0 = Math.round(end * 0.35), lv = [];
    for (let a = t0; a + W <= end; a += W) lv.push([(a + W / 2) / sr, 20 * Math.log10(rms(x, a, a + W) + 1)]);
    let mx = 0, my = 0, sxy = 0, sxx = 0; for (const p of lv) { mx += p[0]; my += p[1]; } mx /= lv.length; my /= lv.length;
    for (const p of lv) { sxy += (p[0] - mx) * (p[1] - my); sxx += (p[0] - mx) ** 2; }
    const slope = clamp(sxx > 0 ? sxy / sxx : 0, -60, 0), want = Math.round(lsec * sr), y = x.slice(0, end), ref = end - want, dbs = slope < -1.5 ? slope : 0;
    for (let i = Math.max(0, ref - want); i < end; i++) if (i > ref) y[i] *= Math.pow(10, -dbs * (i - ref) / sr / 20);
    /* o comprimento do laço: o que mais se parece consigo mesmo */
    const cw = Math.min(Math.round(0.03 * sr), want >> 1); let best = -2, L = want;
    for (let l = Math.round(want * 0.75); l <= want; l++) {
        let a = 0, b = 0, c = 0; for (let i = 0; i < cw; i += 2) { const p = y[end - 1 - i], q = y[end - 1 - i - l] || 0; a += p * q; b += p * p; c += q * q; }
        const r = a / Math.sqrt(b * c + 1); if (r > best) { best = r; L = l; }
    }
    const xf = Math.min(L, end - L, Math.round(L * 0.6)), z = y.slice();
    for (let i = 0; i < xf; i++) { const p = end - xf + i, t = (i + 1) / xf, corr = clamp(best, 0, 1), g = corr * t + (1 - corr) * Math.sqrt(t), h = corr * (1 - t) + (1 - corr) * Math.sqrt(1 - t); z[p] = y[p] * h + y[p - L] * g; }
    return { x: z, ls: end - L, le: end, dbs, hold: ref / sr };
}
function encode(x) {                       /* Int16 -> blocos; devolve também o que o decodificador ouve */
    const nb = Math.ceil(x.length / 32), out = new Uint8Array(nb * 17), dec = new Int16Array(nb * 32), nib = new Int8Array(32), bn = new Int8Array(32); let s1 = 0, s2 = 0;
    for (let b = 0; b < nb; b++) {
        let be = Infinity, bf = 0, bs = 0, e1 = 0, e2 = 0;
        for (let f = 0; f < 16; f++) {
            const c1 = FILT[f][0], c2 = FILT[f][1];
            for (let sh = 0; sh < 13; sh++) {
                let a = s1, d = s2, e = 0;
                for (let i = 0; i < 32; i++) {
                    const t = b * 32 + i < x.length ? x[b * 32 + i] : 0, pr = (c1 * a + c2 * d + 32) >> 6, r = t - pr;
                    const q = clamp(sh ? (r + (1 << (sh - 1))) >> sh : r, -8, 7), s = c16(pr + q * (1 << sh));
                    nib[i] = q; e += (t - s) * (t - s); if (e >= be) break; d = a; a = s;
                }
                if (e < be) { be = e; bf = f; bs = sh; e1 = a; e2 = d; bn.set(nib); }
            }
        }
        out[b * 17] = bf << 4 | bs;
        let a = s1, d = s2;
        for (let i = 0; i < 32; i++) { out[b * 17 + 1 + (i >> 1)] |= (bn[i] & 15) << (i & 1 ? 4 : 0); const s = c16(((FILT[bf][0] * a + FILT[bf][1] * d + 32) >> 6) + bn[i] * (1 << bs)); dec[b * 32 + i] = s; d = a; a = s; }
        s1 = e1; s2 = e2;
    }
    return { out, dec };
}

/* ------------------------------------------------------------ o banco */
const ms = (tc) => (tc <= -11950 ? 0 : clamp(Math.round(1000 * Math.pow(2, tc / 1200)), 0, 65535));
function pick(zs, o) {                     /* a camada de velocity, um lado do estéreo, menos notas-raiz */
    const v = o.vel || 100; let r = zs.filter((z) => z.vlo <= v && z.vhi >= v);
    if (!r.length) r = zs.slice();
    const same = (a, b) => a.klo === b.klo && a.khi === b.khi && Math.abs(a.g[17] - b.g[17]) > 300;
    r = r.filter((z, i) => !((z.smp.type & 7) === 2 && r.some((q, j) => j !== i && q.klo <= z.khi && q.khi >= z.klo && ((q.smp.type & 7) === 4 || same(q, z)))));
    if (o.drums) return r.filter((z) => z.klo <= (o.khi || 57) && z.khi >= (o.klo || 35)).map((z) => Object.assign({}, z, { klo: Math.max(z.klo, 24) }));
    if (o.layer) r = r.filter((z) => !r.some((q) => q !== z && q.klo <= z.klo && q.khi >= z.khi && q.si < z.si));
    const groups = []; for (const z of r) { let g = groups.find((h) => h.every((q) => q.khi < z.klo || q.klo > z.khi)); if (!g) { if (groups.length >= (o.layers || 1)) continue; g = []; groups.push(g); } g.push(z); }
    const out = [];
    for (const g of groups) {
        g.sort((a, b) => a.klo - b.klo); const span = o.span || 0, keep = []; let last = -99;
        const mid = (z) => clamp(z.root, z.klo, z.khi);
        g.forEach((z, i) => { if (mid(z) - last >= span || (!keep.length)) { keep.push(z); last = mid(z); } });
        keep.forEach((z, i) => { const lo = i ? ((mid(keep[i - 1]) + mid(z)) >> 1) + 1 : 0, hi = i + 1 < keep.length ? (mid(z) + mid(keep[i + 1])) >> 1 : 127; out.push(Object.assign({}, z, span ? { klo: lo, khi: hi } : { klo: i ? z.klo : 0, khi: i + 1 < keep.length ? z.khi : 127 })); });
    }
    return out;
}
function nameOf(s) { const w = s.replace(/[^\x20-\x7E\u00C0-\u00FF]/g, '').trim().split(/\s+/); if (w.join(' ').length <= 13 || w.length < 2) return [w.join(' ').slice(0, 13), '']; let a = ''; while (w.length > 1 && (a + ' ' + w[0]).trim().length <= 13) a = (a + ' ' + w.shift()).trim(); return [a || w.shift().slice(0, 13), w.join(' ').slice(0, 13)]; }
function famOf(p) { if (p.bank === 128) return 7; const g = p.prog >> 3; return [0, 0, 1, 5, 6, 2, 3, 4, 4, 4, 5, 5, 5, 2, 7, 5][g]; }
function buildBank(sf, list, opt) {
    opt = Object.assign({ name: 'SF2', budget: 160 * 1024, rate: 22050, maxSec: 0.9, progress: null }, opt || {});
    const smps = [], cache = {}, pr = [], zs = [], data = []; let dpos = 0;
    list.forEach((p, pi) => {
        const o = Object.assign({ rate: opt.rate, maxSec: opt.maxSec, span: 5, drums: p.bank === 128, gain: 0 }, p.opt || {});
        const src = pick(sf.zones(p), o), z0 = zs.length, d0 = dpos; if (!src.length) return;
        for (const z of src) {
            const mxs = o.secKeys && o.secKeys[clamp(z.root, z.klo, z.khi)] || o.maxSec, key = [z.mode & 1 && z.g[37] < 200 ? 'f' : 'd', z.a, z.b, z.ls, z.le, o.rate, mxs, o.drums].join(); let e = cache[key];
            if (!e) {
                const srate = z.smp.rate || 44100, r0 = Math.min(1, o.rate / srate), ms_ = Math.round(mxs * srate); let x = sf.pcm(z.a, z.b), ls = z.ls - z.a, le = z.le - z.a, dbs = 0, hold = 0, loop = z.le > z.ls;
                const cap = loop ? Math.min(le, x.length) : x.length;
                if (o.drums || (!loop && x.length <= ms_)) { loop = false; if (x.length > ms_) { x = x.slice(0, ms_); const f = Math.round(ms_ * 0.5); for (let i = 0; i < f; i++) x[ms_ - 1 - i] *= (i / f) ** 1.5; } }
                else if (cap > ms_ * 1.15) { const m = makeLoop(x, srate, ms_, Math.min(0.45, mxs * 0.5)); x = m.x; ls = m.ls; le = m.le; dbs = z.le > z.ls && z.g[37] < 200 ? 0 : m.dbs * 0.75; hold = m.hold;   /* so decai o que decaia no SF2 */ loop = true; }
                else if (loop) x = x.slice(0, cap);
                let ratio = r0, ll = 0, l0 = 0;
                if (loop) { let L = le - ls; ll = Math.max(1, Math.round(L * r0)); let k = 1; while (ll * k < 64 || (Math.abs(Math.round(L * r0 * k) / (L * r0 * k) - 1) > 2e-4 && k < 8)) k++; ll = Math.round(L * r0 * k); ratio = ll / (L * k); L *= k;
                    const pad = Math.ceil((le - ls) * k + 34 / ratio + 64 / ratio), y = new Float32Array(ls + L + pad), P = le - ls; for (let i = 0; i < y.length; i++) y[i] = i < le ? x[i] : x[ls + (i - ls) % P]; x = y; l0 = ls; }
                let y = resample(x, ratio);
                if (loop) { const s = Math.ceil(l0 * ratio / 32) * 32; l0 = s; y = y.slice(0, s + ll); }
                let pk = 1; for (let i = 0; i < y.length; i++) pk = Math.max(pk, Math.abs(y[i]));
                const g = 30000 / pk, q = new Int16Array(y.length); for (let i = 0; i < y.length; i++) q[i] = Math.round(c16(y[i] * g));
                const c = encode(q), i = smps.length; let er = 0, sg = 0; for (let j = 0; j < q.length; j++) { er += (q[j] - c.dec[j]) ** 2; sg += q[j] ** 2; }
                smps.push({ off: dpos, len: q.length, ls: l0, ll: loop ? ll : 0, h1: l0 ? c.dec[l0 - 1] : 0, h2: l0 > 1 ? c.dec[l0 - 2] : 0, rate: Math.round(srate * ratio * 16), snr: 10 * Math.log10(sg / (er + 1)) });
                data.push(c.out); dpos += c.out.length; e = cache[key] = { i, gain: 1 / g, dbs, hold };
            }
            const g = z.g, att = g[48] * 0.4 - 10 * (o.gain || 0), cut = o.cut !== undefined ? o.cut : clamp(g[8], 1500, 13500); let dec = ms(g[36]), sus = clamp(g[37], 0, 1000), hold = ms(g[35]);
            if (e.dbs < 0) { hold = Math.round(e.hold * 1000); dec = clamp(Math.round(100000 / -e.dbs), 100, 65535); sus = 1000; }
            const vib = g[6] || g[5];
            zs.push([z.klo, z.khi, o.keepVel ? z.vlo : 0, o.keepVel ? z.vhi : 127, e.i, clamp(100 * z.root - 100 * g[51] - g[52] - z.smp.corr, -32768, 32767), clamp(Math.round(4096 * e.gain * Math.pow(10, -att / 200)), 1, 65535),
                clamp(Math.round(g[17] / 500 * 63 * (o.drums ? 0.7 : 0)), -63, 63), clamp(g[56], 0, 255), hold, ms(g[34]), dec, sus, o.rel || clamp(ms(g[38]), 20, 65535), cut, clamp(g[9], 0, 960), clamp(g[11], -12000, 12000), ms(g[26]), ms(g[28]),
                clamp(100 - Math.round(g[29] / 10), 0, 100), z.excl & 255, clamp(Math.abs(vib), 0, 255), clamp(Math.round(81.76 * Math.pow(2, (g[6] ? g[24] : g[22]) / 1200)), 1, 255), o.drums && !z.ls ? 1 : 0, o.v2f || 0]);
        }
        const nm = p.l1 !== undefined ? [p.l1, p.l2 || ''] : nameOf(p.label || p.name);
        pr.push({ l1: nm[0], l2: nm[1], fam: p.fam !== undefined ? p.fam : famOf(p), drums: o.drums ? 1 : 0, z0, nz: zs.length - z0, kb: Math.max(1, Math.round((dpos - d0) / 1024)) });
        if (opt.progress) opt.progress(pi + 1, list.length, dpos);
    });
    if (!pr.length) throw new Error('Nenhum timbre com som foi escolhido');
    const H = 48, P = 36, Z = 40, S = 24, op = H, oz = op + pr.length * P, os = oz + zs.length * Z, od = os + smps.length * S, size = (od + dpos + 3) & ~3, u = new Uint8Array(size), dv = new DataView(u.buffer);
    const wr = (o, s, n) => { for (let i = 0; i < n - 1 && i < s.length; i++) u[o + i] = s.charCodeAt(i) & 255; };
    dv.setUint32(0, 0x31424653, true); dv.setUint32(4, size, true); dv.setUint16(12, pr.length, true); dv.setUint16(14, zs.length, true); dv.setUint16(16, smps.length, true); dv.setUint16(18, 1, true);
    dv.setUint32(20, op, true); dv.setUint32(24, oz, true); dv.setUint32(28, os, true); dv.setUint32(32, od, true); wr(36, opt.name, 12);
    pr.forEach((p, i) => { const o = op + i * P; wr(o, p.l1, 14); wr(o + 14, p.l2, 14); u[o + 28] = p.fam; u[o + 29] = p.drums; dv.setUint16(o + 30, p.z0, true); dv.setUint16(o + 32, p.nz, true); dv.setUint16(o + 34, p.kb, true); });
    zs.forEach((z, i) => { const o = oz + i * Z; for (let k = 0; k < 4; k++) u[o + k] = z[k]; dv.setUint16(o + 4, z[4], true); dv.setInt16(o + 6, z[5], true); dv.setUint16(o + 8, z[6], true); dv.setInt8(o + 10, z[7]); u[o + 11] = z[8];
        for (let k = 0; k < 5; k++) dv.setUint16(o + 12 + 2 * k, z[9 + k], true); dv.setInt16(o + 22, z[14], true); dv.setUint16(o + 24, z[15], true); dv.setInt16(o + 26, z[16], true); dv.setUint16(o + 28, z[17], true); dv.setUint16(o + 30, z[18], true);
        for (let k = 0; k < 5; k++) u[o + 32 + k] = z[19 + k]; dv.setUint16(o + 38, z[24], true); });
    smps.forEach((s, i) => { const o = os + i * S; dv.setUint32(o, s.off, true); dv.setUint32(o + 4, s.len, true); dv.setUint32(o + 8, s.ls, true); dv.setUint32(o + 12, s.ll, true); dv.setInt16(o + 16, s.h1, true); dv.setInt16(o + 18, s.h2, true); dv.setUint32(o + 20, s.rate, true); });
    let q = od; for (const b of data) { u.set(b, q); q += b.length; }
    dv.setUint32(8, crc32(u, 12), true);
    return { bytes: u, report: { size, fits: size <= opt.budget, presets: pr, samples: smps.length, zones: zs.length, snr: smps.map((s) => s.snr) } };
}
function crc32(u, from) { let c = 0xFFFFFFFF; for (let i = from; i < u.length; i++) { c ^= u[i]; for (let k = 0; k < 8; k++) c = c & 1 ? (c >>> 1) ^ 0xEDB88320 : c >>> 1; } return (c ^ 0xFFFFFFFF) >>> 0; }
const api = { parseSF2, buildBank, crc32, nameOf, famOf };
if (typeof module !== 'undefined' && module.exports) module.exports = api; else root.SF2Conv = api;
})(typeof self !== 'undefined' ? self : this);
