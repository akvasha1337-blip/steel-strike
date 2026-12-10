import { describe, expect, it } from 'vitest';
import { buildCallout, CalloutQueue, listWords } from './callouts';

describe('callout phrases', () => {
  it('lists plates naturally', () => {
    expect(listWords(['3'])).toBe('3');
    expect(listWords(['2', '5'])).toBe('2 and 5');
    expect(listWords(['1', '2', '4'])).toBe('1, 2 and 4');
  });
  it('says all targets when every plate is live', () => {
    const c = buildCallout([3, 1, 2], [], [1, 2, 3]);
    expect(c?.text).toBe('All targets.');
    expect(c?.all).toBe(true);
  });
  it('calls single plates and no-shoots', () => {
    expect(buildCallout([4], [], [1, 2, 3, 4])?.text).toBe('4.');
    expect(buildCallout([4], [2], [1, 2, 3, 4])?.text).toBe('4. No shoot 2.');
    expect(buildCallout([], [2], [1, 2])?.ids).toEqual([]);
    expect(buildCallout([], [], [1])).toBeNull();
  });
  it('uses custom plate names', () => {
    expect(buildCallout([2], [], [1, 2], (id) => (id === 2 ? 'Popper' : String(id)))?.text).toBe('Popper.');
  });
  it('one target out of one is just that target', () => {
    expect(buildCallout([1], [], [1])?.text).toBe('1.');
  });
});

describe('callout queue', () => {
  it('merges calls made in the same tick', () => {
    const said: string[] = [];
    let pending: (() => void) | null = null;
    const q = new CalloutQueue(() => [1, 2, 3, 4], (c) => said.push(c.text), String, (fn) => (pending = fn));
    q.add(1, 'shoot');
    q.add(3, 'shoot');
    expect(said).toEqual([]);
    pending!();
    expect(said).toEqual(['1 and 3.']);
    q.add(2, 'shoot');
    pending!();
    expect(said).toEqual(['1 and 3.', '2.']);
  });
});
