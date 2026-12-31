import { t } from 'srf-viz/i18n';
import type { Fix } from './PhoneHost.ts';

const NO_FIX = 5000;  // ms

/** Where the phone is, by its last GPS fix */
export class PhonePosition {
  private fix: Fix | null = null;
  private at = 0;

  take(fix: Fix) {
    this.fix = fix;
    this.at = performance.now();
  }
  forget() { this.fix = null; }

  text(): SrfViz.Said {
    const { fix } = this;
    if (!fix || performance.now() - this.at > NO_FIX) return '-';
    if (fix.status.status < 0) return t('iphone-srf.iphone.no_fix');
    const height = Number.isFinite(fix.altitude) ? ` · ${fix.altitude.toFixed(1)} m` : '';
    return `${fix.latitude.toFixed(6)}, ${fix.longitude.toFixed(6)}${height}`;
  }
}
