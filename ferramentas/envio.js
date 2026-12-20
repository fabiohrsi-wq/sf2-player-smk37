/* SPDX-License-Identifier: MPL-2.0 */
/* O envio do banco do usuario em SysEx (app/bank.c). No navegador com Web MIDI; no Node so monta os quadros (testes). */
(function (root) {
'use strict';
const ID = [0x7D, 0x53, 0x46], BLOCO = 448, n5 = (v) => [v & 127, v >>> 7 & 127, v >>> 14 & 127, v >>> 21 & 127, v >>> 28 & 15];
const pack = (d) => { const o = []; for (let i = 0; i < d.length; i += 7) { let h = 0; const c = []; for (let k = 0; k < 7 && i + k < d.length; k++) { h |= (d[i + k] >> 7) << k; c.push(d[i + k] & 127); } o.push(h, ...c); } return o; };
const begin = (size) => [...ID, 2, ...n5(size)], data = (b, off) => [...ID, 3, ...n5(off), ...pack(b.subarray(off, Math.min(b.length, off + BLOCO)))], end = () => [...ID, 4], who = () => [...ID, 1], wipe = () => [...ID, 5];
function frames(b) { const r = [begin(b.length)]; for (let o = 0; o < b.length; o += BLOCO) r.push(data(b, o)); r.push(end()); return r; }
const ERRO = { 1: 'quadro recusado', 2: 'o banco não cabe no teclado', 3: 'o teclado não conseguiu gravar', 4: 'a conferência falhou', 5: 'o envio foi interrompido' };
class Teclado {
    constructor(ent, sai) { this.ent = ent; this.sai = sai; this.wait = null; ent.onmidimessage = (e) => { const d = e.data; if (d[0] === 0xF0 && d[1] === 0x7D && d[2] === 0x53 && d[3] === 0x46 && this.wait && d[4] === (this.wait.cmd | 0x40)) { const w = this.wait; this.wait = null; clearTimeout(w.t); w.ok({ st: d[5], v: d[6] | d[7] << 7 | d[8] << 14 | d[9] << 21 }); } }; }
    ask(f, ms) { return new Promise((ok, no) => { this.wait = { cmd: f[3], ok, t: setTimeout(() => { this.wait = null; no(new Error('o teclado não respondeu')); }, ms) }; this.sai.send([0xF0, ...f, 0xF7]); }); }
    async sure(f, ms, vezes) { for (let k = 0; ; k++) try { return await this.ask(f, ms); } catch (e) { if (k + 1 >= vezes) throw e; } }
    static async achar() {
        const m = await navigator.requestMIDIAccess({ sysex: true }), ins = [...m.inputs.values()], outs = [...m.outputs.values()];
        for (const o of outs) { if (!/SF2|SMK/i.test(o.name)) continue; for (const i of ins) { if (i.name !== o.name && !/SF2|SMK/i.test(i.name)) continue; await Promise.all([i.open(), o.open()]); const t = new Teclado(i, o); try { const r = await t.ask(who(), 700); t.cap = r.v; t.nome = o.name; return t; } catch (e) { i.onmidimessage = null; } } }
        return null;
    }
    async enviar(b, prog) {
        const chk = (r) => { if (r.st) throw new Error(ERRO[r.st] || 'erro ' + r.st); return r; };
        chk(await this.sure(begin(b.length), 4000, 2));
        for (let o = 0; o < b.length; o += BLOCO) { chk(await this.sure(data(b, o), 2500, 4)); if (prog) prog(Math.min(1, (o + BLOCO) / b.length)); }
        return chk(await this.ask(end(), 5000)).v;      /* sem repetir: o segundo "fim" diria que nao ha envio */
    }
    async apagar() { return this.ask(wipe(), 4000); }
}
const api = { frames, Teclado, pack, n5 };
if (typeof module !== 'undefined' && module.exports) module.exports = api; else root.SF2Envio = api;
})(typeof self !== 'undefined' ? self : this);
