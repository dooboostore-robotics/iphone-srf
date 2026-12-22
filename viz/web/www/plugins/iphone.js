import { button, buttonRow, row, setLevel } from './util.js';

// iPhone panel (iphone_srf): the phone's diagnostics status from SensorStreamNode — level, message, rate of each kind of
// data, turning speed, acceleration, bad messages, sample age — and one on/off button per kind of data (the node's enable_*
// parameters through params/set; the state comes back in the same status).
// Module URL options: ?status=<diagnostics name> · ?node=<SensorStreamNode>
const params = new URL(import.meta.url).searchParams;
const NAME = params.get('status') || 'iPhone';
const NODE = params.get('node') || 'sensor_stream';
const LEVELS = ['ok', 'warn', 'bad'];
const STREAMS = [  // [diagnostics key ("off" when switched off), parameter, label]
  ['imu_rate', 'enable_imu', 'imu'],
  ['color_rate', 'enable_color', 'color'],
  ['depth_rate', 'enable_depth', 'depth'],
  ['pointcloud_rate', 'enable_pointcloud', 'point cloud'],
];

export function init(host) {
  const body = host.addPanel('iPhone');
  const status = row(body, 'status');
  const rates = STREAMS.map(([, , label]) => row(body, label));
  const turning = row(body, 'turning');
  const acceleration = row(body, 'acceleration');
  const bad = row(body, 'bad messages');
  const age = row(body, 'sample age');
  for (const node of [...rates, turning, acceleration]) node.style.fontWeight = '600';

  let latest = null;
  let at = 0;
  const buttons = buttonRow(body);
  const toggles = STREAMS.map(([key, param, label]) => {
    const b = button(buttons, label, async () => {
      const next = ((latest && latest.values) || []).some((entry) => entry.key === key && entry.value === 'off');
      b.disabled = true;
      const r = await host.rpc('params/set', { node: NODE, parameters: { [param]: next } })
        .catch((error) => ({ results: [{ successful: false, reason: error.message }] }));
      b.disabled = false;
      const result = (r.results || [])[0] || {};
      host.toast?.(result.successful ? `${label}: ${next ? 'on' : 'off'}` : `${label}: ${result.reason || 'failed'}`);
    });
    b.title = `${NODE} parameter ${param}`;
    return b;
  });
  const show = () => {
    if (!latest || performance.now() - at > 3000) {
      setLevel(status, `no data (${NAME})`);
      for (const node of [...rates, turning, acceleration, bad, age]) setLevel(node, '-');
      return;
    }
    const values = new Map((latest.values || []).map((entry) => [entry.key, entry.value]));
    const get = (key) => values.get(key) ?? '-';
    setLevel(status, latest.message || '-', LEVELS[Math.min(latest.level, 2)]);
    STREAMS.forEach(([key, , label], i) => {
      const off = get(key) === 'off';
      setLevel(rates[i], off ? 'off' : `${get(key)} Hz`);
      toggles[i].textContent = `${label} ${off ? 'on' : 'off'}`;
    });
    setLevel(turning, `${get('angular_speed')} °/s`);
    setLevel(acceleration, `${get('acceleration')} m/s²`);
    setLevel(bad, get('bad_messages'));
    setLevel(age, `${get('sample_age')} s · connected ${get('connected')}`);
  };
  host.onTopic('diagnostics', (message) => {
    for (const item of (message.status || [])) {
      if (item.name !== NAME) continue;
      latest = item;
      at = performance.now();
    }
    show();
  });
  window.addEventListener('robot-focus', () => { latest = null; show(); });  // several robots: show the one in focus
  setInterval(show, 1000);
  show();
}
