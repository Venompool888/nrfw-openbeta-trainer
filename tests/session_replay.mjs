// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.

// Offline arithmetic counterexamples. Numbers and rules are deliberately
// illustrative. No game, trainer, packet format, or network session is used.
import assert from 'node:assert/strict';
import { test } from 'node:test';

const start = () => ({ tick: 0, p1: { hp: 53, food: 4 }, p2: { hp: 30, food: 2 } });

// Only ordinary recovery in this model. The same tick may be re-evaluated
// from a saved checkpoint. No mutable state is shared between observers.
function replay(checkpoint, ticks) {
  const state = structuredClone(checkpoint);
  for (const { recovery = 0, damage = 0, meal = false } of ticks) {
    const subject = state.p2;
    const eaten = meal && subject.food > 0;
    if (eaten) subject.food--;
    // In this example only, resolve recovery before damage and cap at 100.
    const healed = Math.min(100, subject.hp + recovery + (eaten ? 70 : 0));
    subject.hp = Math.max(0, healed - damage);
    state.tick++;
  }
  return state;
}

test('model only: the observer’s own HP cannot substitute for its view of P2', () => {
  const local = replay(start(), [{ recovery: 35 }, { recovery: 35 }]);
  const observer = replay(start(), [{}, {}]);
  assert.equal(local.tick, observer.tick);
  assert.equal(local.p1.hp, observer.p1.hp);
  assert.equal(local.p2.hp, 100);
  assert.equal(observer.p2.hp, 30);
});

test('model only: passive recovery without food survives a replay from a shared checkpoint', () => {
  const confirmed = [{ recovery: 25 }, { recovery: 25 }, { recovery: 25 }];
  const first = start();
  const second = start();
  const checkpoint = replay(first, confirmed.slice(0, 1));
  assert.deepEqual(checkpoint.p2, { hp: 55, food: 2 });
  // Prediction has an extra hit that the final timeline does not contain.
  const prediction = replay(checkpoint, [{ recovery: 25 }, { recovery: 25, damage: 40 }]);
  assert.equal(prediction.p2.hp, 60);
  const corrected = replay(checkpoint, confirmed.slice(1));
  const observer = replay(second, confirmed);
  assert.deepEqual(corrected, { tick: 3, p1: { hp: 53, food: 4 }, p2: { hp: 100, food: 2 } });
  assert.deepEqual(observer, corrected);
  assert.notEqual(observer.p2, corrected.p2);
  assert.deepEqual(checkpoint.p2, { hp: 55, food: 2 });
  assert.deepEqual(first, start());
  assert.deepEqual(second, start());
});

test('model only: a confirmed late hit can change the final HP on both sides', () => {
  const checkpoint = replay(start(), [{ recovery: 35 }]);
  const predicted = replay(checkpoint, [{ recovery: 35 }]);
  assert.equal(predicted.p2.hp, 100);
  const corrected = replay(checkpoint, [{ recovery: 35, damage: 20 }]);
  const observer = replay(start(), [{ recovery: 35 }, { recovery: 35, damage: 20 }]);
  assert.deepEqual(corrected.p2, { hp: 80, food: 2 });
  assert.deepEqual(corrected, observer);
});

test('model only: identical HP readings can hide different inventory histories', () => {
  const origin = start();
  const food = replay(origin, [{ meal: true }]);
  const again = replay(origin, [{ meal: true }]);
  const passive = replay(start(), [{ recovery: 70 }]);
  assert.deepEqual(food.p2, { hp: 100, food: 1 });
  assert.deepEqual(again, food);
  assert.equal(again.p2.hp, passive.p2.hp);
  assert.equal(passive.p2.food, 2);
  assert.deepEqual(food.p1, { hp: 53, food: 4 });
  assert.equal(origin.p2.food, 2);
});

test('model only: a capped health bar can hide earlier divergence', () => {
  const a = replay(start(), [{ recovery: 20 }]);
  const b = replay(start(), [{}]);
  assert.equal(a.p2.hp, 50);
  assert.equal(b.p2.hp, 30);
  assert.deepEqual(replay(a, [{ recovery: 70 }]), replay(b, [{ recovery: 70 }]));
});
