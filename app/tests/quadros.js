// SPDX-License-Identifier: MPL-2.0
// Monta um banco do usuario e os quadros SysEx para o simulador, inteiros e com defeitos.
const fs = require('fs'), C = require('../../ferramentas/sf2conv.js'), E = require('../../ferramentas/envio.js'), [, , sf2, out] = process.argv;
const b = fs.readFileSync(sf2), sf = C.parseSF2(b.buffer.slice(b.byteOffset, b.byteOffset + b.length));
const r = C.buildBank(sf, [73, 24, 40].map((p) => sf.presets.find((q) => q.prog === p && q.bank === 0)), { name: 'TESTE', rate: 18000, maxSec: 0.6 });
if (!r.report.fits) throw new Error('nao cabe: ' + r.report.size);
const save = (n, f) => fs.writeFileSync(out + '/' + n, Buffer.concat(f.map((q) => Buffer.from([q.length & 255, q.length >> 8, ...q]))));
const f = E.frames(r.bytes), dup = f.slice(); dup.splice(5, 0, f[4], f[4]); const bad = r.bytes.slice(); bad[5000] ^= 16; const skip = f.slice(); skip.splice(7, 1);
save('bom.syx', f); save('repetido.syx', dup); save('corrompido.syx', E.frames(bad)); save('faltando.syx', skip); save('pela-metade.syx', f.slice(0, f.length >> 1));
save('lixo.syx', [[0x7D, 0x53, 0x46], [0x7D, 0x53, 0x46, 3, 1, 2], [0x7D, 0x53, 0x46, 99], E.frames(new Uint8Array(200 * 1024))[0]]);
fs.writeFileSync(out + '/usuario.bank', r.bytes); console.log('banco de teste', r.report.size, 'B,', f.length, 'quadros');
