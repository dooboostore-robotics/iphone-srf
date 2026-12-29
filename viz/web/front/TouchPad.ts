// <srf-iphone-touch>: the screen of a phone, to be pressed here with a mouse or with fingers. It draws what the node says is pressed, by whomever
import { elementDefine, eventBlurWindow, eventPointercancelDelegateLight, eventPointerdownDelegateLight, eventPointermoveDelegateLight, eventPointerupDelegateLight, eventVisibilitychangeDocument, onConnectedBody } from '@dooboostore/simple-web-component';

/** the shape of iphone_srf/touch.hpp: x 0 … width, y 0 … height */
export type Touch = { width: number; height: number; points: { id: number; x: number; y: number }[] };
export interface TouchPad extends HTMLElement {
  /** called when something changes, and every 0.1 s while pressed: a node that hears nothing takes the fingers away */
  press(touch: Touch): void;
  /** null = touches are off */
  show(touch: Touch | null): void;
  /** takes all fingers away */
  lift(): void;
}

const SIZE = { width: 390, height: 844 };
const REPEAT = 100;  // ms

export default (w: Window) => {
  const tagName = 'srf-iphone-touch';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class TouchPadImpl extends w.HTMLElement implements TouchPad {
    press!: TouchPad['press'];
    private readonly fingers = new Map<number, Touch['points'][number]>();  // by pointerId
    private timer = 0;

    @onConnectedBody
    render() {
      return `
        <style>
          srf-iphone-touch { display:block; }
          srf-iphone-touch .screen { position:relative; height:100%; aspect-ratio:${SIZE.width}/${SIZE.height}; margin:auto; box-sizing:border-box; border-radius:12px; background:#121821; box-shadow:0 0 0 1.5px #4a5a72 inset; cursor:crosshair; touch-action:none; user-select:none; -webkit-user-select:none; -webkit-touch-callout:none; }
          srf-iphone-touch.off .screen { opacity:.35; pointer-events:none; }
          srf-iphone-touch i { position:absolute; width:20px; height:20px; margin:-10px; box-sizing:border-box; border:2px solid #9ccbff; border-radius:50%; background:#4aa3ff99; pointer-events:none; }
        </style>
        <div class="screen"></div>
      `;
    }

    show(touch: Touch | null) {
      const screen = this.querySelector<HTMLElement>('.screen');
      if (!screen) return;
      this.classList.toggle('off', !touch);
      const points = touch?.points ?? [];
      while (screen.children.length > points.length) screen.lastElementChild!.remove();
      while (screen.children.length < points.length) screen.append(w.document.createElement('i'));
      points.forEach(({ x, y }, i) => Object.assign((screen.children[i] as HTMLElement).style, { left: `${x / touch!.width * 100}%`, top: `${y / touch!.height * 100}%` }));
    }

    lift() {
      if (!this.fingers.size) return;
      this.fingers.clear();
      this.send();
    }

    @eventPointerdownDelegateLight('.screen')
    onDown(event: PointerEvent) {
      if (event.button !== 0) return;
      event.preventDefault();
      this.querySelector('.screen')!.setPointerCapture(event.pointerId);  // goes on outside of the area too
      const used = new Set([...this.fingers.values()].map(({ id }) => id));
      let id = 0;
      while (used.has(id)) ++id;
      this.fingers.set(event.pointerId, { id, x: 0, y: 0 });
      this.move(event);
    }
    @eventPointermoveDelegateLight('.screen')
    onMove(event: PointerEvent) { if (this.fingers.has(event.pointerId)) this.move(event); }
    @eventPointerupDelegateLight('.screen')
    onUp(event: PointerEvent) { this.up(event); }
    @eventPointercancelDelegateLight('.screen')
    onCancel(event: PointerEvent) { this.up(event); }
    @eventBlurWindow
    onBlur() { this.lift(); }
    @eventVisibilitychangeDocument
    onHidden() { this.lift(); }

    private move(event: PointerEvent) {
      const area = this.querySelector('.screen')!.getBoundingClientRect(), finger = this.fingers.get(event.pointerId)!;
      const along = (at: number, from: number, length: number, size: number) => Math.round(Math.max(0, Math.min(1, (at - from) / length)) * size * 10) / 10;
      finger.x = along(event.clientX, area.left, area.width, SIZE.width);
      finger.y = along(event.clientY, area.top, area.height, SIZE.height);
      this.send();
    }
    private up(event: PointerEvent) { if (this.fingers.delete(event.pointerId)) this.send(); }

    private send() {
      clearInterval(this.timer);
      const touch = () => ({ ...SIZE, points: [...this.fingers.values()] });
      this.press(touch());
      this.timer = this.fingers.size ? window.setInterval(() => this.press(touch()), REPEAT) : 0;
    }
  }

  return tagName;
};
