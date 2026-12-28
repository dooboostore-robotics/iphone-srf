// <srf-iphone-view>: the main tab, the graphs and beside them how the phone is held and its picture. index.ts hands over the chart and the attitude, and the pictures
import { elementDefine, onConnectedAfter, onConnectedBody, query } from '@dooboostore/simple-web-component';

export interface IphoneView extends HTMLElement {
  /** set before the element is on the page */
  chart: HTMLElementTagNameMap['srf-time-chart'];
  attitude: HTMLElementTagNameMap['srf-attitude'];
  /** the line at the top */
  show(now: string): void;
  /** is there a picture now? */
  picture(on: boolean): void;
  draw(picture: ImageBitmap): void;
}

export default (w: Window) => {
  const tagName = 'srf-iphone-view';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class IphoneViewImpl extends w.HTMLElement implements IphoneView {
    chart!: IphoneView['chart'];
    attitude!: IphoneView['attitude'];
    private now = '';
    private on = false;
    @query('canvas.video') private video!: HTMLCanvasElement | null;
    @query('.now') private line!: HTMLElement | null;

    @onConnectedBody
    render() {
      return `
        <style>
          srf-iphone-view { position:absolute; inset:0; display:flex; flex-direction:column; background:#0b0f15; }
          .iphone-bar { flex:none; display:flex; align-items:center; gap:14px; padding:8px 12px; background:#121821; border-bottom:1px solid #263041; color:#8e9bb0; font-size:12px; }
          .iphone-bar .title { color:#e8eef8; font-weight:600; white-space:nowrap; }
          .iphone-bar .now { flex:1; min-width:0; overflow:hidden; text-overflow:ellipsis; white-space:nowrap; }
          .iphone-body { flex:1; min-height:0; display:flex; }
          .iphone-side { flex:none; width:260px; display:flex; flex-direction:column; gap:8px; padding:8px; border-left:1px solid #263041; }
          .iphone-side > div { flex:1; min-height:0; max-height:260px; }
          .iphone-side canvas.video { flex:none; width:100%; background:#000; }
          .iphone-side [hidden] { display:none; }
          @media (max-width: 900px) { .iphone-side { width:150px; } }
        </style>
        <div class="iphone-bar"><span class="title">iPhone</span><span class="now"></span></div>
        <div class="iphone-body"><div class="iphone-side"><div></div><canvas class="video" hidden></canvas></div></div>
      `;
    }

    @onConnectedAfter
    fill() {
      this.querySelector('.iphone-body')!.prepend(this.chart);
      this.querySelector('.iphone-bar')!.append(this.chart.controls);
      this.querySelector('.iphone-side > div')!.append(this.attitude);
      this.line!.textContent = this.now;
      this.video!.hidden = !this.on;
    }

    show(now: string) {
      this.now = now;
      if (this.line) this.line.textContent = now;
    }

    picture(on: boolean) {
      this.on = on;
      if (this.video) this.video.hidden = !on;
    }

    draw(picture: ImageBitmap) {
      const { video } = this;
      if (!video) return;
      if (video.width !== picture.width || video.height !== picture.height) { video.width = picture.width; video.height = picture.height; }
      video.getContext('2d')!.drawImage(picture, 0, 0);
    }
  }

  return tagName;
};
