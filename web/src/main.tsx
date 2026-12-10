import { render } from 'preact';
import './ui/styles.css';
import { App } from './ui/App';
import { hub } from './hub';

render(<App />, document.getElementById('app')!);

// Demo build (VITE_DEMO=1): start on the simulator so every mode is playable straight away.
if (import.meta.env.VITE_DEMO) hub.connect('sim');
// Opened from the hub itself (QR code / captive portal / http://192.168.4.1): connect at once,
// nothing to tap. The spectator screen connects on its own.
else if (location.protocol === 'http:' && location.host && !['localhost', '127.0.0.1'].includes(location.hostname) && location.hash !== '#spectator') hub.connect('ws');

// Offline support for the hosted (https) version. Not available when served by the hub over http,
// and skipped inside embedded frames.
if ('serviceWorker' in navigator && window.isSecureContext && window.top === window.self && location.protocol === 'https:') {
  navigator.serviceWorker.register('./sw.js').catch(() => {});
}
