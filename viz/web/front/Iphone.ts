// <iphone-srf-panel>: what the phone says about itself, as Phone.ts hands it over, the topics to read and one button per kind of data. It only says which one was pressed
import { elementDefine, eventClickDelegateLight, onConnectedAfter, onConnectedBody } from '@dooboostore/simple-web-component';
import { say, t } from 'srf-viz/i18n';
import { setLevel } from 'srf-viz/util';

export type Status = SrfViz.Messages[10]['status'][number];

export const STREAMS: [key: string, parameter: string, label: SrfViz.Said, line?: { name: SrfViz.Said; color: string }][] = [  // [diagnostics key ("off" when switched off), parameter, label, line of the rate graph]
  ['imu_rate', 'enable_imu', 'imu', { name: 'IMU', color: '#cdd6e4' }],
  ['color_rate', 'enable_color', t('iphone-srf.common.color'), { name: t('iphone-srf.common.color'), color: '#f0b35a' }],
  ['depth_rate', 'enable_depth', t('iphone-srf.common.depth'), { name: t('iphone-srf.common.depth'), color: '#b48cff' }],
  ['pointcloud_rate', 'enable_pointcloud', t('iphone-srf.common.point_cloud'), { name: t('iphone-srf.common.point_cloud'), color: '#2fa8b5' }],
  ['gps_rate', 'enable_gps', 'gps', { name: 'GPS', color: '#9ccc65' }],
  ['touch_rate', 'enable_touch', t('iphone-srf.iphone.touch')],  // no line: always the same
];

export interface Iphone extends HTMLElement {
  /** the names of the status and of the node, for the texts. These and the pickers are set before the element is on the page */
  about: string;
  /** above everything, to tell several phones apart, with the arrow that folds. '' = none */
  heading: string;
  /** the arrow only calls fold(): the phone in the main tab folds with it */
  open: boolean;
  fold(open: boolean): void;
  setOpen(open: boolean): void;
  node: string;
  pickers: HTMLElement[];
  /** the button of a stream (STREAMS) was pressed: it cannot be pressed again until this is done */
  toggle(stream: number): Promise<unknown>;
  /** null: nothing came for a while. place: where the phone is */
  show(status: Status | null, place: SrfViz.Said): void;
}

export const LEVELS = ['ok', 'warn', 'bad'];
/** the arrow that folds a phone, here and in the main tab: each may be on the page without the other */
export const FOLD_STYLE = `
          .iphone-fold { display:inline-flex; align-items:center; gap:8px; padding:3px 6px 3px 0; border:0; background:none; color:#e8eef8; font:inherit; font-weight:600; white-space:nowrap; cursor:pointer; }
          .iphone-fold::before { content:''; flex:none; width:7px; height:7px; margin:0 3px; border:solid currentColor; border-width:0 1.5px 1.5px 0; transform:translateY(-2px) rotate(45deg); }
          .iphone-fold[aria-expanded="false"]::before { transform:translateX(-2px) rotate(-45deg); }`;

export default (w: Window) => {
  const tagName = 'iphone-srf-panel';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class IphoneImpl extends w.HTMLElement implements Iphone {
    about = '';
    heading = '';
    open = true;
    fold!: Iphone['fold'];
    node = '';
    pickers: HTMLElement[] = [];
    toggle!: Iphone['toggle'];
    private status: Status | null = null;
    private place: SrfViz.Said = '-';

    @onConnectedBody
    render() {
      const row = (name: string, label: SrfViz.Said) => `<div class="field"><label>${label}</label><div class="value" data-value="${name}"></div></div>`;
      return `
        <style>
          iphone-srf-panel { display: contents; }
          ${FOLD_STYLE}
          iphone-srf-panel .phone { grid-column: 1 / -1; margin-top: 10px; padding-top: 10px; border-top: 1px solid #263041; }
          iphone-srf-panel .phone[hidden], iphone-srf-panel.folded > :not(.phone) { display: none; }
          iphone-srf-panel :is([data-value$=_rate], [data-value=turning], [data-value=acceleration]) { font-weight: 600; }
        </style>
        <div class="phone"><button type="button" class="iphone-fold"></button></div>
        ${row('status', t('iphone-srf.iphone.status'))}
        ${STREAMS.map(([key, , label]) => row(key, label)).join('')}
        ${row('turning', t('iphone-srf.common.turning'))}
        ${row('acceleration', t('iphone-srf.common.acceleration'))}
        ${row('bad', t('iphone-srf.common.bad_messages'))}
        ${row('age', t('iphone-srf.common.sample_age'))}
        ${row('clock', t('iphone-srf.common.clock_offset'))}
        ${row('position', t('iphone-srf.iphone.position'))}
        <div class="btn-row">${STREAMS.map(([, , label], i) => `<button type="button" data-stream="${i}">${label}</button>`).join('')}</div>
      `;
    }

    @onConnectedAfter
    fill() {
      const arrow = this.querySelector<HTMLElement>('.iphone-fold')!;
      arrow.textContent = this.heading;
      arrow.parentElement!.hidden = !this.heading;
      say(arrow, t('iphone-srf.iphone.fold_this_phone'), 'title');
      this.setOpen(this.open);
      this.querySelector('.btn-row')!.before(...this.pickers);
      STREAMS.forEach(([, parameter], i) => say(this.button(i), t('iphone-srf.iphone.parameter_2', this.node, parameter), 'title'));
      this.draw();
    }

    setOpen(open: boolean) {
      this.open = open;
      this.classList.toggle('folded', !open && !!this.heading);  // without a heading there would be no way back
      this.querySelector('.iphone-fold')?.setAttribute('aria-expanded', String(open));
    }

    show(status: Status | null, place: SrfViz.Said) {
      this.status = status;
      this.place = place;
      if (this.firstElementChild) this.draw();
    }

    private button(stream: number) { return this.querySelector<HTMLButtonElement>(`[data-stream="${stream}"]`)!; }

    private draw() {
      const write = (name: string, text: SrfViz.Said, level = '') => setLevel(this.querySelector<HTMLElement>(`[data-value=${name}]`)!, text, level);
      const { status } = this;
      if (!status) {
        write('status', t('iphone-srf.iphone.no_data_2', this.about));
        for (const name of [...STREAMS.map(([key]) => key), 'turning', 'acceleration', 'bad', 'age', 'clock', 'position']) write(name, '-');
        return;
      }
      const get = (key: string) => (status.values || []).find((entry) => entry.key === key)?.value ?? '-';
      write('status', status.message || '-', LEVELS[Math.min(status.level, 2)]);
      STREAMS.forEach(([key, , label], i) => {
        const off = get(key) === 'off';
        write(key, off ? t('iphone-srf.iphone.off') : `${get(key)} Hz`);
        say(this.button(i), off ? t('iphone-srf.iphone.on_3', label) : t('iphone-srf.iphone.off_3', label));
      });
      write('turning', `${get('angular_speed')} °/s`);
      write('acceleration', `${get('acceleration')} m/s²`);
      write('bad', get('bad_messages'));
      write('age', t('iphone-srf.common.s_connected', get('sample_age'), get('connected')));
      write('clock', get('clock_offset') === '-' ? '-' : `${Number(get('clock_offset')).toFixed(3)} s`);
      write('position', this.place);
    }

    @eventClickDelegateLight('.iphone-fold')
    onFold() { this.fold(!this.open); }

    @eventClickDelegateLight('[data-stream]')
    async onStream(event: Event) {
      const button = (event.target as HTMLElement).closest<HTMLButtonElement>('[data-stream]')!;
      button.disabled = true;
      await this.toggle(Number(button.dataset.stream));
      button.disabled = false;
    }
  }

  return tagName;
};
