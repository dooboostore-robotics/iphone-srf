// iPhone (iphone_srf, SensorStreamNode).
//   Main tab "iPhone": graphs of the IMU (acceleration, turning speed, orientation), of the GPS error (once there is a fix) and of how often each kind of data arrives,
//     the phone's attitude, and its picture while the color switch is on.
//   Right panel "iPhone": status, message, rates, sample age, clock offset, position, the topics to read, then one on/off button per kind of data (the node's
//     enable_* parameters through params/set; the state comes back in the same status).
// Module URL options: ?status=<diagnostics name> · ?node=<SensorStreamNode> · ?imu=<imu topic> · ?gps=<gps topic> · ?color=<compressed color topic>
import { t } from 'srf-viz/i18n';
import defineIphone, { STREAMS, type Iphone } from './Iphone.ts';
import defineIphoneView, { type IphoneView } from './IphoneView.ts';

const params = new URL(import.meta.url).searchParams;
const NAME = params.get('status') || 'iPhone';
const NODE = params.get('node') || 'sensor_stream';
const IMU_TOPIC = params.get('imu') || 'imu/data';
const GPS_TOPIC = params.get('gps') || 'gps/fix';
const COLOR_TOPIC = params.get('color') || 'color_image/compressed';
const KIND_IMAGE = 17;
const NO_DATA = 3000;  // ms

const DEGREES = 180 / Math.PI;
function rollPitchYaw({ x, y, z, w }: SrfViz.Messages[5]['orientation']) {
  return [Math.atan2(2 * (w * x + y * z), 1 - 2 * (x * x + y * y)), Math.asin(Math.max(-1, Math.min(1, 2 * (w * y - z * x)))),
    Math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z))].map((angle) => angle * DEGREES);
}

type Diagnostics = SrfViz.Messages[10];
type Imu = SrfViz.Messages[5];
type Fix = SrfViz.Messages[22];
type Image = SrfViz.Messages[17];
type Results = { results?: { successful: boolean; reason?: string }[] };
type IphoneHost = {
  onTopic(name: 'diagnostics', callback: (message: Diagnostics) => void): () => void;
  onTopic(name: string, callback: (image: Image) => void): () => void;
  rpc(method: 'params/set', params: { node: string; parameters: Record<string, unknown> }): Promise<Results>;
} & Parameters<HTMLElementTagNameMap['srf-topic-picker']['start']>[0];

function iphone(host: IphoneHost) {
  // ---- the device's last status: the panel, the tab and its notice all read it here ----
  let latest: Diagnostics['status'][number] | null = null;
  let at = 0;
  const fresh = () => !!latest && performance.now() - at <= NO_DATA;
  const get = (key: string) => (latest?.values || []).find((entry) => entry.key === key)?.value ?? '-';

  // ---- right panel: status, then the switches ----
  const body = host.addPanel('iPhone');
  const panel = document.createElement(defineIphone(window)) as Iphone;
  panel.about = NAME;
  panel.node = NODE;
  panel.toggle = async (stream) => {
    const [key, param, label] = STREAMS[stream], next = get(key) === 'off';
    const r = await host.rpc('params/set', { node: NODE, parameters: { [param]: next } })
      .catch((error): Results => ({ results: [{ successful: false, reason: error.message }] }));
    const result: Partial<NonNullable<Results['results']>[number]> = (r.results || [])[0] || {};
    host.toast?.(result.successful ? t((tr) => `${tr(label)}: ${next ? tr('iphone-srf.iphone.on') : tr('iphone-srf.iphone.off')}`) : t((tr) => `${tr(label)}: ${result.reason || tr('iphone-srf.iphone.failed_2')}`));
  };

  // ---- main tab: the graphs, the attitude, the picture while it is sent ----
  const view = host.addView({ id: 'iphone', title: 'iPhone' });
  const tab = document.createElement(defineIphoneView(window)) as IphoneView;
  const chart = document.createElement('srf-time-chart'), phone = document.createElement('srf-attitude');
  phone.box = [0.5, 1, 0.07];
  tab.chart = chart;
  tab.attitude = phone;
  view.panel.append(tab);
  const cells = {
    acceleration: chart.cell({ title: t('iphone-srf.common.acceleration'), unit: 'm/s²', lines: [{ name: 'x' }, { name: 'y' }, { name: 'z' }], minRange: 2 }),
    turning: chart.cell({ title: t('iphone-srf.common.turning'), unit: '°/s', lines: [{ name: 'x' }, { name: 'y' }, { name: 'z' }], minRange: 10, digits: 1 }),
    orientation: chart.cell({ title: t('iphone-srf.iphone.orientation'), unit: '°', lines: [{ name: 'roll' }, { name: 'pitch' }, { name: 'yaw' }], minRange: 10, wrap: 360, digits: 1 }),
    rate: chart.cell({ title: t('iphone-srf.iphone.messages_per_second'), unit: 'Hz', lines: STREAMS.map(([, , , line]) => line), gap: 3, minRange: 10, floor: 0, digits: 1 }),
    gps: chart.cell({ title: t('iphone-srf.iphone.gps_error'), unit: 'm', lines: [{ name: t('iphone-srf.iphone.sideways'), color: '#cdd6e4' }, { name: t('iphone-srf.iphone.upward'), color: '#f0b35a' }], gap: 5, minRange: 5, floor: 0, digits: 1, optional: true }),
  };

  // Why there is nothing to see, and what to do about it ('' = all is well)
  const trouble = () => {
    if (!fresh()) return t('iphone-srf.common.sends_no_values_check_that', NAME, NODE);
    if (get('connected') !== 'true') return t('iphone-srf.common.is_not_connected', NAME, latest!.message);
    if (get('imu_rate') === 'off') return t('iphone-srf.common.the_imu_is_off_turn');
    if (imu.available === false) return t('iphone-srf.iphone.nobody_publishes_now_choose_another_2', imu.topic, 'iPhone');
    return Number(get('imu_rate')) > 0 ? '' : latest!.message;
  };
  const pick = (options: Parameters<HTMLElementTagNameMap['srf-topic-picker']['start']>[1]) => {  // settings: which topics this tab reads, above the switches
    const picker = document.createElement('srf-topic-picker');
    picker.start(host, { qos: 'sensor', ...options });
    panel.pickers.push(picker);
    return picker;
  };
  const onImu = (message: Imu) => {
    if (!fresh()) return;  // another device of this robot may use the same topic
    const { stamp } = message.header, { orientation: q, angular, linear } = message;
    const known = q.x !== 0 || q.y !== 0 || q.z !== 0;  // exactly "no turn" = the phone gives no orientation
    cells.acceleration.push(stamp, [linear.x, linear.y, linear.z]);
    cells.turning.push(stamp, [angular.x, angular.y, angular.z].map((v) => v * DEGREES));
    cells.orientation.push(stamp, known ? rollPitchYaw(q) : []);
    phone.set(known ? q : null);
  };
  const imu = pick({ label: t('iphone-srf.iphone.imu_topic'), type: 'sensor_msgs/Imu', kind: 5, topic: IMU_TOPIC, key: 'iphone.imu', onMessage: onImu, onChange: () => chart.clear() });

  // The picture is heavy on Wi-Fi: received only while this tab is to be seen and the phone sends it
  let colorTopic = '';
  let receiving = false, drawing = false, colorAt = 0;
  const receive = () => {
    const wanted = view.panel.classList.contains('active') && fresh() && !['off', '-'].includes(get('color_rate'));
    tab.picture(wanted && performance.now() - colorAt <= NO_DATA);
    if (wanted === receiving) return;
    receiving = wanted;
    host.rpc(wanted ? 'topic/subscribe' : 'topic/unsubscribe', { name: colorTopic }).catch(() => { receiving = !wanted; });
  };
  new MutationObserver(receive).observe(view.panel, { attributes: true, attributeFilter: ['class'] });
  const onColor = async (image: Image) => {
    if (drawing || !receiving || image.encoding !== 'jpeg') return;
    colorAt = performance.now();
    drawing = true;
    try {
      const bitmap = await createImageBitmap(new Blob([image.data], { type: 'image/jpeg' }));
      tab.draw(bitmap);
      bitmap.close();
    } catch { /* a broken picture: the next one comes */ }
    drawing = false;
  };
  let stopColor: (() => void) | null = null;
  const listenColor = (topic: string) => {
    if (receiving) host.rpc('topic/unsubscribe', { name: colorTopic }).catch(() => {});
    receiving = false;
    stopColor?.();
    colorTopic = topic;
    host.registerTopic({ name: topic, kind: KIND_IMAGE, qos: 'sensor', subscribe: false }).catch(() => {});
    stopColor = host.onTopic(topic, onColor);
  };
  listenColor(pick({ label: t('iphone-srf.iphone.color_topic'), type: 'sensor_msgs/Image', kind: KIND_IMAGE, topic: COLOR_TOPIC, key: 'iphone.color', onChange: listenColor }).topic);

  // ---- position ----
  let fix: Fix | null = null, fixAt = 0;
  const onFix = (message: Fix) => {
    if (!fresh()) return;
    fix = message;
    fixAt = performance.now();
    const c = message.position_covariance_type > 0 ? message.position_covariance : null;
    cells.gps.push(message.header.stamp, c ? [Math.sqrt((c[0] + c[4]) / 2), Math.sqrt(c[8])] : []);
  };
  pick({ label: t('iphone-srf.iphone.gps_topic'), type: 'sensor_msgs/NavSatFix', kind: 22, topic: GPS_TOPIC, key: 'iphone.gps', onMessage: onFix, onChange: () => { fix = null; chart.clear(); } });
  body.append(panel);
  const place = () => {
    if (get('gps_rate') === 'off') return t('iphone-srf.iphone.off');
    if (!fix || performance.now() - fixAt > 5000) return '-';
    if (fix.status.status < 0) return t('iphone-srf.iphone.no_fix');
    const height = Number.isFinite(fix.altitude) ? ` · ${fix.altitude.toFixed(1)} m` : '';
    return `${fix.latitude.toFixed(6)}, ${fix.longitude.toFixed(6)}${height}`;
  };
  const show = () => {
    const reason = trouble();
    chart.notice(reason);
    if (reason) phone.set(null);
    receive();
    const live = fresh();
    panel.show(live ? latest : null, place());
    tab.show(live ? latest!.message || '' : '');
  };
  host.onTopic('diagnostics', (message) => {
    for (const item of (message.status || [])) {
      if (item.name !== NAME) continue;
      latest = item;
      at = performance.now();
      cells.rate.push(message.header.stamp, STREAMS.map(([key]) => Number(get(key))));  // "off" → a gap
      show();
    }
  });
  window.addEventListener('app-reference', () => { latest = null; fix = null; chart.clear(); show(); });  // several robots: show the one in focus
  setInterval(show, 1000);
  show();
}

export const plugins = { iphone };
