import { DeviceStatus } from 'srf-viz/device_status';
import { t } from 'srf-viz/i18n';
import { drawDepth } from 'srf-viz/util';
import defineIphone, { STREAMS, type Iphone } from './Iphone.ts';
import defineIphoneView, { VIEW_STREAMS, type IphoneView, type Stream } from './IphoneView.ts';
import { PhoneGraphs } from './PhoneGraphs.ts';
import type { Fix, Image, Imu, PhoneHost } from './PhoneHost.ts';
import { PhonePosition } from './PhonePosition.ts';
import { PhoneTouch } from './PhoneTouch.ts';
import { Pictures } from './Pictures.ts';

const NO_DATA = 3000;  // ms
type Picker = HTMLElementTagNameMap['srf-viz-topic-picker'];

/** One phone: it reads what the phone's SensorStreamNode publishes under its prefix and fills its part of the tab (view) and of the panel (panel) */
export class Phone {
  readonly view: IphoneView;
  readonly panel: Iphone;
  /** SensorStreamNode's name on `diagnostics` */
  private readonly name: string;
  private readonly node: string;
  private readonly graphs: PhoneGraphs;
  private readonly attitude: HTMLElementTagNameMap['srf-viz-attitude'];
  private readonly position = new PhonePosition();
  private readonly touch: PhoneTouch;
  private readonly color: Pictures;
  private readonly depth: Pictures;
  private readonly imu: Picker;
  private readonly status: DeviceStatus;

  /** visible: can the tab be seen? */
  constructor(private readonly host: PhoneHost, private readonly prefix: string, private readonly visible: () => boolean) {
    const { window } = host, { document } = window;
    this.name = prefix || 'iPhone';
    this.node = this.topic('sensor_stream');
    this.graphs = new PhoneGraphs(document);
    this.attitude = Object.assign(document.createElement('srf-viz-attitude'), { box: [0.5, 1, 0.07] });
    this.touch = new PhoneTouch(host, (name) => this.topic(name), () => Boolean(this.status?.now), () => this.sends('touch_rate'));
    this.view = Object.assign(document.createElement(defineIphoneView(window)) as IphoneView, { label: this.name, chart: this.graphs.chart, attitude: this.attitude, touch: this.touch.pad });
    this.panel = Object.assign(document.createElement(defineIphone(window)) as Iphone, { about: this.name, heading: prefix, node: this.node, toggle: (stream: number) => this.toggle(stream) });
    this.keepChoices();
    this.color = new Pictures(host, (image) => this.drawColor(image));
    this.depth = new Pictures(host, (image) => drawDepth(this.view.canvas('depth'), image));
    this.imu = this.pickTopics();
    this.status = new DeviceStatus(host, this.name, (_, stamp) => this.heard(stamp));
  }

  /** once a second, and whenever something changed: the texts, and which pictures are received */
  refresh() {
    const { status, view } = this, { now } = status, trouble = this.trouble();
    this.graphs.chart.notice(trouble);
    if (trouble) this.attitude.set(null);
    for (const [name, pictures] of [['color', this.color], ['depth', this.depth]] as const) {
      pictures.receive(this.visible() && this.wants(name) && this.sends(name + '_rate'));
      view.picture(name, pictures.fresh(NO_DATA));
    }
    this.panel.show(now, status.value('gps_rate') === 'off' ? t('iphone-srf.iphone.off') : this.position.text());
    view.show(now);
    this.touch.refresh();
  }

  /** the tab is left: a finger that is still down on the screen of the phone is lifted */
  leave() { this.touch.pad.lift(); }

  /** another App is the reference now */
  forget() {
    this.position.forget();
    this.graphs.chart.clear();
    this.refresh();
  }

  private wants(stream: Stream) { return this.view.open && this.view.streams[stream]; }
  private topic(name: string) { return this.prefix ? `${this.prefix}/${name}` : name; }
  /** does the node publish it? */
  private sends(rate: string) { return Boolean(this.status?.now) && !['off', '-'].includes(this.status.value(rate)); }

  /** what is off stays in the address: iphoneoff=<phones that are folded> · iphoneoff.<phone>=<color · depth · imu> */
  private keepChoices() {
    const { view, panel, name } = this, { router } = this.host, off = (key: string) => router.getSearchParams().getAll(key), own = 'iphoneoff.' + name;
    view.open = panel.open = !off('iphoneoff').includes(name);
    for (const stream of VIEW_STREAMS) view.streams[stream] = !off(own).includes(stream);
    view.changed = () => {
      router.replaceUpsertSearchParam({ [own]: VIEW_STREAMS.filter((stream) => !view.streams[stream]) });
      this.receive();
    };
    view.fold = panel.fold = (open) => {
      this.touch.pad.lift();
      view.setOpen(open), panel.setOpen(open);
      const others = off('iphoneoff').filter((other) => other !== name);
      router.replaceUpsertSearchParam({ iphoneoff: open ? others : [...others, name] });
      this.receive();
    };
  }

  /** what is wanted has changed */
  private receive() {
    this.imu.listen(this.wants('imu'));
    this.refresh();
  }

  /** settings: which topics are read, above the switches. Returns the one of the IMU */
  private pickTopics() {
    const { chart } = this.graphs;
    const pick = (name: string, options: Omit<Parameters<Picker['start']>[1], 'key'>) => {
      const picker = this.host.window.document.createElement('srf-viz-topic-picker');
      picker.start(this.host, { qos: 'sensor', ...options, topic: this.topic(options.topic), key: `${this.prefix || 'iphone'}.${name}` });
      this.panel.pickers.push(picker);
      return picker;
    };
    const imu = pick('imu', { label: t('iphone-srf.iphone.imu_topic'), type: 'sensor_msgs/Imu', kind: 5, topic: 'imu/data', listening: this.wants('imu'), onMessage: (message: Imu) => this.onImu(message), onChange: () => chart.clear() });
    this.color.listen(pick('color', { label: t('iphone-srf.iphone.color_topic'), type: 'sensor_msgs/Image', kind: 17, topic: 'color_image/compressed', onChange: (topic) => this.color.listen(topic) }).topic);
    this.depth.listen(pick('depth', { label: t('iphone-srf.iphone.depth_topic'), type: 'sensor_msgs/Image', kind: 17, topic: 'depth_image', onChange: (topic) => this.depth.listen(topic) }).topic);
    pick('gps', { label: t('iphone-srf.iphone.gps_topic'), type: 'sensor_msgs/NavSatFix', kind: 22, topic: 'gps/fix', onMessage: (fix: Fix) => this.onFix(fix), onChange: () => { this.position.forget(); chart.clear(); } });
    return imu;
  }

  private async drawColor({ encoding, data }: Image) {
    if (encoding !== 'jpeg') throw new Error(encoding);
    const bitmap = await createImageBitmap(new Blob([data], { type: 'image/jpeg' })), canvas = this.view.canvas('color');
    canvas.width = bitmap.width, canvas.height = bitmap.height;
    canvas.getContext('2d')!.drawImage(bitmap, 0, 0);
    bitmap.close();
  }

  private async toggle(stream: number) {
    const [key, parameter, label] = STREAMS[stream], next = this.status.value(key) === 'off';
    const { results } = await this.host.callService('params/set', { node: this.node, parameters: { [parameter]: next } })
      .catch((error: Error) => ({ results: [{ successful: false, reason: error.message }] }));
    const result: Partial<SrfViz.ParameterResult> = results?.[0] ?? {};
    this.host.toast(t((tr) => `${tr(label)}: ${result.successful ? next ? tr('iphone-srf.iphone.on') : tr('iphone-srf.iphone.off') : result.reason || tr('iphone-srf.iphone.failed_2')}`));
  }

  /** Why there is nothing to see, and what to do about it ('' = all is well) */
  private trouble() {
    const { status, imu } = this, { now } = status;
    if (!now) return t('iphone-srf.common.sends_no_values_check_that', this.name, this.node);
    if (status.value('connected') !== 'true') return t('iphone-srf.common.is_not_connected', this.name, now.message);
    if (status.value('imu_rate') === 'off') return t('iphone-srf.common.the_imu_is_off_turn');
    if (!this.wants('imu')) return t('iphone-srf.iphone.imu_not_received');
    if (imu.available === false) return t('iphone-srf.iphone.nobody_publishes_now_choose_another_2', imu.topic, 'iPhone');
    return Number(status.value('imu_rate')) > 0 ? '' : now.message;
  }

  private heard(stamp: number) {
    if (!this.status) return;  // one that was there already, told while this is being made
    this.graphs.rates(stamp, (key) => Number(this.status.value(key)));  // "off" → a gap
    this.refresh();
  }

  private onImu(message: Imu) {
    if (!this.status?.now) return;  // another device of this robot may use the same topic
    const { orientation: q } = message, turn = q.x !== 0 || q.y !== 0 || q.z !== 0 ? q : null;  // exactly "no turn" = the phone gives no orientation
    this.graphs.imu(message, turn);
    this.attitude.set(turn);
  }

  private onFix(fix: Fix) {
    if (!this.status?.now) return;
    this.position.take(fix);
    this.graphs.fix(fix);
  }
}
