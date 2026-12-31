// <iphone-srf-tab>: the main tab, the phones side by side, the folded ones below
import { elementDefine, onConnectedAfter, onConnectedBody } from '@dooboostore/simple-web-component';
import type { IphoneView } from './IphoneView.ts';

export interface IphoneTab extends HTMLElement {
  /** set before the element is on the page */
  phones: IphoneView[];
}

export default (w: Window) => {
  const tagName = 'iphone-srf-tab';
  if (w.customElements.get(tagName)) return tagName;

  @elementDefine(tagName, { window: w })
  class IphoneTabImpl extends w.HTMLElement implements IphoneTab {
    phones: IphoneView[] = [];

    @onConnectedBody
    render() {
      return `
        <style>
          iphone-srf-tab { position:absolute; inset:0; overflow:auto; background:#0b0f15; display:flex; flex-wrap:wrap; gap:8px; padding:8px; }
          iphone-srf-tab:has(.folded) { align-content:flex-start; }
          iphone-srf-tab:has(.folded) > :not(.folded) { min-height:max(700px, calc(100% - 52px)); }
        </style>
      `;
    }

    @onConnectedAfter
    fill() { this.append(...this.phones); }
  }

  return tagName;
};
