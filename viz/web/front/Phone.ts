// One phone: it reads what the phone's SensorStreamNode publishes under its prefix and fills its part of the tab (view) and of the panel (panel)
import { t } from 'srf-viz/i18n';
import { drawDepth } from 'srf-viz/util';
import defineIphone, { STREAMS, type Iphone } from './Iphone.ts';
import defineIphoneView, { VIEW_STREAMS, type IphoneView, type Stream } from './IphoneView.ts';
import { Pictures, type PictureHost } from './Pictures.ts';

const NO_DATA = 3000;  // ms

const DEGREES = 180 / Math.PI;
function rollPitchYaw({ x, y, z, w }: SrfViz.Messages[5]['orientation']) {
  return [Math.atan2(2 * (w * x + y * z), 1 - 2 * (x * x + y * y)), Math.asin(Math.max(-1, Math.min(1, 2 * (w * y - z * x)))),
    Math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z))].map((angle) => angle * DEGREES);
}

type Diagnostics = SrfViz.Messages[10];
type Imu = SrfViz.Messages[5];
type Fix = SrfViz.Messages[22];
type Text = SrfViz.Messages[2];
const KIND_STRING = 2;
const LINES = STREAMS.filter(([, , , line]) => line);  // of the rate graph
type Results = { results?: { successful: boolean; reason?: string }[] };
type Picker = HTMLElementTagNameMap['srf-viz-topic-picker'];
type Touch = Parameters<HTMLElementTagNameMap['srf-viz-touch-pad']['press']>[0];
export type PhoneHost = {
  onTopic(name: 'diagnostics', callback: (message: Diagnostics) => void): () => void;
  onTopic(name: `${string}touch`, callback: (message: Text) => void): () => void;
  rpc(method: 'params/set', params: { node: string; parameters: Record<string, unknown> }): Promise<Results>;
} & PictureHost & Parameters<Picker['start']>[0];

export class Phone {
  readonly view = document.createElement(defineIphoneView(window)) as IphoneView;
  readonly panel = document.createElement(defineIphone(window)) as Iphone;
  /** SensorStreamNode's name on `diagnostics` */
  private readonly name: string;
  private readonly node: string;
  private readonly chart = document.createElement('srf-viz-time-chart');
  private readonly attitude = document.createElement('srf-viz-attitude');
  private readonly touch = document.createElement('srf-viz-touch-pad');
  private readonly source = Math.random().toString(36).slice(2);  // this page, for the node: one viewer at a time has the screen
  private readonly cells = this.makeCells();
  private readonly color: Pictures;
  private readonly depth: Pictures;
  private readonly imu: Picker;
  private status: Diagnostics['status'][number] | null = null;
  private statusAt = 0;
  private fix: Fix | null = null;
  private fixAt = 0;

  /** visible: can the tab be seen? */
  constructor(private readonly host: PhoneHost, private readonly prefix: string, private readonly visible: () => boolean) {
    this.name = prefix || 'iPhone';
    this.node = this.topic('sensor_stream');
    this.attitude.box = [0.5, 1, 0.07];

    // what is off stays in the address: iphoneoff=<phones that are folded> · iphoneoff.<phone>=<color · depth · imu>
    const { view, panel } = this, off = (key: string) => host.router.getSearchParams().getAll(key), own = 'iphoneoff.' + this.name;
    view.label = this.name;
    view.open = panel.open = !off('iphoneoff').includes(this.name);
    for (const stream of VIEW_STREAMS) view.streams[stream] = !off(own).includes(stream);
    view.chart = this.chart;
    view.attitude = this.attitude;
    view.touch = this.touch;
    view.changed = () => {
      host.router.replaceUpsertSearchParam({ [own]: VIEW_STREAMS.filter((stream) => !view.streams[stream]) });
      this.receive();
    };
    view.fold = panel.fold = (open) => {
      this.touch.lift();
      view.setOpen(open), panel.setOpen(open);
      const others = off('iphoneoff').filter((name) => name !== this.name);
      host.router.replaceUpsertSearchParam({ iphoneoff: open ? others : [...others, this.name] });
      this.receive();
    };
    panel.about = this.name;
    panel.heading = prefix;
    panel.node = this.node;
    panel.toggle = (stream) => this.toggle(stream);

    this.color = new Pictures(host, async (image) => {
      if (image.encoding !== 'jpeg') throw new Error(image.encoding);
      const bitmap = await createImageBitmap(new Blob([image.data], { type: 'image/jpeg' })), canvas = view.canvas('color');
      canvas.width = bitmap.width, canvas.height = bitmap.height;
      canvas.getContext('2d')!.drawImage(bitmap, 0, 0);
      bitmap.close();
    });
    this.depth = new Pictures(host, (image) => drawDepth(view.canvas('depth'), image));

    // settings: which topics are read, above the switches
    this.imu = this.pick('imu', { label: t('iphone-srf.iphone.imu_topic'), type: 'sensor_msgs/Imu', kind: 5, topic: 'imu/data', listening: this.wants('imu'), onMessage: (message: Imu) => this.onImu(message), onChange: () => this.chart.clear() });
    this.color.listen(this.pick('color', { label: t('iphone-srf.iphone.color_topic'), type: 'sensor_msgs/Image', kind: 17, topic: 'color_image/compressed', onChange: (topic) => this.color.listen(topic) }).topic);
    this.depth.listen(this.pick('depth', { label: t('iphone-srf.iphone.depth_topic'), type: 'sensor_msgs/Image', kind: 17, topic: 'depth_image', onChange: (topic) => this.depth.listen(topic) }).topic);
    this.pick('gps', { label: t('iphone-srf.iphone.gps_topic'), type: 'sensor_msgs/NavSatFix', kind: 22, topic: 'gps/fix', onMessage: (message: Fix) => this.onFix(message), onChange: () => { this.fix = null; this.chart.clear(); } });
    this.touch.size = { width: 390, height: 844 };  // as include/iphone_srf/touch.hpp
    this.touch.press = (touch) => { if (this.fresh()) this.send(touch); };
    host.registerTopic({ name: this.topic('touch'), kind: KIND_STRING, qos: 'sensor', source: 'iPhone' }).catch(() => {});
    host.onTopic(this.topic('touch') as 'touch', (message) => { if (this.touches()) this.touch.show(JSON.parse(message.data)); });
    host.onTopic('diagnostics', (message) => this.onDiagnostics(message));
  }

  /** once a second, and whenever something changed: the texts, and which pictures are received */
  refresh() {
    const reason = this.trouble(), live = this.fresh();
    this.chart.notice(reason);
    if (reason) this.attitude.set(null);
    for (const [name, pictures] of [['color', this.color], ['depth', this.depth]] as const) {
      pictures.receive(this.visible() && this.wants(name) && live && !['off', '-'].includes(this.get(name + '_rate')));
      this.view.picture(name, pictures.fresh(NO_DATA));
    }
    this.panel.show(live ? this.status : null, this.place());
    this.view.show(live ? this.status : null);
    if (!this.touches()) this.touch.show(null);
  }

  /** another App is the reference now */
  forget() {
    this.status = this.fix = null;
    this.chart.clear();
    this.refresh();
  }

  /** does the node publish touches? */
  private touches() { return this.fresh() && !['off', '-'].includes(this.get('touch_rate')); }
  private send(touch: Touch) {
    const writer = new this.host.Writer();
    writer.str(JSON.stringify({ source: this.source, ...touch }));
    this.host.sendBinary(this.topic('touch_input'), KIND_STRING, writer.result());
  }
  private wants(stream: Stream) { return this.view.open && this.view.streams[stream]; }
  /** what is wanted has changed */
  private receive() {
    this.imu.listen(this.wants('imu'));
    this.refresh();
  }
  private topic(name: string) { return this.prefix ? `${this.prefix}/${name}` : name; }
  private fresh() { return !!this.status && performance.now() - this.statusAt <= NO_DATA; }
  private get(key: string) { return (this.status?.values || []).find((entry) => entry.key === key)?.value ?? '-'; }

  private pick(name: string, options: Omit<Parameters<Picker['start']>[1], 'key'>) {
    const picker = document.createElement('srf-viz-topic-picker');
    picker.start(this.host, { qos: 'sensor', ...options, topic: this.topic(options.topic), key: `${this.prefix || 'iphone'}.${name}` });
    this.panel.pickers.push(picker);
    return picker;
  }

  private makeCells() {
    const { chart } = this;
    return {
      acceleration: chart.cell({ title: t('iphone-srf.common.acceleration'), unit: 'm/s²', lines: [{ name: 'x' }, { name: 'y' }, { name: 'z' }], minRange: 2 }),
      turning: chart.cell({ title: t('iphone-srf.common.turning'), unit: '°/s', lines: [{ name: 'x' }, { name: 'y' }, { name: 'z' }], minRange: 10, digits: 1 }),
      orientation: chart.cell({ title: t('iphone-srf.iphone.orientation'), unit: '°', lines: [{ name: 'roll' }, { name: 'pitch' }, { name: 'yaw' }], minRange: 10, wrap: 360, digits: 1 }),
      rate: chart.cell({ title: t('iphone-srf.iphone.messages_per_second'), unit: 'Hz', lines: LINES.map(([, , , line]) => line!), gap: 3, minRange: 10, floor: 0, digits: 1 }),
      gps: chart.cell({ title: t('iphone-srf.iphone.gps_error'), unit: 'm', lines: [{ name: t('iphone-srf.iphone.sideways'), color: '#cdd6e4' }, { name: t('iphone-srf.iphone.upward'), color: '#f0b35a' }], gap: 5, minRange: 5, floor: 0, digits: 1, optional: true }),
    };
  }

  private async toggle(stream: number) {
    const [key, param, label] = STREAMS[stream], next = this.get(key) === 'off';
    const r = await this.host.rpc('params/set', { node: this.node, parameters: { [param]: next } })
      .catch((error): Results => ({ results: [{ successful: false, reason: error.message }] }));
    const result: Partial<NonNullable<Results['results']>[number]> = (r.results || [])[0] || {};
    this.host.toast?.(result.successful ? t((tr) => `${tr(label)}: ${next ? tr('iphone-srf.iphone.on') : tr('iphone-srf.iphone.off')}`) : t((tr) => `${tr(label)}: ${result.reason || tr('iphone-srf.iphone.failed_2')}`));
  }

  // Why there is nothing to see, and what to do about it ('' = all is well)
  private trouble() {
    if (!this.fresh()) return t('iphone-srf.common.sends_no_values_check_that', this.name, this.node);
    if (this.get('connected') !== 'true') return t('iphone-srf.common.is_not_connected', this.name, this.status!.message);
    if (this.get('imu_rate') === 'off') return t('iphone-srf.common.the_imu_is_off_turn');
    if (!this.wants('imu')) return t('iphone-srf.iphone.imu_not_received');
    if (this.imu.available === false) return t('iphone-srf.iphone.nobody_publishes_now_choose_another_2', this.imu.topic, 'iPhone');
    return Number(this.get('imu_rate')) > 0 ? '' : this.status!.message;
  }

  private place() {
    if (this.get('gps_rate') === 'off') return t('iphone-srf.iphone.off');
    const { fix } = this;
    if (!fix || performance.now() - this.fixAt > 5000) return '-';
    if (fix.status.status < 0) return t('iphone-srf.iphone.no_fix');
    const height = Number.isFinite(fix.altitude) ? ` · ${fix.altitude.toFixed(1)} m` : '';
    return `${fix.latitude.toFixed(6)}, ${fix.longitude.toFixed(6)}${height}`;
  }

  private onDiagnostics(message: Diagnostics) {
    for (const item of (message.status || [])) {
      if (item.name !== this.name) continue;
      this.status = item;
      this.statusAt = performance.now();
      this.cells.rate.push(message.header.stamp, LINES.map(([key]) => Number(this.get(key))));  // "off" → a gap
      this.refresh();
    }
  }

  private onImu(message: Imu) {
    if (!this.fresh()) return;  // another device of this robot may use the same topic
    const { stamp } = message.header, { orientation: q, angular, linear } = message;
    const known = q.x !== 0 || q.y !== 0 || q.z !== 0;  // exactly "no turn" = the phone gives no orientation
    this.cells.acceleration.push(stamp, [linear.x, linear.y, linear.z]);
    this.cells.turning.push(stamp, [angular.x, angular.y, angular.z].map((v) => v * DEGREES));
    this.cells.orientation.push(stamp, known ? rollPitchYaw(q) : []);
    this.attitude.set(known ? q : null);
  }

  private onFix(message: Fix) {
    if (!this.fresh()) return;
    this.fix = message;
    this.fixAt = performance.now();
    const c = message.position_covariance_type > 0 ? message.position_covariance : null;
    this.cells.gps.push(message.header.stamp, c ? [Math.sqrt((c[0] + c[4]) / 2), Math.sqrt(c[8])] : []);
  }
}
