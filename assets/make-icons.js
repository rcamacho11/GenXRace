// GenXRace icon: outline helmet in side view, facing right, with one circle of binary on the
// left side between the back of the shell and the visor: X in ASCII (01011000), twice round.
//   genxrace-icon.svg       ink (#1F2421) lines on transparent, for light surfaces (NavRail)
//   genxrace-icon-dark.svg  white lines on transparent, for dark surfaces
//   genxrace-app-icon.svg   white lines on a matcha accent (#7FA86A) rounded square (exe, taskbar)
// Usage: node make-icons.js (writes next to this file)
const fs = require('fs'), path = require('path'), dir = __dirname;
const SHELL = 'M56 184 C40 130 62 62 132 52 C182 45 216 72 226 112 L230 150 C232 168 226 182 210 186 L72 192 C62 192 57 189 56 184 Z';
const VISOR = 'M136 100 C164 92 200 94 226 108 L228 140 C204 146 168 146 146 142 C130 139 126 106 136 100 Z';
const circle = (cx, cy, r) => `M${cx - r} ${cy} a${r} ${r} 0 1 1 ${2 * r} 0 a${r} ${r} 0 1 1 ${-2 * r} 0`;
const CIRCLE = { cx: 95, cy: 120, r: 18 };
const SWIRLS = [circle(CIRCLE.cx, CIRCLE.cy, CIRCLE.r)];
function drawing(ink, id) {
  const defs = SWIRLS.map((d, i) => `<path id="s${id}${i}" d="${d}"/>`).join('');
  const text = SWIRLS.map((_, i) => `<text><textPath href="#s${id}${i}" textLength="${(2 * Math.PI * CIRCLE.r).toFixed(1)}" lengthAdjust="spacing">${'01011000'.repeat(2)}</textPath></text>`).join('\n      ');
  return `
  <defs><clipPath id="c${id}"><path clip-rule="evenodd" d="${SHELL} ${VISOR}"/></clipPath>${defs}</defs>
  <g clip-path="url(#c${id})" font-family="Consolas, Roboto Mono, monospace" font-weight="700" font-size="11" fill="${ink}" letter-spacing="0">
      ${text}
  </g>
  <g fill="none" stroke="${ink}" stroke-linecap="round" stroke-linejoin="round">
    <path d="${SHELL}" stroke-width="8"/>
    <path d="${VISOR}" stroke-width="7"/>
  </g>`;
}
function svg(ink, tile, id) {
  const bg = tile ? `\n  <rect width="256" height="256" rx="56" fill="${tile}"/>` : '';
  const d = drawing(ink, id);
  const g = `<g transform="translate(-8 10)">${d}\n  </g>`; // centres the drawing in 256 x 256
  return `<svg xmlns="http://www.w3.org/2000/svg" width="256" height="256" viewBox="0 0 256 256">\n  <title>GenXRace</title>${bg}\n  ${g}\n</svg>\n`;
}
const out = {
  'genxrace-app-icon.svg': svg('#FFFFFF', '#7FA86A', 'a'),
  'genxrace-icon.svg': svg('#1F2421', null, 'c'),
  'genxrace-icon-dark.svg': svg('#FFFFFF', null, 'd'),
};
for (const [f, s] of Object.entries(out)) fs.writeFileSync(path.join(dir, f), s);
const row = '<div class="row">' + [256, 96, 48, 32, 16].map(n => `<img src="genxrace-app-icon.svg" width="${n}" height="${n}">`).join('') + '</div>';
fs.writeFileSync(path.join(dir, 'preview.html'), `<html><body style="margin:0;background:#F3F5F0"><style>.row{display:flex;gap:24px;align-items:center;padding:20px}</style><div class="row"><img src="genxrace-app-icon.svg" width="512"></div>${row}<div class="row" style="background:#fff"><img src="genxrace-icon.svg" width="96"><img src="genxrace-icon.svg" width="32"></div></body></html>`);
console.log('ok');

const mk = (inner) => `<svg xmlns="http://www.w3.org/2000/svg" width="512" height="512" viewBox="0 0 256 256"><defs><clipPath id="c"><path clip-rule="evenodd" d="${SHELL} ${VISOR}"/></clipPath>${SWIRLS.map((d,i)=>`<path id="s${i}" d="${d}"/>`).join('')}</defs>${inner}</svg>`;
const tx = (i) => `<g clip-path="url(#c)" font-family="Consolas, Roboto Mono, monospace" font-weight="700" font-size="11"><text><textPath href="#s${i}">${'01011000'.repeat(2)}</textPath></text></g>`;
const layers = SWIRLS.map((_, i) => mk(tx(i)));
layers.push(mk(`<g fill="none" stroke="#000" stroke-width="8"><path d="${SHELL}"/></g><path d="${VISOR}" fill="none" stroke="#000" stroke-width="7"/>`));
fs.writeFileSync(path.join(dir, 'check.html'), `<html><body><pre id=o>run</pre><script>
const L=${JSON.stringify(layers)};
Promise.all(L.map(s=>new Promise(r=>{const i=new Image();i.onload=()=>{const c=document.createElement('canvas');c.width=c.height=512;const x=c.getContext('2d');x.drawImage(i,0,0);const d=x.getImageData(0,0,512,512).data;const m=new Uint8Array(512*512);for(let k=0;k<m.length;k++)m[k]=d[k*4+3]>40;
// dilate by 2px (1 unit) so near-touching counts
const g=new Uint8Array(m.length);for(let y=2;y<510;y++)for(let X=2;X<510;X++){let v=0;for(let a=-2;a<=2&&!v;a++)for(let b=-2;b<=2;b++)if(m[(y+a)*512+X+b]){v=1;break}g[y*512+X]=v}r(g)};i.src='data:image/svg+xml;base64,'+btoa(s)}))).then(M=>{let out=[];for(let a=0;a<M.length;a++)for(let b=a+1;b<M.length;b++){let n=0;for(let k=0;k<M[a].length;k++)if(M[a][k]&&M[b][k])n++;if(n){let sx=0,sy=0;for(let k=0;k<M[a].length;k++)if(M[a][k]&&M[b][k]){sx+=k%512;sy+=(k/512|0)}out.push((a==M.length-1?'outline':a)+'x'+(b==M.length-1?'outline':b)+':'+n+'@'+Math.round(sx/n/2)+','+Math.round(sy/n/2))}}document.getElementById('o').textContent='RESULT '+(out.join(' ')||'none')});
</script></body></html>`);
