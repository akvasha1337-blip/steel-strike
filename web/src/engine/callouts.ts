/**
 * Mandatory target callouts. Every mode marks plates "active" (shoot) or "noshoot"; each time a
 * plate becomes one of those, the voice calls it. Plates that change in the same moment (all
 * plates at the beep, a new pair in Timed Challenge) are collected and spoken as one phrase.
 */
export type CalloutKind = 'shoot' | 'noshoot';

export interface Callout {
  /** Text for the phone's speech synthesis. */
  text: string;
  /** Plates to hit (empty when the call is "all targets"). */
  ids: number[];
  all: boolean;
  noShoot: number[];
}

export function listWords(words: string[]): string {
  if (words.length <= 1) return words.join('');
  return `${words.slice(0, -1).join(', ')} and ${words[words.length - 1]}`;
}

/** Build the spoken phrase. nameOf gives the plate's spoken name (its number by default). */
export function buildCallout(shoot: number[], noShoot: number[], allIds: number[], nameOf: (id: number) => string = String): Callout | null {
  const s = [...new Set(shoot)].sort((a, b) => a - b);
  const n = [...new Set(noShoot)].filter((id) => !s.includes(id)).sort((a, b) => a - b);
  if (!s.length && !n.length) return null;
  const all = s.length > 1 && allIds.length > 1 && allIds.every((id) => s.includes(id));
  const parts: string[] = [];
  if (all) parts.push('All targets');
  else if (s.length) parts.push(listWords(s.map(nameOf)));
  if (n.length) parts.push(`No shoot ${listWords(n.map(nameOf))}`);
  return { text: parts.join('. ') + '.', ids: all ? [] : s, all, noShoot: n };
}

/** Collects calls made in the same tick and speaks them once. */
export class CalloutQueue {
  private shoot: number[] = [];
  private noShoot: number[] = [];
  private scheduled = false;
  constructor(
    private allIds: () => number[],
    private speak: (c: Callout) => void,
    private nameOf: (id: number) => string = String,
    private defer: (fn: () => void) => void = (fn) => queueMicrotask(fn),
  ) {}

  add(id: number, kind: CalloutKind) {
    (kind === 'shoot' ? this.shoot : this.noShoot).push(id);
    if (this.scheduled) return;
    this.scheduled = true;
    this.defer(() => this.flush());
  }

  flush() {
    this.scheduled = false;
    const c = buildCallout(this.shoot, this.noShoot, this.allIds(), this.nameOf);
    this.shoot = [];
    this.noShoot = [];
    if (c) this.speak(c);
  }
}
