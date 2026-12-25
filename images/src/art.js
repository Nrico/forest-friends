// Drawings for the README. The board is drawn to scale (units: 0.1 mm) from the maker's dimension sheet: 25.4 x 34.3 mm.
const INK = '#2b2a2e', FONT = `font-family="ui-rounded,'SF Pro Rounded','Trebuchet MS',sans-serif"`, S = `stroke="${INK}" stroke-width="4" stroke-linejoin="round"`;
const text = (x, y, s, size = 20, o = '') => `<text x="${x}" y="${y}" font-size="${size}" fill="${INK}" ${FONT} ${o}>${s}</text>`;
const art = (k, x, y, h, flip) => `<image href="../../installer/art/${k}.png" height="${h}" ${flip ? `transform="translate(${x} ${y}) scale(-1 1)"` : `x="${x}" y="${y}"`}/>`;
function board(shot, card) {
  let s = `<path d="M82 341v11h90v-11z" fill="#c9cbd2" ${S}/><rect x="6" y="290" width="16" height="30" rx="4" fill="#77757e" ${S}/>
  <path d="M40 0H214A40 40 0 0 1 254 40V333A10 10 0 0 1 244 343H29A10 10 0 0 1 19 333V276L0 267V40A40 40 0 0 1 40 0Z" fill="#fff" ${S}/>
  <circle cx="27" cy="35" r="9" fill="#d9e8cc" ${S}/><circle cx="227" cy="35" r="9" fill="#d9e8cc" ${S}/><rect x="180" y="12" width="22" height="18" rx="4" fill="#ffcf87" ${S}/>`;
  for (let i = 0; i < 8; i++) for (const x of [14, 240]) s += `<circle cx="${x}" cy="${77 + i * 25.4}" r="6" fill="#ffcf87" stroke="${INK}" stroke-width="3"/>`;
  s += `<rect x="38" y="52" width="178" height="206" rx="8" fill="${INK}"/>`;
  s += card ? card : shot ? `<image href="../../installer/previews/${shot}.png" x="51" y="92" width="152" height="152"/>` : `<rect x="51" y="92" width="152" height="152" fill="#55535c"/>`;
  for (const x of [57, 127, 197]) s += `<rect x="${x - 19}" y="278" width="38" height="44" rx="7" fill="#e4e5e9" ${S}/><circle cx="${x}" cy="300" r="10" fill="#f4838b" ${S}/>`;
  return s;
}
const line = d => `<path d="${d}" fill="none" stroke="${INK}" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/>`;
const dot = (x, y) => `<circle cx="${x}" cy="${y}" r="6" fill="#fff" stroke="${INK}" stroke-width="3"/>`;
const label = (x, y, head, sub, end) => text(x, y, head, 26, `font-weight="800" ${end ? 'text-anchor="end"' : ''}`) + sub.map((t, i) => text(x, y + 28 + i * 25, t, 20, end ? 'text-anchor="end"' : '')).join('');
const testCard = `<rect x="51" y="92" width="152" height="152" fill="#e8f0e6" stroke="#3f8a5b" stroke-width="7"/>` + [['Screen 2 of 3', 118, 11, 400], ['Clean edges?', 148, 19, 800], ['Press any', 182, 19, 800], ['button', 204, 19, 800]].map(([t, y, z, w]) => text(127, y, t, z, `text-anchor="middle" font-weight="${w}"`)).join('');
const noisy = () => { let s = `<rect x="51" y="92" width="152" height="152" fill="#e8f0e6" stroke="#3f8a5b" stroke-width="7"/>`, n = 9; const r = () => (n = n * 16807 % 2147483647) / 2147483647; for (let y = 0; y < 38; y++) for (let x = 0; x < 6; x++) s += `<rect x="${179 + x * 4}" y="${92 + y * 4}" width="4.2" height="4.2" fill="hsl(${r() * 360} 70% ${30 + r() * 50}%)"/>`; return s; };
const laptop = (x, y, k) => `<g transform="translate(${x} ${y}) scale(${k})"><rect width="380" height="250" rx="18" fill="#fff" ${S}/><rect x="18" y="18" width="344" height="214" rx="6" fill="#bfe3e6" stroke="${INK}" stroke-width="3"/><path d="M19.500 170C90 130 150 165 220 150S330 130 360.500 150V226A6 6 0 0 1 355 230H25A6 6 0 0 1 19.500 226Z" fill="#a3c588"/><rect x="38" y="38" width="150" height="112" rx="12" fill="#fff" ${S}/><rect x="54" y="58" width="100" height="12" rx="6" fill="${INK}"/><rect x="54" y="80" width="80" height="7" rx="3" fill="#b9b8bf"/><rect x="54" y="106" width="76" height="28" rx="14" fill="#ffcf87" ${S}/>${art('goat', 236, 88, 112)}<path d="M-32 252H412L388 282H-8Z" fill="#e4e5e9" ${S}/></g>`;
const step = (i, head, a, b) => { const x = 24 + i * 396; return `<rect x="${x}" y="24" width="372" height="500" rx="26" fill="#f4f8ec" ${S}/>` + text(x + 28, 420, head, 28, 'font-weight="800"') + text(x + 28, 454, a, 20) + text(x + 28, 480, b, 20); };
const PICS = {
  board: [1200, 760, '#bfe3e6', () => `<path d="M0 560C200 500 420 580 640 540S1040 500 1200 550V760H0Z" fill="#a3c588"/>` + art('rabbit', 60, 560, 170) + art('dove', 190, 632, 100) + `<g transform="translate(389 60) scale(1.66)">${board('deer')}</g>`
    + line('M330 330H470') + dot(470, 330) + label(318, 324, 'Screen', ['0.85 inch,', '128 × 128 pixels'], 1)
    + label(318, 110, 'Turn it around', ['The picture turns too'], 1)
    + line('M350 500H484V552') + dot(484, 558) + label(338, 480, 'Left button', ['Tap: next story', 'Hold: the whole world'], 1)
    + line('M860 100H706') + dot(706, 100) + label(872, 100, 'Light', ['Glows like the sky'])
    + line('M860 558H716') + dot(716, 558) + label(872, 566, 'Right button', ['Tap: zoom', 'Hold: call everyone together', 'Hold 5 seconds: pick the screen'])
    + line('M860 504H600V552') + dot(600, 558) + label(872, 462, 'Middle button', ['Tap: nudge the animal', 'Hold: send it to find food'])],
  steps: [1212, 548, '#a3c588', () => step(0, '1. Plug in and install', 'Open the page in Chrome or', 'Edge and press Install.') + laptop(66, 96, .74) + line('M322 304C352 330 330 356 300 356H286') + `<g transform="translate(286 330) rotate(90) scale(.2)">${board()}</g>`
    + step(1, '2. Choose the board', 'Pick “USB JTAG/serial debug', 'unit”, then press Connect.') + `<rect x="448" y="96" width="316" height="240" rx="18" fill="#fff" ${S}/>` + text(470, 138, 'Connect to a serial port', 21, 'font-weight="700"') + `<rect x="468" y="160" width="276" height="50" rx="10" fill="#ffcf87" stroke="${INK}" stroke-width="3"/>` + text(482, 192, 'USB JTAG/serial debug unit', 18, 'font-weight="700"') + `<rect x="624" y="270" width="120" height="44" rx="22" fill="#a3c588" stroke="${INK}" stroke-width="3"/>` + text(684, 299, 'Connect', 19, 'text-anchor="middle" font-weight="800"')
    + step(2, '3. Press when it’s clean', 'Press any button on the board', 'when the card has no speckles.') + `<g transform="translate(836 86) scale(.62)">${board(null, noisy())}</g><g transform="translate(1012 86) scale(.62)">${board(null, testCard)}</g>` + line('M880 334L936 362M936 334L880 362') + line('M1064 350L1084 366 1122 330')],
};
const [w, h, bg, draw] = PICS[new URLSearchParams(location.search).get('p')];
document.body.innerHTML = `<svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${h}" viewBox="0 0 ${w} ${h}" style="display:block"><rect width="${w}" height="${h}" fill="${bg}"/>${draw()}</svg>`;
