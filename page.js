// SPDX-License-Identifier: MPL-2.0
// page.js - the page around rom.js: the questions of the ROM maker's first window (rommaker_simple.py), what may be left out, and the list of all modules
"use strict";
(() => {
  // what the page can make. The others are loaded when they are chosen, if mkweb.py has put them in
  const SETS = [
    ["classic", "Classic 3.1", "Works like Kickstart 3.1. Take this one if you are not sure."],
    ["own", "Your own ROM", "Takes your Kickstart file and changes only what you choose, for example the IDE driver."],
  ].filter(([k]) => k in OPENKICK || k in OPENKICK.later);
  // what somebody may want to leave out: modules, name, remark, and the help behind the "?": paragraphs, "\n" in one makes it an example to copy
  const EXTRAS = [
    [["okicon.library"], "Colour icons", "Shows GlowIcons, NewIcons and PNG icons in full colour on Workbench. Needs a screen with 16 colours or more.", [
      "Many newer icons have a colour picture and an old one with four colours in the same file. With this, Workbench shows the colour one. You need nothing in LIBS: for it.",
      "It takes memory only once a colour icon is shown. On a slow processor, large true-colour icons take a moment to appear.",
      "Without it: Workbench shows the old picture of such an icon, if it has one."]],
    [["openkick.noclick"], "Quiet floppy drives", "Empty drives do not click.", [
      "An Amiga looks for a new disk by moving the drive's head again and again, and that is the click. This uses the switch that Commodore made against it. A disk you put in is still noticed.",
      "A few old drives do not notice a new disk this way. Then leave it out, or write the line CLICK into the boot list. With the left mouse button held down at the start, the drives click for once.",
      "Without it: empty drives click, as with Kickstart 3.1."]],
    [["openkick.boot"], "Boot list", "Loads drivers and starts programs before the Startup-Sequence, from a list you write yourself. Without such a list it does nothing.", [
      "For things that have to be there very early, such as the driver of a graphics card. The list is a text file called Boot in the drawer OpenKick on your boot disk: SYS:OpenKick/Boot. An example:",
      "MODULE Libs/my.library\nWAIT SYS:C/MakeDir RAM:Work\nRUN MyProgram",
      "MODULE loads a library or a device. RUN starts a program and goes on at once. WAIT starts a program and waits until it ends. CLICK lets empty floppy drives click again. A line that begins with ; is a remark. Names without a disk are looked for in SYS:OpenKick.",
      "The file RAM:OpenKick.log says what became of each line.",
      "Careful with WAIT: if the program never ends, the Amiga does not start any further. Then hold the left mouse button down at the start, and the list is skipped.",
      "Without it: a list on the disk is not read, everything else is the same."]],
    [["scsi.device"], "IDE hard disk", "The driver for the IDE port of the Amiga or its accelerator. Leave it out only if you use no IDE disk.", [
      "For the IDE port of an A600, A1200 or A4000, and for the one on a TF1230, TF1232, TF330 or TF536. It starts the Amiga from the disk, takes disks larger than 4 GB and reads CD drives.",
      "Not for SCSI controllers: they bring their own driver. Never use it together with ehide.device on the same port.",
      "If a disk makes trouble, hold the left mouse button down when you switch the Amiga on: the driver then leaves the port alone.",
      "Without it: the Amiga neither sees an IDE disk on this port nor starts from it."]],
    [["card.resource", "carddisk.device"], "PCMCIA cards", "For the card slot of an A600 or A1200.", [
      "Two parts: one looks after the slot, and drivers for cards ask it for the card. The other makes a disk, CC0:, of a memory card that was prepared with the program PrepCard. An Amiga can start from such a card.",
      "If the Amiga has fast memory where the slot needs the room ($600000 to $9FFFFF), the slot is off, as with Kickstart 3.1.",
      "On an Amiga without the slot it does nothing, so you can leave it out there.",
      "Without it: CC0: is not there, and drivers that need card.resource do not find the slot."]],
    [["ramdrive"], "RAD:", "The RAM disk that is still there after a restart.", [
      "RAD: is a disk in memory, like RAM:, but with a fixed size. You mount it yourself, and what is on it outlives a restart. It is lost when the Amiga is switched off.",
      "It takes memory only once RAD: is mounted.",
      "Without it: RAD: cannot be used. RAM: is something else and stays."]],
    [["bonus"], "Burst mode", "Faster memory on the A4000's board.", [
      "The A4000's memory controller can hand over four values in one go, but after a restart it does not. This switches it on. It tests the memory after that, and goes back if something is wrong.",
      "It only matters for memory on the A4000's own board, not for memory on an accelerator.",
      "Without it: the memory on the board works, but slower."]],
    [["openkick.diskretry"], "Disk retry for the TF4060", "Restarts when that accelerator misses its disk. Does nothing without one.", [
      "Now and then the TF4060's own disk driver does not find its disk after a restart, and the Amiga waits at the picture with the floppy disk. This notices it and restarts the Amiga, up to four times.",
      "Leave it out if you have a TF4060 without a disk on its port: otherwise the Amiga restarts four times at every start.",
      "Without it: if the disk is missed, you have to restart or switch the Amiga off and on yourself."]],
  ];
  const HELP = {
    emulator: ["One file with the ROM as the Amiga sees it. Emulators take it as it is.",
      "Also a good first step for every other use: see there whether your ROM starts before you burn or write it."],
    softkick: ["SoftKick is a program for the Amiga. It loads the ROM file from the hard disk and restarts the Amiga with it. The chips in the Amiga stay as they are.",
      "It needs a 68030, 68040 or 68060 with an MMU; the EC types have none. It also needs 2 MB of chip memory, or 1 MB with the switch LOWMEM, and it keeps at least 528 KB of that. While it loads it needs about 700 KB of fast memory.",
      "A restart stays in the new ROM. Switched off and on, the Amiga is back with its own."],
    kicksmash: ["A KickSmash is a small board that sits in the ROM sockets. It has flash memory with several banks, one for each ROM, and you choose which one the Amiga starts with.",
      "The file is written into a bank by a program on the Amiga. Always keep a bank with a ROM that you know works."],
    eprom: ["An EPROM is a memory chip that goes into the socket in place of the Kickstart chip. You need a programmer to burn it, or somebody who has one.",
      "The two bytes of each word are exchanged in the file already, the way programmers want it. Switch off \"swap bytes\" in the programmer.",
      "No EPROM has been burnt with OpenKick yet, so you may be the first. Keep the old chip: it is your way back."],
    eproms: ["These Amigas read two chips at the same time, so there are two files: one for the high chip and one for the low chip. You need a programmer to burn them, or somebody who has one.",
      "The two bytes of each word are exchanged in the files already, the way programmers want it. Switch off \"swap bytes\" in the programmer.",
      "No EPROM has been burnt with OpenKick yet, so you may be the first. Mark the chips before you put them in, and keep the old ones: they are your way back."],
    cd32: ["For a CD32 as it was built: its one ROM chip, U6A, holds two parts: the Kickstart, and Commodore's extended ROM that plays the CDs. The new chip has to hold both.",
      "The extended ROM is not ours to give, so the page takes it out of a file of your own: a copy of your CD32's ROM. That file stays on your computer.",
      "The file is laid out like Commodore's own chip: all the high words first, then all the low ones. A file made for an A500 or for an emulator does not work there. By the console's schematic nothing on the board has to be changed.",
      "The two bytes of each word are exchanged already, the way programmers want it. Switch off \"swap bytes\" in the programmer. Nobody has tried such a chip in a CD32 yet, as far as we know."],
    cd32two: ["Only for a CD32 where somebody has added the second ROM socket, U6B. It comes without one: then take the choice with one chip.",
      "You get two files for two chips. They hold the Kickstart and Commodore's extended ROM, which the page takes out of a copy of your CD32's ROM. That file stays on your computer.",
      "The two bytes of each word are exchanged in the files already, the way programmers want it. Switch off \"swap bytes\" in the programmer. Nobody has tried such chips in a CD32 yet, as far as we know."],
    fast: ["An accelerator is a card with a faster processor. With the tick a few parts of the ROM are made for a 68020 or better: calculating, and the IDE driver. Such a ROM does not start on the 68000 of a plain Amiga.",
      "With the tick you can also choose to start the ROM from the hard disk, if the accelerator has an MMU.",
      "Without the tick: the ROM runs on every processor, with an accelerator too."],
    ownFast: ["An accelerator is a card with a faster processor. The tick matters for the faster IDE driver: with it you get the one made for a 68020 or better, for example for the IDE port of a TF536. That one does not run on the 68000 of a plain Amiga.",
      "With the tick you can also choose to start the ROM from the hard disk, if the accelerator has an MMU.",
      "Without the tick: you get a driver that runs on every processor."],
    ide: ["This puts the IDE driver of our own images in place of the old one in your ROM. It starts the Amiga from the disk as before; your disk stays as it is.",
      "It gains most on the IDE port of an accelerator such as the TF1230, TF1232, TF330 or TF536. On the Amiga's own port the speed is about the same. It also takes disks larger than 4 GB, which the driver of Kickstart 3.1 does not.",
      "It is only for IDE. If your ROM has a driver for a SCSI controller, as in the A3000, the page does not offer it.",
      "Never use it together with ehide.device on the same port. Have a backup of your disk before you try it.",
      "Without it: your ROM keeps its old driver."],
    packed: ["A packed module takes less room in the ROM. At each start it is unpacked into memory, and stays there.",
      "Choose it only when the ROM is too full, for example because you add modules of your own.",
      "The cost: less free memory and a slower start. With workbench.library and gadtools.library packed it was 78 KB, and 2.2 seconds on a plain A500, 0.3 seconds with a 68030."],
  };
  const CHOICES = {ours: "OpenKick", packed: "OpenKick, packed", "3.1": "from your 3.1 ROM", file: "a file of yours", out: "left out"};
  const $ = id => document.getElementById(id);
  // chips for a CD32, on this page only: what they are called, a line about them, their help
  const CD32 = {cd32: ["In one EPROM", "for the CD32's own socket, 27C800. Needs a copy of your CD32's ROM", HELP.cd32],
    eproms: ["In two EPROMs", "27C400, only with a second ROM socket added. Needs a copy of your CD32's ROM", HELP.cd32two]};
  const NEXT32 = "Burn {0} into a 27C800 for U6A. The bytes are swapped already, so leave the programmer's swap off.";
  const state = {set: SETS[0][0], amiga: "A1200", fast: true, way: "emulator", choice: {}, file: {}, added: [], rom: null, ext: null};
  const loading = {}, opened = new Set();                      // opened: the helps that are open
  let urls = [], wanted = state.set, blocks = [], own = null;                 // own: what change.js does, while it is chosen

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

  // an option with a "?" beside it, that opens its help. The button is not in the label: a click on it chooses nothing
  function helped(id, title, texts, label) {
    const more = make("div", {id: "about-" + id, className: "about", hidden: !opened.has(id)}, ...texts.map(t => make(t.includes("\n") ? "pre" : "p", {textContent: t})));
    const mark = make("button", {type: "button", id: "help-" + id, className: "help", textContent: "?", onclick: () => {
      more.hidden = !more.hidden;
      opened[more.hidden ? "delete" : "add"](id);
      mark.setAttribute("aria-expanded", !more.hidden);
    }});
    mark.setAttribute("aria-label", "What is this: " + title);
    mark.setAttribute("aria-expanded", !more.hidden);
    mark.setAttribute("aria-controls", more.id);
    return make("div", {className: "option"}, label, mark, more);
  }

  function radios(box, name, list, now, change, help) {
    box.replaceChildren(...list.map(([value, title, small, text]) => {
      const label = make("label", {}, make("input", {type: "radio", name, value, checked: value === now, onchange: () => change(value)}),
        make("span", {}, make("b", {textContent: title}), ...small ? [make("small", {textContent: small})] : []));
      return help ? helped(name + "-" + value, title, text || HELP[value], label) : label;
    }));
  }

  // the recipe the choices stand for
  function recipe() {
    const r = base();
    const modules = r.modules.map(m => {
      const c = state.choice[m.name];
      return c && c !== standard(m) ? {...m, use: c === "packed" ? "ours" : c, packed: c === "packed", file: state.file[m.name]} : m;
    });
    return {...r, name: set().prefix + state.amiga.split(",")[0].toLowerCase(), modules: [...modules, ...state.added.map(f => ({name: f.name, use: "file", file: f}))]};
  }
  const standard = m => !m ? "out" : m.packed ? "packed" : m.use;             // what a module's list shows for the release's image
  const chosen = name => state.choice[name] || standard(base().modules.find(m => m.name === name));
  const back = name => { const s = standard(base().modules.find(m => m.name === name)); return s === "out" ? "ours" : s; };
  const build = () => new Rom.Build(set(), recipe(), state.rom);

  // ---- the questions
  function questions() {
    const a = set().amigas[state.amiga];
    $("fast-box").hidden = a.fast === null;
    $("fast").checked = state.fast;
    const cd32 = a.machine === "CD32", ways = [...a.ways[state.fast ? "68020" : "68000"], ...cd32 ? ["cd32", "eproms"] : []];
    if (!ways.includes(state.way)) state.way = "emulator";
    radios($("way"), "way", ways.map(w => cd32 && CD32[w] ? [w, ...CD32[w]] : [w, ...set().wayTexts[w]]),
      state.way, w => { state.way = w; result(); }, true);
  }

  const load = src => new Promise((done, failed) => document.head.append(make("script", {src, async: false, onload: done, onerror: () => failed(new Rom.RomError("The modules could not be loaded. Is this computer online?"))})));
  async function newSet(name) {
    wanted = name;
    try {
      if (name in OPENKICK.later) {
        result();                                                // says that it waits
        await (loading[name] ||= Promise.all(OPENKICK.later[name].map(load)));       // async: false keeps their order
      }
    } catch (e) {
      delete loading[name];
      if (wanted !== name) return;
      wanted = state.set;
      sets();
      result();
      $("said").prepend(make("p", {className: "error", textContent: say(e)}));
      return;
    }
    if (wanted !== name) return;                                // another one was chosen meanwhile
    state.set = name;
    own = name === "own" ? OPENKICK.own || (OPENKICK.own = OPENKICK.change({$, make, say, bytes, radios, clear, draw, tell, offer, set: () => OPENKICK.classic})) : null;
    $("classic").hidden = !!own;
    $("own").hidden = !own;
    if (own) return own.result();
    state.rom = null;
    newMachine();
  }
  const sets = () => radios($("set"), "set", SETS, state.set, newSet);

  function newMachine() {
    $("version").textContent = set().name;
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
    $("extras").replaceChildren(...EXTRAS.filter(x => x[0].every(has)).map(([names, title, small, help]) => {
      const box = make("input", {type: "checkbox", id: "extra-" + names[0], checked: names.every(n => chosen(n) !== "out")});
      box.dataset.names = names.join(" ");
      box.onchange = () => { for (const n of names) state.choice[n] = box.checked ? back(n) : "out"; choices(); result(); };
      return helped(names[0], title, help, make("label", {}, box, make("span", {}, make("b", {textContent: title}), make("small", {textContent: small}))));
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
  // list: [{from, to, name, look, size}], in the order of the places
  function draw(list, whole = Rom.SIZE) {
    const banks = [];
    blocks = list;
    for (let at = 0; at < whole; at += 0x10000) {
      const bank = make("div", {className: "bank"}), end = at + 0x10000;
      let pos = at;
      const part = (to, r) => {
        const i = make("i", {className: r ? r.look : "free"});
        i.style.width = (to - pos) / 0x10000 * 100 + "%";
        if (r) {
          i.dataset.block = list.indexOf(r);
          if (to - pos > 0x2800) i.textContent = "\u00a0" + r.name.replace(/\.(library|device|resource|lib)$/, "");
        }
        bank.append(i);
        pos = to;
      };
      for (const b of list) {
        if (b.to <= at || b.from >= end) continue;
        if (b.from > pos) part(b.from, null);
        part(Math.min(b.to, end), b);
      }
      banks.push(bank);
    }
    $("map").replaceChildren(...banks);
  }

  function point(e) {
    const n = e.target.dataset.block;
    if (!n) return;
    for (const i of $("map").querySelectorAll("i")) i.classList.toggle("lit", i.dataset.block === n);
    $("name").textContent = `${blocks[n].name}: ${bytes(blocks[n].size)} bytes`;
  }

  function clear() {
    urls.forEach(URL.revokeObjectURL);
    urls = [];
    $("downloads").replaceChildren();
    $("next").replaceChildren();
    $("feedback").hidden = true;
    $("anyway-box").hidden = true;
    $("said").replaceChildren();
    $("sum").textContent = $("free").textContent = "-";
  }

  const tell = (level, text) => $("said").append(make("p", {className: level, textContent: text}));
  // the files to save, and what to do with them
  // about: what was chosen, for the test report on GitHub (.github/ISSUE_TEMPLATE/test-report.yml has these fields); no names of somebody's files
  function offer(files, sockets, way, amiga, about) {
    $("downloads").replaceChildren(...files.map(f => {
      const report = f.name.endsWith(".txt"), url = URL.createObjectURL(new Blob([f.data], {type: report ? "text/plain" : "application/octet-stream"}));
      urls.push(url);
      const small = report ? "What is in the ROM, with checksums to compare" : f.data.length / 1024 + " KB" + (/-hi/.test(f.name) ? ", the high chip" : /-lo/.test(f.name) ? ", the low chip" : "");
      return make("a", {href: url, download: f.name, className: report ? "report" : ""}, "Download " + f.name, make("small", {textContent: small}));
    }));
    const fill = [files[0].name, files[1].name, sockets ? ` for ${sockets.join(" and ")}` : ""];
    $("next").replaceChildren(make("h2", {textContent: "What to do now"}), make("p", {textContent: (way === "cd32" ? NEXT32 : OPENKICK.classic.next[way]).replace(/\{(\d)\}/g, (_, n) => fill[n])}));
    if (way === "softkick") $("next").append(make("p", {}, "SoftKick, and how to set it up, comes with ", make("a", {href: document.querySelector("footer a[href$='/OpenKick']").href, textContent: "OpenKick"}), "."));
    const link = $("feedback").querySelector("a"), lines = ["", "", "Made on the web page:", ...about, (CD32[way] || OPENKICK.classic.wayTexts[way])[0], "Checksum " + $("sum").textContent];
    link.href = link.href.split("?")[0] + "?" + new URLSearchParams({template: "test-report.yml", what: lines.join("\n"), machine: amiga, version: "web page, " + $("version").textContent});
    $("feedback").hidden = false;
  }
  // what is not as the page suggests it
  const changes = () => base().modules.filter(m => chosen(m.name) !== standard(m)).map(m => `${m.name}: ${CHOICES[chosen(m.name)]}`).concat(state.added.length ? ["modules added: " + state.added.length] : []);

  // chips for a CD32 have to hold Commodore's extended ROM too: nothing to download before there is one
  const chips32 = () => machine() === "CD32" && state.way in CD32;
  async function extended(input) {
    const list = [...input.files], said = (text, bad) => { $("ext-said").textContent = text; $("ext-said").className = bad ? "error" : "hint"; };
    if (!list.length) return;
    try {
      if (list.some(f => f.size > 4 * Rom.SIZE)) throw new Rom.RomError("too large for the ROM of a CD32");
      const e = Rom.extended(await Promise.all(list.map(async f => ({name: f.name, data: new Uint8Array(await f.arrayBuffer())}))));
      state.ext = e.data;
      said("The extended ROM is taken from " + list.map(f => f.name).join(" and ") + "." + (e.known ? "" : " It is not the same as the one we know, so it may be changed or damaged."), !e.known);
    } catch (e) {
      said(say(e) + (state.ext ? " The one chosen before stays." : ""), true);
    }
    input.value = "";
    result();
  }

  function result() {
    clear();
    $("ext-box").hidden = !!own || !chips32();
    if (wanted !== state.set) {                                 // nothing of the other Kickstart to download meanwhile
      $("map").replaceChildren();
      return tell("", "Loading the modules...");
    }
    if (own) return own.result();
    try {
      const b = build();
      if (b.fit() === null) {
        const {left} = b.halves(), over = -(left[0] + left[1]);
        throw new Rom.RomError(over > 0 ? `Too much for the ROM: ${bytes(over)} bytes too many. Leave something out, or choose "packed" for a module in the list of all modules.`
          : "The modules do not fit into the two halves of the ROM. Leave something out, or choose \"packed\" for a module in the list of all modules.");
      }
      const {left} = b.halves(), made = b.image(), found = b.check(made);
      const whose = new Map(b.rows.map(r => [r.item ? r.item.name : r.name, r]));
      draw(made.where.map(([from, to, name]) => {
        const r = whose.get(name);
        return {from, to, name: r.name, look: r.use !== "ours" ? "yours" : r.packed ? "packed" : "", size: b.code(r).code.length};
      }));
      $("free").textContent = bytes(left[0] + left[1]) + " bytes";
      $("sum").textContent = Rom.be32(made.image, Rom.SIZE - 24).toString(16).padStart(8, "0");
      const bad = found.filter(f => f[0] !== "note");
      bad.forEach(f => tell(...f));
      if (bad.some(f => f[0] === "error")) return;
      if (b.rows.some(r => r.use === "file")) tell("warning", "Your own module was not searched for instructions that a 68060 lacks. The ROM maker for the PC does that.");
      $("anyway-box").hidden = !bad.length;
      if (bad.length && !$("anyway").checked) return;
      const both = chips32();
      if (both && !state.ext) return tell("", "Choose a copy of your CD32's ROM above. The files to download come after that.");
      offer(Rom.files(b, state.way, made, found, "the OpenKick web page", both ? state.ext : null), both ? ["U6A", "U6B"].slice(0, state.way === "cd32" ? 1 : 2) : set().sockets[b.machine], state.way, state.amiga + (state.fast && !$("fast-box").hidden ? ", with an accelerator" : ""),
        [SETS.find(s => s[0] === state.set)[1], ...changes()]);
      if (b.machine === "CD32" && state.way === "emulator") $("next").append(make("p", {textContent: "A CD32 also needs its extended ROM, as with any Kickstart. It is not part of this file."}));
      if (both) $("next").append(make("p", {textContent: (state.way === "cd32" ? "" : "By what others report, the high chip belongs in U6A and the low one in U6B. ") + "Nobody has tried it with OpenKick yet, as far as we know: keep the old chip."}),
        make("p", {className: "error", textContent: "These files have Commodore's extended ROM in them. They are for yourself, do not pass them on."}));
      if (b.rows.some(r => r.use === "3.1")) $("next").append(make("p", {className: "error", textContent: "This image has modules of your own Kickstart ROM in it. It is for yourself, do not pass it on."}));
    } catch (e) {
      $("map").replaceChildren();
      tell("error", say(e));
      if (!(e instanceof Rom.RomError)) console.error(e);
    }
  }

  // ---- start
  for (const [id, help] of [["fast-box", HELP.fast], ["own-fast-box", HELP.ownFast], ["own-ide-box", HELP.ide], ["packed-hint", HELP.packed]]) {
    const e = $(id), title = id === "packed-hint" ? "packed" : e.querySelector("b").textContent, place = document.createComment(id);
    e.replaceWith(place);
    place.replaceWith(helped(id, title, help, e));
  }
  $("wait").hidden = true;
  $("set-box").hidden = SETS.length < 2;
  sets();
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
  $("ext").onchange = e => extended(e.target);
  $("add").onchange = e => take(e.target, f => {
    if (build().row(f.name)) throw new Rom.RomError(`There is a module called ${f.name} already: choose "a file of yours" for it below.`);
    if (!Rom.tags(f.code, 0).length) throw new Rom.RomError(f.name + ": no ROMTag, so the Amiga would not find it.");
    state.added.push(f);
  });
  newMachine();
})();
