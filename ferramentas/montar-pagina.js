// SPDX-License-Identifier: MPL-2.0
// Monta as paginas, cada uma em um arquivo so: node ferramentas/montar-pagina.js PASTA
const fs = require('fs'), path = require('path'), d = __dirname + '/', r = (f) => fs.readFileSync(d + f, 'utf8'), out = process.argv[2];
const solto = (s) => s.replace(/^export\s+/gm, '').replace(/^import .*?;\n/gm, '');   // modulo -> texto de script
fs.mkdirSync(out, { recursive: true });
fs.writeFileSync(path.join(out, 'meus-sons.html'), r('pagina.src.html').replace('/*SF2CONV*/', () => r('sf2conv.js')).replace('/*ENVIO*/', () => r('envio.js')));
fs.writeFileSync(path.join(out, 'instalar.html'), r('instalar.src.html').replace('/*LIB*/', () => solto(r('../base/web/fm1pkg.js')) + solto(r('../base/web/fm1ota.js'))));
