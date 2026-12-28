// iPhone (iphone_srf, SensorStreamNode).
//   Main tab "iPhone": graphs of the IMU (acceleration, turning speed, orientation), of the GPS error (once there is a fix) and of how often each kind of data arrives,
//     the phone's attitude, and its picture while the color switch is on.
//   Right panel "iPhone": status, message, rates, sample age, clock offset, position, the topics to read, then one on/off button per kind of data (the node's
//     enable_* parameters through params/set; the state comes back in the same status).
// Module URL options: ?status=<diagnostics name> · ?node=<SensorStreamNode> · ?imu=<imu topic> · ?gps=<gps topic> · ?color=<compressed color topic>
import { say, t } from 'srf-viz/i18n';
import { button, buttonRow, element, row, setLevel } from 'srf-viz/util';

const params = new URL(import.meta.url).searchParams;
const NAME = params.get('status') || 'iPhone';
const NODE = params.get('node') || 'sensor_stream';
const IMU_TOPIC = params.get('imu') || 'imu/data';
const GPS_TOPIC = params.get('gps') || 'gps/fix';
const COLOR_TOPIC = params.get('color') || 'color_image/compressed';
const KIND_IMAGE = 17;
const LEVELS = ['ok', 'warn', 'bad'];
const NO_DATA = 3000;  // ms
const STREAMS: [key: string, parameter: string, label: SrfViz.Said, line: { name: SrfViz.Said; color: string }][] = [  // [diagnostics key ("off" when switched off), parameter, label, line of the rate graph]
  ['imu_rate', 'enable_imu', 'imu', { name: 'IMU', color: '#cdd6e4' }],
  ['color_rate', 'enable_color', t('iphone-srf.common.color'), { name: t('iphone-srf.common.color'), color: '#f0b35a' }],
  ['depth_rate', 'enable_depth', t('iphone-srf.common.depth'), { name: t('iphone-srf.common.depth'), color: '#b48cff' }],
  ['pointcloud_rate', 'enable_pointcloud', t('iphone-srf.common.point_cloud'), { name: t('iphone-srf.common.point_cloud'), color: '#2fa8b5' }],
  ['gps_rate', 'enable_gps', 'gps', { name: 'GPS', color: '#9ccc65' }],
];

const STYLE = `
.iphone-tab { position:absolute; inset:0; display:flex; flex-direction:column; background:#0b0f15; }
.iphone-bar { flex:none; display:flex; align-items:center; gap:14px; padding:8px 12px; background:#121821; border-bottom:1px solid #263041; color:#8e9bb0; font-size:12px; }
.iphone-bar .title { color:#e8eef8; font-weight:600; white-space:nowrap; }
.iphone-bar .now { flex:1; min-width:0; overflow:hidden; text-overflow:ellipsis; white-space:nowrap; }
.iphone-body { flex:1; min-height:0; display:flex; }
.iphone-side { flex:none; width:260px; display:flex; flex-direction:column; gap:8px; padding:8px; border-left:1px solid #263041; }
.iphone-side > div { flex:1; min-height:0; max-height:260px; }
.iphone-side canvas.video { flex:none; width:100%; background:#000; }
.iphone-side [hidden] { display:none; }
@media (max-width: 900px) { .iphone-side { width:150px; } }
`;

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
  const status = row(body, t('iphone-srf.iphone.status'));
  const rates = STREAMS.map(([, , label]) => row(body, label));
  const turning = row(body, t('iphone-srf.common.turning'));
  const acceleration = row(body, t('iphone-srf.common.acceleration'));
  const bad = row(body, t('iphone-srf.common.bad_messages'));
  const age = row(body, t('iphone-srf.common.sample_age'));
  const clock = row(body, t('iphone-srf.common.clock_offset'));
  for (const node of [...rates, turning, acceleration]) node.style.fontWeight = '600';
  const position = row(body, t('iphone-srf.iphone.position'));
  const buttons = buttonRow(body);
  const toggles = STREAMS.map(([key, param, label]) => {
    const b = button(buttons, label, async () => {
      const next = get(key) === 'off';
      b.disabled = true;
      const r = await host.rpc('params/set', { node: NODE, parameters: { [param]: next } })
        .catch((error): Results => ({ results: [{ successful: false, reason: error.message }] }));
      b.disabled = false;
      const result: Partial<NonNullable<Results['results']>[number]> = (r.results || [])[0] || {};
      host.toast?.(result.successful ? t((tr) => `${tr(label)}: ${next ? tr('iphone-srf.iphone.on') : tr('iphone-srf.iphone.off')}`) : t((tr) => `${tr(label)}: ${result.reason || tr('iphone-srf.iphone.failed_2')}`));
    });
    say(b, t('iphone-srf.iphone.parameter_2', NODE, param), 'title');
    return b;
  });

  // ---- main tab: the graphs, the attitude, the picture while it is sent ----
  if (!document.getElementById('iphone-style')) {
    const style = element('style', '', STYLE);
    style.id = 'iphone-style';
    document.head.append(style);
  }
  const view = host.addView({ id: 'iphone', title: 'iPhone' });
  const tab = element('div', 'iphone-tab'), bar = element('div', 'iphone-bar'), now = element('span', 'now'), content = element('div', 'iphone-body');
  tab.append(bar, content);
  view.panel.append(tab);
  const chart = document.createElement('srf-time-chart');
  content.append(chart);
  bar.append(element('span', 'title', 'iPhone'), now, chart.controls);
  const cells = {
    acceleration: chart.cell({ title: t('iphone-srf.common.acceleration'), unit: 'm/s²', lines: [{ name: 'x' }, { name: 'y' }, { name: 'z' }], minRange: 2 }),
    turning: chart.cell({ title: t('iphone-srf.common.turning'), unit: '°/s', lines: [{ name: 'x' }, { name: 'y' }, { name: 'z' }], minRange: 10, digits: 1 }),
    orientation: chart.cell({ title: t('iphone-srf.iphone.orientation'), unit: '°', lines: [{ name: 'roll' }, { name: 'pitch' }, { name: 'yaw' }], minRange: 10, wrap: 360, digits: 1 }),
    rate: chart.cell({ title: t('iphone-srf.iphone.messages_per_second'), unit: 'Hz', lines: STREAMS.map(([, , , line]) => line), gap: 3, minRange: 10, floor: 0, digits: 1 }),
    gps: chart.cell({ title: t('iphone-srf.iphone.gps_error'), unit: 'm', lines: [{ name: t('iphone-srf.iphone.sideways'), color: '#cdd6e4' }, { name: t('iphone-srf.iphone.upward'), color: '#f0b35a' }], gap: 5, minRange: 5, floor: 0, digits: 1, optional: true }),
  };
  const side = element('div', 'iphone-side'), pose = element('div');
  side.append(pose);
  content.append(side);
  const phone = document.createElement('srf-attitude');
  phone.box = [0.5, 1, 0.07];
  pose.append(phone);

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
    buttons.before(picker);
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
  const video = element('canvas', 'video');
  video.hidden = true;
  side.append(video);
  let receiving = false, drawing = false, colorAt = 0;
  const receive = () => {
    const wanted = view.panel.classList.contains('active') && fresh() && !['off', '-'].includes(get('color_rate'));
    video.hidden = !wanted || performance.now() - colorAt > NO_DATA;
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
      if (video.width !== bitmap.width || video.height !== bitmap.height) { video.width = bitmap.width; video.height = bitmap.height; }
      video.getContext('2d')!.drawImage(bitmap, 0, 0);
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
    if (!fresh()) {
      setLevel(status, t('iphone-srf.iphone.no_data_2', NAME));
      for (const node of [...rates, turning, acceleration, bad, age, position, clock]) setLevel(node, '-');
      now.textContent = '';
      return;
    }
    setLevel(status, latest!.message || '-', LEVELS[Math.min(latest!.level, 2)]);
    STREAMS.forEach(([key, , label], i) => {
      const off = get(key) === 'off';
      setLevel(rates[i], off ? t('iphone-srf.iphone.off') : `${get(key)} Hz`);
      say(toggles[i], off ? t('iphone-srf.iphone.on_3', label) : t('iphone-srf.iphone.off_3', label));
    });
    setLevel(turning, `${get('angular_speed')} °/s`);
    setLevel(acceleration, `${get('acceleration')} m/s²`);
    setLevel(bad, get('bad_messages'));
    setLevel(age, t('iphone-srf.common.s_connected', get('sample_age'), get('connected')));
    setLevel(clock, get('clock_offset') === '-' ? '-' : `${Number(get('clock_offset')).toFixed(3)} s`);
    setLevel(position, place());
    now.textContent = latest!.message || '';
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
