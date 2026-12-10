import { describe, expect, it } from 'vitest';
import { qrSvg, wifiQr } from './qr';

describe('wifi qr', () => {
  it('encodes the hub network', () => {
    expect(wifiQr('SteelStrike-2934', 'steelstrike')).toBe('WIFI:T:WPA;S:SteelStrike-2934;P:steelstrike;;');
  });
  it('escapes special characters', () => {
    expect(wifiQr('a;b', 'p:"x"')).toBe('WIFI:T:WPA;S:a\\;b;P:p\\:\\"x\\";;');
    expect(wifiQr('open', '')).toBe('WIFI:T:nopass;S:open;;');
  });
  it('renders an svg', () => {
    const s = qrSvg(wifiQr('SteelStrike-2934', 'steelstrike'));
    expect(s.startsWith('<svg')).toBe(true);
    expect(s).toContain('path');
  });
});
