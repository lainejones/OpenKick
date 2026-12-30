// SPDX-License-Identifier: MPL-2.0
// page.js - the page around rom.js: the questions of the ROM maker's first window (rommaker_simple.py), what may be left out, and the list of all modules
"use strict";
(() => {
  // what the page can make. A second one here (its tables and modules in OPENKICK too) brings the question "Which Kickstart?"
  const SETS = [["classic", "Classic 3.1"]].filter(([k]) => k in OPENKICK);
  // what somebody may want to leave out: modules, name, remark
  const EXTRAS = [
    [["okicon.library"], "Colour icons", "Shows GlowIcons, NewIcons and PNG icons in full colour on Workbench. Needs a screen with 16 colours or more."],
    [["openkick.noclick"], "Quiet floppy drives", "Empty drives do not click."],
    [["openkick.boot"], "Boot list", "Starts the programs that a list on your boot disk names. Does nothing without a list."],
    [["scsi.device"], "IDE hard disk", "The driver for the IDE port of the Amiga or its accelerator. Leave it out only if you use no IDE disk."],
    [["card.resource", "carddisk.device"], "PCMCIA cards", "For the card slot of an A600 or A1200."],
    [["ramdrive"], "RAD:", "The RAM disk that is still there after a restart."],
    [["bonus"], "Burst mode", "Faster memory on the A4000's board."],
    [["openkick.diskretry"], "Disk retry for the TF4060", "Restarts when that accelerator misses its disk. Does nothing without one."],
  ];
  const CHOICES = {ours: "OpenKick", packed: "OpenKick, packed", "3.1": "from your 3.1 ROM", file: "a file of yours", out: "left out"};
  const $ = id => document.getElementById(id);
  const state = {set: SETS[0][0], amiga: "A1200", fast: true, way: "emulator", choice: {}, file: {}, added: [], rom: null};
  let urls = [];

  function make(tag, props = {}, ...inside) {
    const e = Object.assign(document.createElement(tag), props);
    e.append(...inside);
    return e;
  }
  const say = e => e instanceof Rom.RomError ? e.message : "Something went wrong: " + e;
  const bytes = n => n.toLocaleString("en-US");
  const set = () => OPENKICK[state.set];
  const machine = () => set().amigas[state.amiga].machine;
  const base = () => set().recipes[`${machine()}/${state.fast ? "68020" : "68000"}`];

  function radios(box, name, list, now, change) {
    box.replaceChildren(...list.map(([value, title, small]) => make("label", {},
      make("input", {type: "radio", name, value, checked: value === now, onchange: () => change(value)}),
      make("span", {}, make("b", {textContent: title}), ...small ? [make("small", {textContent: small})] : []))));
  }

  // the recipe the choices stand for
  function recipe() {
    const r = base();
    const modules = r.modules.map(m => {
      const c = state.choice[m.name];
      return c ? {...m, use: c === "packed" ? "ours" : c, packed: c === "packed", file: state.file[m.name]} : m;
    });
    return {...r, name: "openkick-" + state.amiga.split(",")[0].toLowerCase(), modules: [...modules, ...state.added.map(f => ({name: f.name, use: "file", file: f}))]};
  }
  const chosen = name => {
    const m = base().modules.find(m => m.name === name);
    return state.choice[name] || m && m.use || "out";
  };
  const build = () => new Rom.Build(set(), recipe(), state.rom);

  // ---- the questions
  function questions() {
    const a = set().amigas[state.amiga];
    $("fast-box").hidden = a.fast === null;
    $("fast").checked = state.fast;
    const ways = a.ways[state.fast ? "68020" : "68000"];
    if (!ways.includes(state.way)) state.way = "emulator";
    radios($("way"), "way", ways.map(w => [w, ...set().wayTexts[w]]), state.way, w => { state.way = w; result(); });
  }

  function newMachine() {
    state.choice = {};
    state.file = {};
    state.added = [];
    $("anyway").checked = false;
    if (state.rom && state.rom.known.machine !== machine()) state.rom = null;
    questions();
    choices();
    result();
  }

  function choices() {
    const b = build(), has = n => b.ours(n), at = document.activeElement, held = at && at.id;      // the lists are made anew: the keyboard stays where it was
    $("extras").replaceChildren(...EXTRAS.filter(x => x[0].every(has)).map(([names, title, small]) => {
      const box = make("input", {type: "checkbox", id: "extra-" + names[0], checked: names.every(n => chosen(n) !== "out")});
      box.dataset.names = names.join(" ");
      box.onchange = () => { for (const n of names) state.choice[n] = box.checked ? "ours" : "out"; choices(); result(); };
      return make("label", {}, box, make("span", {}, make("b", {textContent: title}), make("small", {textContent: small})));
    }));
    $("modules").replaceChildren(...b.rows.map(r => {
      const own = state.added.find(f => f.name === r.name), now = own ? "file" : chosen(r.name);
      const can = own ? ["file", "out"] : [...has(r.name) ? ["ours"] : [], ...b.canPack(r.name) ? ["packed"] : [], ...b.rom && r.item ? ["3.1"] : [], "file", ...r.name === "exec" ? [] : ["out"]];
      const pick = make("select", {id: "use-" + r.name, onchange: () => {
        if (own) state.added = state.added.filter(f => f !== own);
        else state.choice[r.name] = pick.value;
        choices();
        result();
      }}, ...can.map(c => make("option", {value: c, textContent: CHOICES[c], selected: c === now})));
      pick.setAttribute("aria-label", r.name);
      const size = make("span", {className: "size"});
      try { if (r.use !== "out") size.textContent = bytes(b.code(r).code.length); } catch { size.textContent = "?"; }
      const row = make("div", {className: "row"}, make("span", {textContent: r.name}), pick, size);
      row.dataset.name = r.name;
      if (now === "file" && !own) row.append(make("label", {className: "button"}, state.file[r.name] ? "Another file" : "Choose the file",
        make("input", {type: "file", onchange: e => take(e.target, f => { state.file[r.name] = f; })})));
      return row;
    }));
    if (held && !at.isConnected && $(held)) $(held).focus();
  }

  // a file from the person's own disk; it stays in this page
  async function take(input, use) {
    const f = input.files[0];
    if (!f) return;
    try {
      if (f.size > 4 * Rom.SIZE) throw new Rom.RomError(f.name + ": too large for a ROM file or a module");
      const d = new Uint8Array(await f.arrayBuffer()), text = use(input.id === "rom" ? d : {...Rom.hunkRead(d, f.name), name: f.name.replace(/\.[^.]*$/, "")});
      $("file-said").textContent = text || f.name + " is taken.";
      $("file-said").className = "hint";
    } catch (e) {
      $("file-said").textContent = say(e);
      $("file-said").className = "error";
    }
    input.value = "";
    choices();
    result();
  }

  // ---- the ROM
  function map(where, b) {
    const whose = new Map(b.rows.map(r => [r.item ? r.item.name : r.name, r])), banks = [];
    for (let at = 0; at < Rom.SIZE; at += 0x10000) {
      const bank = make("div", {className: "bank"}), end = at + 0x10000;
      let pos = at;
      const part = (to, r) => {
        const i = make("i", {className: !r ? "free" : r.use !== "ours" ? "yours" : r.packed ? "packed" : ""});
        i.style.width = (to - pos) / 0x10000 * 100 + "%";
        if (r) {
          i.dataset.name = r.name;
          if (to - pos > 0x2800) i.textContent = "\u00a0" + r.name.replace(/\.(library|device|resource|lib)$/, "");
        }
        bank.append(i);
        pos = to;
      };
      for (const [from, to, name] of where) {
        if (to <= at || from >= end) continue;
        if (from > pos) part(from, null);
        part(Math.min(to, end), whose.get(name));
      }
      banks.push(bank);
    }
    $("map").replaceChildren(...banks);
  }

  function point(e) {
    const name = e.target.dataset.name;
    if (!name) return;
    for (const i of $("map").querySelectorAll("i")) i.classList.toggle("lit", i.dataset.name === name);
    const b = build(), r = b.row(name);
    $("name").textContent = `${name}: ${bytes(b.code(r).code.length)} bytes`;
  }

  function result() {
    urls.forEach(URL.revokeObjectURL);
    urls = [];
    $("downloads").replaceChildren();
    $("next").replaceChildren();
    $("anyway-box").hidden = true;
    const tell = (level, text) => $("said").append(make("p", {className: level, textContent: text}));
    $("said").replaceChildren();
    $("sum").textContent = $("free").textContent = "-";
    try {
      const b = build();
      if (b.fit() === null) {
        const {left} = b.halves(), over = -(left[0] + left[1]);
        throw new Rom.RomError(over > 0 ? `Too much for the ROM: ${bytes(over)} bytes too many. Leave something out, or choose "packed" for a module in the list of all modules.`
          : "The modules do not fit into the two halves of the ROM. Leave something out, or choose \"packed\" for a module in the list of all modules.");
      }
      const {left} = b.halves(), made = b.image(), found = b.check(made);
      map(made.where, b);
      $("free").textContent = bytes(left[0] + left[1]) + " bytes";
      $("sum").textContent = Rom.be32(made.image, Rom.SIZE - 24).toString(16).padStart(8, "0");
      const bad = found.filter(f => f[0] !== "note");
      bad.forEach(f => tell(...f));
      if (bad.some(f => f[0] === "error")) return;
      if (b.rows.some(r => r.use === "file")) tell("warning", "Your own module was not searched for instructions that a 68060 lacks. The ROM maker for the PC does that.");
      $("anyway-box").hidden = !bad.length;
      if (bad.length && !$("anyway").checked) return;
      const files = Rom.files(b, state.way, made, found, "the OpenKick web page");
      $("downloads").replaceChildren(...files.map(f => {
        const report = f.name.endsWith(".txt"), url = URL.createObjectURL(new Blob([f.data], {type: report ? "text/plain" : "application/octet-stream"}));
        urls.push(url);
        const small = report ? "What is in the ROM, with checksums to compare" : f.data.length / 1024 + " KB" + (/-hi/.test(f.name) ? ", the high chip" : /-lo/.test(f.name) ? ", the low chip" : "");
        return make("a", {href: url, download: f.name, className: report ? "report" : ""}, "Download " + f.name, make("small", {textContent: small}));
      }));
      const names = files.map(f => f.name), chips = set().sockets[b.machine], fill = [names[0], names[1], chips ? ` for ${chips.join(" and ")}` : ""];
      $("next").replaceChildren(make("h2", {textContent: "What to do now"}), make("p", {textContent: set().next[state.way].replace(/\{(\d)\}/g, (_, n) => fill[n])}));
      if (state.way === "softkick") $("next").append(make("p", {}, "SoftKick, and how to set it up, comes with ", make("a", {href: document.querySelector("footer a[href$='/OpenKick']").href, textContent: "OpenKick"}), "."));
      if (b.machine === "CD32" && state.way === "emulator") $("next").append(make("p", {textContent: "A CD32 also needs its extended ROM, as with any Kickstart. It is not part of this file."}));
      if (b.rows.some(r => r.use === "3.1")) $("next").append(make("p", {className: "error", textContent: "This image has modules of your own Kickstart ROM in it. It is for yourself, do not pass it on."}));
    } catch (e) {
      $("map").replaceChildren();
      tell("error", say(e));
      if (!(e instanceof Rom.RomError)) console.error(e);
    }
  }

  // ---- start
  $("wait").hidden = true;
  $("set-box").hidden = SETS.length < 2;
  radios($("set"), "set", SETS, state.set, s => { state.set = s; state.rom = null; newMachine(); });
  radios($("amiga"), "amiga", Object.keys(set().amigas).map(a => [a, a]), state.amiga, a => { state.amiga = a; state.fast = set().amigas[a].fast !== false; newMachine(); });
  $("form").onsubmit = e => e.preventDefault();
  $("fast").onchange = () => { state.fast = $("fast").checked; newMachine(); };
  $("anyway").onchange = result;
  $("reset").onclick = () => { state.rom = null; newMachine(); };
  $("map").onpointerover = $("map").onclick = point;
  $("rom").onchange = e => take(e.target, d => {
    const rom = Rom.splitRom(set(), d);
    if (rom.known.machine !== machine()) throw new Rom.RomError(`This is ${rom.known.title}, and the ROM you are making is for the ${state.amiga}.`);
    state.rom = rom;
    return rom.known.title + ": its modules can be chosen below now.";
  });
  $("add").onchange = e => take(e.target, f => {
    if (build().row(f.name)) throw new Rom.RomError(`There is a module called ${f.name} already: choose "a file of yours" for it below.`);
    if (!Rom.tags(f.code, 0).length) throw new Rom.RomError(f.name + ": no ROMTag, so the Amiga would not find it.");
    state.added.push(f);
  });
  newMachine();
})();
