import qrcode from 'qrcode-generator';

/** The text of a Wi-Fi QR code: phone cameras offer to join the network when they scan it. */
export function wifiQr(ssid: string, pass: string): string {
  const esc = (s: string) => s.replace(/([\;,:"])/g, '\\$1');
  return pass ? `WIFI:T:WPA;S:${esc(ssid)};P:${esc(pass)};;` : `WIFI:T:nopass;S:${esc(ssid)};;`;
}

/** QR code as an SVG string (scales to its container). */
export function qrSvg(text: string): string {
  const q = qrcode(0, 'M');
  q.addData(text);
  q.make();
  return q.createSvgTag({ cellSize: 8, margin: 2, scalable: true });
}
