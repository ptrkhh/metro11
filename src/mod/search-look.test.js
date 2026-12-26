// The script that search-look.wh.cpp runs in Search's page, without a browser: node src/mod/search-look.test.js
const assert = require('assert');
const mod = require('fs').readFileSync(__dirname + '/search-look.wh.cpp', 'utf8');
const page = eval(mod.match(/LR"js\(([\s\S]*?)\)js"/)[1]);
const hidden = new Set(['title', 'button']);
let look = null, root = null;
globalThis.document = {
  head: { append: style => { look = style; } },
  createElement: () => ({ textContent: '' }),
  getElementById: id => id == 'metro11' ? look : id == 'root' ? root : id == 'none' ? null : { checkVisibility: () => !hidden.has(id) },
};
assert.equal(page('a'), false);   // before the page has its code: nothing happens
assert.equal(look, null);
globalThis.WSB = { RootViewModel: class { getSelectableItems() { return this.items; } getSelectableItemsByGroup() { return [this.items, [{ id: 'title' }]]; } } };
assert.equal(page('a'), false);   // not the page it knows
root = {};
assert.equal(page('a'), true);
assert.equal(page('b'), true);    // new colours; the keys aren't changed twice
assert.equal(look.textContent, 'b');
const m = new WSB.RootViewModel, ids = all => all.map(i => i.id).join();
m.items = ['a', 'title', 'b', 'button', 'none'].map(id => ({ id }));
assert.equal(ids(m.getSelectableItems()), 'a,b,none');
assert.deepEqual(m.getSelectableItemsByGroup().map(ids), ['a,b,none']);
const drags = pointerType => {   // whether a row can be dragged with it. No type: a finger whose press the page wasn't told
  let stopped = false;
  if (pointerType) document.onpointerdown?.({ pointerType });
  document.ondragstart?.({ preventDefault: () => { stopped = true; } });
  return !stopped;
};
assert.equal(drags('touch'), false);   // a hold opens the menu instead
assert.equal(drags('mouse'), true);
assert.equal(drags(), false);
document.onpointerdown({ pointerType: 'mouse' });   // a click
document.onpointerup();
assert.equal(drags(), false);
document.onpointerdown = document.onpointerup = document.ondragstart = null;   // the page stays loaded as the mod is updated: as an older one left it
page('b');
assert.equal(drags('touch'), false);
look = null;
assert.equal(ids(m.getSelectableItems()), 'a,title,b,button,none');
assert.equal(drags('touch'), true);
console.log('search-look page script ok');
