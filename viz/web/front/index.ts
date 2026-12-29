// iPhones (iphone_srf, SensorStreamNode). One Phone (Phone.ts) for each prefix the app gave when it registered the plugin; without one, a single phone with the plain names.
//   Main tab "iPhone": the phones side by side, each with its color and depth picture, its attitude, and graphs of the IMU (acceleration, turning speed,
//     orientation), of how often each kind of data arrives and of the GPS error (once there is a fix). The box at the head folds a phone, then no pictures are received.
//   Right panel "iPhone": for each phone status, message, rates, sample age, clock offset, position, the topics to read, then one on/off button per kind of
//     data (the node's enable_* parameters through params/set; the state comes back in the same status).
// Module URL options: ?prefix=<SensorStreamNode's prefix>, once for each phone
import { Phone, type PhoneHost } from './Phone.ts';

const prefixes = new URL(import.meta.url).searchParams.getAll('prefix');

function iphone(host: PhoneHost) {
  const { panel } = host.addView({ id: 'iphone', title: 'iPhone' }), body = host.addPanel('iPhone');
  const phones = (prefixes.length ? prefixes : ['']).map((prefix) => new Phone(host, prefix, () => panel.classList.contains('active')));
  const sets = document.createElement('div');
  sets.className = 'iphone-sets';
  sets.append(...phones.map(({ view }) => view));
  panel.append(sets);
  body.append(...phones.map((phone) => phone.panel));
  const refresh = () => { for (const phone of phones) phone.refresh(); };
  new MutationObserver(refresh).observe(panel, { attributes: true, attributeFilter: ['class'] });  // the tab is shown or hidden
  window.addEventListener('app-reference', () => { for (const phone of phones) phone.forget(); });  // several robots: show the one in focus
  setInterval(refresh, 1000);
  refresh();
}

export const plugins = { iphone };
