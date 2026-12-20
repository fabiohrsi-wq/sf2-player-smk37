// SPDX-License-Identifier: MPL-2.0
// Monta app/assets/fabrica.bank a partir de um SF2 General MIDI (FluidR3_GM.sf2, licença MIT).
//   node ferramentas/banco-fabrica.js FluidR3_GM.sf2 app/assets/fabrica.bank
const fs = require('fs'), C = require('./sf2conv.js');
const b = fs.readFileSync(process.argv[2]), sf = C.parseSF2(b.buffer.slice(b.byteOffset, b.byteOffset + b.length));
const T = (prog, l1, l2, fam, opt, bank = 0) => Object.assign({ l1, l2, fam, opt }, sf.presets.find((p) => p.prog === prog && p.bank === bank) || (() => { throw new Error('falta o programa ' + prog); })());
const L = [
    T(0, 'Piano', 'de Cauda', 0, { span: 9, gain: 3.5, rate: 25000, maxSec: 0.88, rel: 900, cut: 12800, v2f: 3600 }),
    T(4, 'Piano', 'Elétrico', 0, { span: 14, gain: -1, rate: 20000, maxSec: 0.46, rel: 700, cut: 12600, v2f: 2600 }),
    T(6, 'Cravo', 'Antigo', 0, { span: 14, rate: 24000, maxSec: 0.45, rel: 400 }),
    T(11, 'Vibrafone', 'Suave', 0, { span: 12, gain: 3, rate: 20000, maxSec: 0.6, rel: 1500 }),
    T(19, 'Órgão', 'de Tubos', 1, { span: 18, gain: -2, rate: 22050, maxSec: 0.45, rel: 700 }),
    T(17, 'Órgão', 'de Jazz', 1, { span: 14, gain: -4, rate: 20000, maxSec: 0.4, rel: 120 }),
    T(48, 'Cordas', 'Lentas', 2, { span: 12, gain: 1, rate: 20000, maxSec: 0.65, rel: 1800 }),
    T(45, 'Pizzicato', 'de Cordas', 2, { span: 12, rate: 18000, maxSec: 0.3, rel: 600 }),
    T(52, 'Coro', 'Aberto', 3, { span: 14, rate: 18000, maxSec: 0.8, rel: 1600 }),
    T(53, 'Voz', 'Macia', 3, { span: 14, rate: 18000, maxSec: 0.6, rel: 1200 }),
    T(61, 'Metais', 'em Seção', 4, { span: 12, rate: 22050, maxSec: 0.55, rel: 400, cut: 12800, v2f: 3000 }),
    T(56, 'Trompete', 'Solo', 4, { span: 12, rate: 24000, maxSec: 0.6, rel: 300, cut: 13000, v2f: 2400 }),
    T(89, 'Pad', 'Quente', 5, { span: 12, gain: 6, rate: 18000, maxSec: 1.2, rel: 2800 }),
    T(80, 'Lead', 'Quadrado', 5, { span: 12, gain: -5, rate: 27000, maxSec: 0.4, rel: 200 }),
    T(33, 'Baixo', 'Dedilhado', 6, { span: 9, gain: -4, rate: 18000, maxSec: 0.7, rel: 250, cut: 12400, v2f: 2400 }),
    T(0, 'Kit', 'de Estúdio', 7, { drums: true, gain: 3, rate: 20000, maxSec: 0.18, klo: 35, khi: 57, secKeys: { 42: 0.1, 44: 0.1, 37: 0.1, 46: 0.35, 49: 0.6, 51: 0.4, 57: 0.3, 52: 0.4, 55: 0.35 } }, 128),
];
const r = C.buildBank(sf, L, { name: 'FÁBRICA', budget: 402 * 1024 });
for (const p of r.report.presets) console.log(String(p.kb).padStart(4) + ' KB  ' + String(p.nz).padStart(3) + ' zonas  ' + p.l1 + ' ' + p.l2);
const s = r.report.snr.slice().sort((a, b) => a - b); console.log('total', (r.report.size / 1024).toFixed(1), 'KB; amostras', s.length, '; SNR mín/mediana', s[0].toFixed(1), s[s.length >> 1].toFixed(1), r.report.fits ? 'cabe' : 'NÃO CABE');
fs.writeFileSync(process.argv[3], r.bytes); if (!r.report.fits) process.exit(1);
