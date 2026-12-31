// Module URL options: ?prefix=<SensorStreamNode's prefix>, once for each phone
import { IphonePlugin } from './IphonePlugin.ts';
import type { PhoneHost } from './PhoneHost.ts';

const prefixes = new URL(import.meta.url).searchParams.getAll('prefix');

export default { iphone: (host: PhoneHost) => new IphonePlugin(host, prefixes.length ? prefixes : ['']) };
