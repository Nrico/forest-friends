// Added to the web meadow so the installer page can use it as a backdrop: simulation.html?backdrop
if (new URLSearchParams(location.search).has('backdrop')) {
  document.head.append(Object.assign(document.createElement('style'), { textContent: '#title,#ui{display:none!important}' }));
  const fit = layout;
  layout = function () { fit(); GROUND = H * 0.68 / K; };
  layout();
  // The installer asks everyone to jump when an install is done
  addEventListener('message', e => {
    if (e.source !== parent || e.origin !== location.origin || e.data?.type !== 'cheer') return;
    for (const a of ANIMALS) if (a.on && a.alt < 1) { startAction(a, a.type === 'bird' ? 'flap' : a.kind === 'rabbit' ? 'binky' : a.type === 'quad' ? 'prance' : 'nibble', true); say(a, '♥'); }
  });
  if (matchMedia('(prefers-reduced-motion:reduce)').matches) setTimeout(() => { frame = () => {}; }, 1500);
}
