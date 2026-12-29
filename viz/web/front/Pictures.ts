// The pictures of one topic, drawn on one canvas. They are heavy on Wi-Fi: received only while they are wanted
export type Image = SrfViz.Messages[17];
export type PictureHost = { onTopic(name: string, callback: (image: Image) => void): () => void } & SrfViz.Host;

const KIND_IMAGE = 17;

export class Pictures {
  private topic = '';
  private receiving = false;
  private drawing = false;
  private at = -Infinity;
  private stop?: () => void;

  /** draw: rejects when the picture cannot be read */
  constructor(private readonly host: PictureHost, private readonly draw: (image: Image) => Promise<void>) {}

  /** from another topic from now on */
  listen(topic: string) {
    if (this.receiving) this.host.rpc('topic/unsubscribe', { name: this.topic }).catch(() => {});
    this.receiving = false;
    this.stop?.();
    this.topic = topic;
    this.host.registerTopic({ name: topic, kind: KIND_IMAGE, qos: 'sensor', subscribe: false }).catch(() => {});
    this.stop = this.host.onTopic(topic, (image) => { void this.show(image); });
  }

  receive(wanted: boolean) {
    if (wanted === this.receiving) return;
    this.receiving = wanted;
    this.host.rpc(wanted ? 'topic/subscribe' : 'topic/unsubscribe', { name: this.topic }).catch(() => { this.receiving = !wanted; });
  }

  /** did one come within this time (ms)? */
  fresh(within: number) { return this.receiving && performance.now() - this.at <= within; }

  private async show(image: Image) {
    if (this.drawing || !this.receiving) return;
    this.drawing = true;
    try {
      await this.draw(image);
      this.at = performance.now();
    } catch { /* a broken picture: the next one comes */ }
    this.drawing = false;
  }
}
