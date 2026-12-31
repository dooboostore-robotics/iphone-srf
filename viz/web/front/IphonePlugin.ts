import defineIphoneTab, { type IphoneTab } from './IphoneTab.ts';
import { Phone } from './Phone.ts';
import type { PhoneHost } from './PhoneHost.ts';

/**
 * iPhones (iphone_srf, SensorStreamNode). One Phone for each prefix the app gave when it registered the plugin; without one, a single phone with the plain names.
 *   Main tab "iPhone": the phones side by side, each with its color and depth picture, its attitude, and graphs of the IMU (acceleration, turning speed,
 *     orientation), of how often each kind of data arrives and of the GPS error (once there is a fix). The box at the head folds a phone, then no pictures are received.
 *   Right panel "iPhone": for each phone status, message, rates, sample age, clock offset, position, the topics to read, then one on/off button per kind of
 *     data (the node's enable_* parameters through params/set; the state comes back in the same status).
 */
export class IphonePlugin implements SrfViz.PluginDefinition {
  private readonly phones: Phone[];
  private viewed = false;  // the main tab
  private open = 0;        // how many of the main tab and the panel are seen
  private timer = 0;
  readonly main: SrfViz.PluginMain;
  readonly menu: SrfViz.PluginMenu;

  constructor(private readonly host: PhoneHost, prefixes: string[]) {
    const { window } = host, { document } = window;
    this.phones = prefixes.map((prefix) => new Phone(host, prefix, () => this.viewed));
    const tab = Object.assign(document.createElement(defineIphoneTab(window)) as IphoneTab, { phones: this.phones.map(({ view }) => view) });
    const panels = document.createElement('div');
    panels.style.display = 'contents';
    panels.append(...this.phones.map(({ panel }) => panel));
    this.main = { title: 'iPhone', factory: tab, connected: () => { this.viewed = true; this.watch(1); }, disconnected: () => { this.viewed = false; for (const phone of this.phones) phone.leave(); this.watch(-1); } };
    this.menu = { title: 'iPhone', factory: panels, connected: () => this.watch(1), disconnected: () => this.watch(-1) };
    host.references.subscribe(() => { for (const phone of this.phones) phone.forget(); });  // several robots: show the one in focus
  }

  /** what got old is told once a second, as long as the main tab or the panel is seen */
  private watch(change: 1 | -1) {
    const { window } = this.host, refresh = () => { for (const phone of this.phones) phone.refresh(); };
    this.open += change;
    window.clearInterval(this.timer);
    if (this.open) this.timer = window.setInterval(refresh, 1000);
    refresh();
  }
}
