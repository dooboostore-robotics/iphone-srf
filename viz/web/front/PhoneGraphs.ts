import { t } from 'srf-viz/i18n';
import { STREAMS } from './Iphone.ts';
import type { Fix, Imu } from './PhoneHost.ts';

const LINES = STREAMS.filter(([, , , line]) => line);  // of the rate graph
const DEGREES = 180 / Math.PI;
function rollPitchYaw({ x, y, z, w }: Imu['orientation']) {
  return [Math.atan2(2 * (w * x + y * z), 1 - 2 * (x * x + y * y)), Math.asin(Math.max(-1, Math.min(1, 2 * (w * y - z * x)))),
    Math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z))].map((angle) => angle * DEGREES);
}

/** The IMU, how often each kind of data arrives and the GPS error of the last minute. They go on while the tab is not seen */
export class PhoneGraphs {
  readonly chart: HTMLElementTagNameMap['srf-viz-time-chart'];
  private readonly cells;

  constructor(document: Document) {
    const chart = this.chart = document.createElement('srf-viz-time-chart');
    this.cells = {
      acceleration: chart.cell({ title: t('iphone-srf.common.acceleration'), unit: 'm/s²', lines: [{ name: 'x' }, { name: 'y' }, { name: 'z' }], minRange: 2 }),
      turning: chart.cell({ title: t('iphone-srf.common.turning'), unit: '°/s', lines: [{ name: 'x' }, { name: 'y' }, { name: 'z' }], minRange: 10, digits: 1 }),
      orientation: chart.cell({ title: t('iphone-srf.iphone.orientation'), unit: '°', lines: [{ name: 'roll' }, { name: 'pitch' }, { name: 'yaw' }], minRange: 10, wrap: 360, digits: 1 }),
      rate: chart.cell({ title: t('iphone-srf.iphone.messages_per_second'), unit: 'Hz', lines: LINES.map(([, , , line]) => line!), gap: 3, minRange: 10, floor: 0, digits: 1 }),
      gps: chart.cell({ title: t('iphone-srf.iphone.gps_error'), unit: 'm', lines: [{ name: t('iphone-srf.iphone.sideways'), color: '#cdd6e4' }, { name: t('iphone-srf.iphone.upward'), color: '#f0b35a' }], gap: 5, minRange: 5, floor: 0, digits: 1, optional: true }),
    };
  }

  /** turn: how the phone is held, null = it does not say */
  imu({ header: { stamp }, linear, angular }: Imu, turn: Imu['orientation'] | null) {
    this.cells.acceleration.push(stamp, [linear.x, linear.y, linear.z]);
    this.cells.turning.push(stamp, [angular.x, angular.y, angular.z].map((v) => v * DEGREES));
    this.cells.orientation.push(stamp, turn ? rollPitchYaw(turn) : []);
  }

  /** rate: of one of STREAMS, by its key. NaN: a gap */
  rates(stamp: number, rate: (key: string) => number) { this.cells.rate.push(stamp, LINES.map(([key]) => rate(key))); }

  fix({ header, position_covariance: c, position_covariance_type }: Fix) {
    this.cells.gps.push(header.stamp, position_covariance_type > 0 ? [Math.sqrt((c[0] + c[4]) / 2), Math.sqrt(c[8])] : []);
  }
}
