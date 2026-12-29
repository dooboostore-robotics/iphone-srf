// <srf-iphone-view>: one phone in the main tab: its pictures, how it is held, and the graphs below. Phone.ts hands over the chart and the attitude and draws on the canvases
import { elementDefine, eventChangeDelegateLight, eventClickDelegateLight, onConnectedAfter, onConnectedBody } from '@dooboostore/simple-web-component';
import { say, t } from 'srf-viz/i18n';
import { LEVELS, STREAMS, type Status } from './Iphone.ts';
import type { TouchPad } from './TouchPad.ts';

export type PictureName = 'color' | 'depth';
export type Stream = PictureName | 'imu';
export const VIEW_STREAMS: readonly Stream[] = ['color', 'depth', 'imu'];

export interface IphoneView extends HTMLElement {
  /** All of these are set before the element is on the page */
  label: string;
  /** false = folded to its head. The arrow only calls fold(): the panel folds with it */
  open: boolean;
  fold(open: boolean): void;
  setOpen(open: boolean): void;
  /** what is received on this page. The boxes change it, then changed() is called */
  streams: Record<Stream, boolean>;
  changed(): void;
  touch: TouchPad;
  chart: HTMLElementTagNameMap['srf-time-chart'];
  attitude: HTMLElementTagNameMap['srf-attitude'];
  canvas(name: PictureName): HTMLCanvasElement;
  /** is there such a picture now? */
  picture(name: PictureName, there: boolean): void;
  /** the head. null: nothing came for a while */
  show(status: Status | null): void;
}

export default (w: Window) => {
  const tagName = 'srf-iphone-view';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class IphoneViewImpl extends w.HTMLElement implements IphoneView {
    label = '';
    open = true;
    fold!: IphoneView['fold'];
    streams: Record<Stream, boolean> = { color: true, depth: true, imu: true };
    changed!: IphoneView['changed'];
    chart!: IphoneView['chart'];
    attitude!: IphoneView['attitude'];
    touch!: IphoneView['touch'];
    private canvases = { color: w.document.createElement('canvas'), depth: w.document.createElement('canvas') };

    @onConnectedBody
    render() {
      const pane = (name: Stream, title: SrfViz.Said, content: string) => `<figure data-pane="${name}"><label><input type="checkbox" data-stream="${name}"><span>${title}</span></label><div class="${name}">${content}</div></figure>`;
      const none = '<span class="none">-</span>';
      return `
        <style>
          .iphone-sets { position:absolute; inset:0; overflow:auto; background:#0b0f15; display:flex; flex-wrap:wrap; gap:8px; padding:8px; }
          .iphone-sets:has(.folded) { align-content:flex-start; }
          .iphone-sets:has(.folded) > :not(.folded) { min-height:max(700px, calc(100% - 52px)); }
          srf-iphone-view { flex:1 1 370px; display:flex; flex-direction:column; min-width:0; min-height:700px; container-type:inline-size; background:#0b0f15; border:1px solid #263041; border-radius:6px; overflow:hidden; }
          srf-iphone-view.folded { flex:0 0 100%; order:1; min-height:0; }
          srf-iphone-view.folded > :not(.iphone-head) { display:none; }
          srf-iphone-view.folded .tc-controls { display:none; }
          .iphone-head { flex:none; display:flex; flex-wrap:wrap; align-items:center; gap:4px 12px; padding:6px 10px; background:#121821; border-bottom:1px solid #263041; color:#8e9bb0; font-size:12px; }
          srf-iphone-view label { cursor:pointer; }
          .iphone-fold { display:inline-flex; align-items:center; gap:8px; padding:3px 6px 3px 0; border:0; background:none; color:#e8eef8; font:inherit; font-weight:600; white-space:nowrap; cursor:pointer; }
          .iphone-fold::before { content:''; flex:none; width:7px; height:7px; margin:0 3px; border:solid currentColor; border-width:0 1.5px 1.5px 0; transform:translateY(-2px) rotate(45deg); }
          .iphone-fold[aria-expanded="false"]::before { transform:translateX(-2px) rotate(-45deg); }
          .iphone-head .stat { min-width:0; overflow:hidden; text-overflow:ellipsis; white-space:nowrap; }
          .iphone-head .rates { flex:1 1 auto; text-align:right; font-variant-numeric:tabular-nums; }
          .iphone-pictures { flex:none; display:grid; grid-template-columns:1fr 1fr auto; gap:8px; padding:8px; }
          .iphone-pictures [data-pane=imu] { grid-column:span 2; }
          .iphone-pictures .touch-pane { grid-area:1 / 3 / span 2; }
          .iphone-pictures figcaption { flex:none; padding:4px 8px; border-bottom:1px solid #263041; color:#e8eef8; font-size:12px; font-weight:600; line-height:20px; }
          .iphone-pictures .touch { flex:none; height:286px; padding:6px; box-sizing:border-box; }
          @container (min-width:700px) {
            .iphone-pictures { grid-template-columns:1fr 1fr minmax(100px,.6fr) auto; }
            .iphone-pictures [data-pane=imu] { grid-column:auto; }
            .iphone-pictures .touch-pane { grid-area:1 / 4; }
            .iphone-pictures .touch { height:250px; }
          }
          .iphone-pictures figure { margin:0; min-width:0; min-height:0; display:flex; flex-direction:column; background:#121821; border:1px solid #263041; border-radius:6px; overflow:hidden; }
          .iphone-pictures label { flex:none; display:flex; align-items:center; gap:6px; padding:4px 8px; border-bottom:1px solid #263041; color:#e8eef8; font-size:12px; font-weight:600; white-space:nowrap; }
          .iphone-pictures figure > div { flex:1 1 auto; min-height:120px; position:relative; background:#000; }
          .iphone-pictures :is(.color, .depth) { aspect-ratio:4/3; max-height:280px; }
          .iphone-pictures :is(.imu, .touch) { background:#0b0f15; }
          .iphone-pictures .touch > * { height:100%; }
          @media (max-width:600px) {
            .iphone-pictures .touch-pane { grid-area:3 / 1 / auto / span 2; }
            .iphone-pictures .touch { height:370px; }
          }
          .iphone-pictures :is(.color, .depth) canvas { position:absolute; inset:0; width:100%; height:100%; object-fit:contain; }
          .iphone-pictures .none { position:absolute; inset:0; display:grid; place-items:center; color:#667286; }
          .iphone-pictures figure:not(.there) :is(.color, .depth) canvas, .iphone-pictures .there .none { display:none; }
        </style>
        <div class="iphone-head"><button type="button" class="iphone-fold"></button><span class="stat state"></span><span class="stat rates"></span></div>
        <div class="iphone-pictures">${pane('color', t('iphone-srf.common.color'), none)}${pane('depth', t('iphone-srf.common.depth'), none)}${pane('imu', 'IMU', '')}<figure class="touch-pane"><figcaption>${t('iphone-srf.iphone.touch')}</figcaption><div class="touch"></div></figure></div>
      `;
    }

    @onConnectedAfter
    fill() {
      const arrow = this.querySelector<HTMLElement>('.iphone-fold')!;
      arrow.textContent = this.label;
      say(arrow, t('iphone-srf.iphone.fold_this_phone'), 'title');
      this.querySelector('.iphone-head')!.append(this.chart.controls);
      for (const name of VIEW_STREAMS) {
        const tick = this.pane(name).querySelector('input')!;
        tick.checked = this.streams[name];
        say(tick.parentElement!, t('iphone-srf.iphone.receive_on_this_page'), 'title');
        this.pane(name).querySelector(`.${name}`)!.append(name === 'imu' ? this.attitude : this.canvases[name]);
      }
      this.querySelector('.touch')!.append(this.touch);
      this.append(this.chart);
      this.setOpen(this.open);
    }

    setOpen(open: boolean) {
      this.open = open;
      this.classList.toggle('folded', !open);
      this.querySelector('.iphone-fold')?.setAttribute('aria-expanded', String(open));
    }

    canvas(name: PictureName) { return this.canvases[name]; }
    picture(name: PictureName, there: boolean) { if (this.firstElementChild) this.pane(name).classList.toggle('there', there); }

    show(status: Status | null) {
      if (!this.firstElementChild) return;
      const state = this.querySelector<HTMLElement>('.state')!, get = (key: string) => status?.values?.find((entry) => entry.key === key)?.value ?? '-';
      state.className = `stat state ${status ? LEVELS[Math.min(status.level, 2)] : 'warn'}`;
      say(state, status ? status.message || '-' : t('iphone-srf.iphone.no_data_2', this.label));
      const rates = STREAMS.filter(([key, , , line]) => line && !['off', '-'].includes(get(key)));
      say(this.querySelector<HTMLElement>('.rates')!, status ? t((tr) => [get('connection'), ...rates.map(([key, , , line]) => `${tr(line!.name)} ${Math.round(Number(get(key)))}`)].join(' · ') + (rates.length ? ' Hz' : '')) : '');
    }

    private pane(name: Stream) { return this.querySelector<HTMLElement>(`[data-pane=${name}]`)!; }

    @eventClickDelegateLight('.iphone-fold')
    onFold() { this.fold(!this.open); }

    @eventChangeDelegateLight('[data-stream]')
    onReceive(event: Event) {
      const box = event.target as HTMLInputElement;
      this.streams[box.dataset.stream as Stream] = box.checked;
      this.changed();
    }
  }

  return tagName;
};
