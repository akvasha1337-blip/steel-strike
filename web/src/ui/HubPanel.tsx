import { hub } from '../hub';
import type { HubSolo, SwitchLogic } from '../protocol';
import { settings } from '../settings';
import { useStore } from '../store';

const SOLO_MODES = [
  { id: 1, name: 'Callout drill', text: 'The voice calls a random target; hit it. Average reaction time.' },
  { id: 2, name: 'Rapid clear', text: 'Every target once, called one after another. Total time.' },
  { id: 3, name: 'Sequence', text: 'Hear the order before the beep, then shoot it. Total time.' },
  { id: 4, name: 'Timed challenge', text: 'Called targets keep coming until time runs out. Score.' },
];

const LOGIC: { value: SwitchLogic; label: string; help: string }[] = [
  { value: 'closes', label: 'Hit = switch closes', help: 'Switch is open while the plate rests; a hit presses it closed.' },
  { value: 'opens', label: 'Hit = switch opens for a moment', help: 'Switch is pressed (closed) while the plate rests; a hit lets it open briefly.' },
  { value: 'auto', label: 'Auto (learn the rest state)', help: 'Whatever each switch reads at power-on and at every start is “rest”; any change is a hit. Works with either wiring.' },
];

/** Sensor type and the hub's own games + speaker, for wired hubs that report them. */
export function HubPanel() {
  const st = useStore(hub.state, (s) => ({ status: s.status, input: s.input, solo: s.solo, speaker: s.speaker, last: s.lastSolo }));
  const plates = useStore(settings, (s) => s.targetCount);
  if (st.status !== 'connected' || (!st.input && !st.solo)) return null;
  const setSolo = (patch: Partial<HubSolo>) => hub.send({ c: 'solo', ...patch });
  const input = st.input;
  const solo = st.solo;

  return (
    <div class="grid2">
      {input && (
        <section class="panel stack" id="input-panel">
          <h2>Target sensors</h2>
          <label class="field">
            <span>Sensor type</span>
            <select id="input-type" value={input.type} onChange={(e) => hub.send({ c: 'input', type: (e.target as HTMLSelectElement).value as any })}>
              <option value="switch">Switch (microswitch / contact) — pins 32, 33, 27, 14, 16, 17</option>
              <option value="piezo">Piezo (vibration) — pins VP, VN, 34, 35, 32, 33</option>
            </select>
          </label>
          {input.type === 'switch' && (
            <>
              <fieldset class="field" style="border:0;padding:0;margin:0">
                <span>When does a hit count?</span>
                {LOGIC.map((l) => (
                  <label class="check" key={l.value} style="align-items:flex-start">
                    <input type="radio" name="sw-logic" id={`sw-logic-${l.value}`} checked={input.logic === l.value} onChange={() => hub.send({ c: 'input', type: 'switch', logic: l.value })} />
                    <span>
                      <b>{l.label}</b>
                      <br />
                      <small class="muted">{l.help}</small>
                    </span>
                  </label>
                ))}
              </fieldset>
              <label class="field">
                <span>
                  Minimum pulse <b class="tabnum">{input.pulseMs} ms</b>
                </span>
                <select id="sw-pulse" value={String(input.pulseMs)} onChange={(e) => hub.send({ c: 'input', type: 'switch', pulseMs: Number((e.target as HTMLSelectElement).value) })}>
                  {[0.2, 0.5, 1, 2, 5, 10, 20].map((v) => (
                    <option key={v} value={String(v)}>
                      {v} ms{v === 1 ? ' (default)' : ''}
                    </option>
                  ))}
                </select>
                <small>The switch must stay in the hit position at least this long. Raise it if vibration from other plates makes false hits; lower it if light hits are missed.</small>
              </label>
            </>
          )}
          <p class="muted small" style="margin:0">Changing these restarts the hub (about 3 s); the app reconnects by itself.</p>
        </section>
      )}
      {solo && (
        <section class="panel stack" id="solo-panel">
          <h2>Hub speaker & standalone games</h2>
          <label class="check">
            <input type="checkbox" id="solo-on" checked={solo.on} onChange={(e) => setSolo({ on: (e.target as HTMLInputElement).checked })} />
            Play without a phone: the hub runs the game and calls targets on its speaker whenever no app is connected
          </label>
          <label class="field">
            <span>Speaker volume {solo.volume}%</span>
            <input type="range" id="solo-volume" min={0} max={100} step={5} value={solo.volume} onChange={(e) => setSolo({ volume: Number((e.target as HTMLInputElement).value) })} />
          </label>
          <div class="row">
            <button class="btn sm" onClick={() => hub.send({ c: 'say', sound: 'test', ids: [1, 2, 3] })}>
              Test speaker
            </button>
            <label class="field" style="grid-template-columns:auto auto;align-items:center;margin-left:auto">
              <span>Targets in use</span>
              <select id="solo-targets" value={solo.targets} onChange={(e) => setSolo({ targets: Number((e.target as HTMLSelectElement).value) })}>
                {[1, 2, 3, 4, 5, 6].map((n) => (
                  <option key={n} value={n}>
                    {n}
                  </option>
                ))}
              </select>
            </label>
          </div>
          {solo.targets !== plates && <div class="note">The hub plays with {solo.targets} targets, this app with {plates}. Set both to the number of plates you have.</div>}
          <label class="field">
            <span>Standalone mode</span>
            <select id="solo-mode" value={solo.mode} onChange={(e) => setSolo({ mode: Number((e.target as HTMLSelectElement).value) })}>
              {SOLO_MODES.map((m) => (
                <option key={m.id} value={m.id}>
                  {m.id}. {m.name} — {m.text}
                </option>
              ))}
            </select>
          </label>
          <div class="grid3" style="gap:8px">
            <label class="field">
              <span>Callout drill calls</span>
              <input type="number" id="solo-rounds" min={1} max={50} value={solo.rounds} onChange={(e) => setSolo({ rounds: Number((e.target as HTMLInputElement).value) })} />
            </label>
            <label class="field">
              <span>Sequence length</span>
              <input type="number" id="solo-seq" min={2} max={8} value={solo.seqLen} onChange={(e) => setSolo({ seqLen: Number((e.target as HTMLInputElement).value) })} />
            </label>
            <label class="field">
              <span>Timed challenge (s)</span>
              <input type="number" id="solo-timed" min={10} max={120} step={5} value={solo.timedS} onChange={(e) => setSolo({ timedS: Number((e.target as HTMLInputElement).value) })} />
            </label>
          </div>
          <p class="muted small" style="margin:0">
            Without a phone: the hub says the mode. Shoot target N to pick mode N (1–4), shoot the same target again to start. BOOT or the start button: press = start/stop, hold 1 s = next mode.
          </p>
        </section>
      )}
    </div>
  );
}
