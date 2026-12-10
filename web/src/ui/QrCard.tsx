import { useMemo, useState } from 'preact/hooks';
import { hub } from '../hub';
import { qrSvg, wifiQr } from '../qr';
import { settings } from '../settings';
import { useStore } from '../store';

/**
 * Printable QR code for the hub's own network. Scanning it joins the network (no typing), and
 * the phone's "sign in to network" sheet opens the app, which connects by itself.
 */
export function QrCard() {
  const hubName = useStore(hub.state, (s) => (s.wifi?.mode === 'ap' ? s.wifi.ssid : '') || '');
  const last = useStore(settings, (s) => s.lastHubName || '');
  const [ssid, setSsid] = useState(hubName || last || 'SteelStrike-');
  const [pass, setPass] = useState('steelstrike');
  const name = ssid.trim();
  const valid = /^SteelStrike-[0-9A-F]{4}$/i.test(name) || (name.length > 0 && !name.endsWith('-'));
  const svg = useMemo(() => (valid ? qrSvg(wifiQr(name, pass)) : ''), [name, pass, valid]);

  const print = () => {
    const w = window.open('', '_blank');
    if (!w) return;
    w.document.write(`<!doctype html><title>Steel Strike QR</title><style>body{font:16px system-ui;text-align:center;margin:24px}svg{width:70mm;height:70mm}h1{font-size:22px;margin:8px}p{margin:4px}</style>
<h1>Steel Strike</h1>${svg}<p><b>Scan with the phone camera, tap Join.</b></p><p>The app opens and connects by itself.</p><p style="color:#555">Network ${name.replace(/</g, '&lt;')} · password ${pass.replace(/</g, '&lt;')} · or open http://192.168.4.1</p>`);
    w.document.close();
    w.focus();
    w.print();
  };

  return (
    <section class="panel stack" id="qr-card">
      <h2>Instant-start QR code</h2>
      <p class="muted" style="margin:0">
        Print this and tape it to the hub box or the shooting bench. Scan it with the phone camera and tap <b>Join</b>: the phone joins the hub’s network and the app opens and connects on its own. No passwords to type, no Bluetooth pairing.
      </p>
      <div class="row" style="align-items:flex-start;gap:16px;flex-wrap:wrap">
        <div class="qr" style="width:180px;height:180px;background:#fff;border-radius:8px;padding:4px" dangerouslySetInnerHTML={{ __html: svg }} aria-label={`QR code to join ${name}`} />
        <div class="stack" style="flex:1;min-width:200px">
          <label class="field">
            <span>Hub network name</span>
            <input type="text" id="qr-ssid" value={ssid} onInput={(e) => setSsid((e.target as HTMLInputElement).value)} />
            <small>It is “SteelStrike-” plus four characters; the hub says it in the Connect screen and the USB log.</small>
          </label>
          <label class="field">
            <span>Password</span>
            <input type="text" id="qr-pass" value={pass} onInput={(e) => setPass((e.target as HTMLInputElement).value)} />
          </label>
          <button class="btn" onClick={print} disabled={!valid}>
            Print QR code
          </button>
        </div>
      </div>
      <p class="muted small" style="margin:0">
        If the app doesn’t pop up after joining (some Android phones), open <code>http://192.168.4.1</code>. Without a phone at all, the hub plays on its own with spoken callouts.
      </p>
    </section>
  );
}
