import type { PhoneHost } from './PhoneHost.ts';

const KIND_STRING = 2;
type Pad = HTMLElementTagNameMap['srf-viz-touch-pad'];

/** The screen of the phone, to be pressed here: what is pressed goes to the node (touch_input), and what the node publishes (touch) is shown */
export class PhoneTouch {
  readonly pad: Pad;
  private readonly source = Math.random().toString(36).slice(2);  // this page, for the node: one viewer at a time has the screen

  /** there: does the phone send at all? publishes: also its touches? */
  constructor(private readonly host: PhoneHost, private readonly topic: (name: string) => string, there: () => boolean, private readonly publishes: () => boolean) {
    this.pad = host.window.document.createElement('srf-viz-touch-pad');
    this.pad.size = { width: 390, height: 844 };  // as include/iphone_srf/touch.hpp
    this.pad.press = (touch) => { if (there()) this.send(touch); };
    host.registerTopic({ name: topic('touch'), kind: KIND_STRING, qos: 'sensor', source: 'iPhone' }).catch(() => {});
    host.onTopic(topic('touch') as 'touch', ({ data }) => { if (publishes()) this.pad.show(JSON.parse(data)); });
  }

  /** nothing is shown when the node publishes none any more */
  refresh() { if (!this.publishes()) this.pad.show(null); }

  private send(touch: Parameters<Pad['press']>[0]) {
    const writer = new this.host.Writer();
    writer.str(JSON.stringify({ source: this.source, ...touch }));
    this.host.sendBinary(this.topic('touch_input'), KIND_STRING, writer.result());
  }
}
