
(function () {
  'use strict';

  // ---- Utilities ----
  function b64ToBytes(b64) {
    const bin = atob(b64);
    const len = bin.length;
    const out = new Uint8Array(len);
    for (let i = 0; i < len; i++) out[i] = bin.charCodeAt(i);
    return out;
  }

  async function loadAssetBytes(key, fallbackUrl) {
    const assets = window.__ASSETS__ || {};
    if (assets[key]) return b64ToBytes(assets[key]);
    const gz = window.__ASSETS_GZ__ || {};
    if (gz[key]) {
      const compressed = b64ToBytes(gz[key]);
      if (typeof DecompressionStream !== 'undefined') {
        const ds = new DecompressionStream('gzip');
        const stream = new Blob([compressed]).stream().pipeThrough(ds);
        const ab = await new Response(stream).arrayBuffer();
        return new Uint8Array(ab);
      }
      throw new Error('This browser does not support DecompressionStream("gzip") required for inline compressed assets.');
    }
    const resp = await fetch(fallbackUrl);
    if (!resp.ok) throw new Error('Failed to fetch ' + fallbackUrl + ' (' + resp.status + ')');
    return new Uint8Array(await resp.arrayBuffer());
  }

  function formatSize(bytes) {
    if (bytes < 1024) return bytes + ' B';
    if (bytes < 1024 * 1024) return (bytes / 1024).toFixed(1) + ' KB';
    return (bytes / (1024 * 1024)).toFixed(2) + ' MB';
  }

  function toCRLF(text) {
    return String(text || '').replace(/\r?\n/g, '\r\n');
  }

  function parseCommandLine(input) {
    // Splits on pipes outside quotes
    const segments = [];
    let cur = '';
    let inS = false, inD = false, esc = false;
    for (let i = 0; i < input.length; i++) {
      const ch = input[i];
      if (esc) { cur += ch; esc = false; continue; }
      if (ch === '\\' && !inS) { cur += ch; esc = true; continue; }
      if (ch === "'" && !inD) { inS = !inS; cur += ch; continue; }
      if (ch === '"' && !inS) { inD = !inD; cur += ch; continue; }
      if (ch === '|' && !inS && !inD) {
        if (cur.trim()) segments.push(cur.trim());
        cur = '';
        continue;
      }
      cur += ch;
    }
    if (cur.trim()) segments.push(cur.trim());
    return segments;
  }

  function tokenize(segment) {
    const tokens = [];
    let cur = '';
    let inS = false, inD = false, esc = false;
    let hasTok = false;
    for (let i = 0; i < segment.length; i++) {
      const ch = segment[i];
      if (esc) { cur += ch; esc = false; hasTok = true; continue; }
      if (ch === '\\' && !inS) { esc = true; continue; }
      if (ch === "'" && !inD) { inS = !inS; hasTok = true; continue; }
      if (ch === '"' && !inS) { inD = !inD; hasTok = true; continue; }
      if (!inS && !inD && /\s/.test(ch)) {
        if (hasTok) { tokens.push(cur); cur = ''; hasTok = false; }
        continue;
      }
      cur += ch;
      hasTok = true;
    }
    if (hasTok) tokens.push(cur);
    return tokens;
  }

  // ---- Terminal setup ----
  const term = new window.Terminal({
    cursorBlink: true,
    cursorStyle: 'block',
    fontSize: 11.5,
    lineHeight: 1.18,
    fontFamily: '"JetBrains Mono", "Fira Code", "Cascadia Code", ui-monospace, SFMono-Regular, Menlo, Monaco, Consolas, monospace',
    theme: {
      background: '#0b0f19',
      foreground: '#e2e8f0',
      cursor: '#38bdf8',
      cursorAccent: '#0b0f19',
      selectionBackground: 'rgba(56, 189, 248, 0.28)',
      black: '#1e293b',
      red: '#f87171',
      green: '#4ade80',
      yellow: '#facc15',
      blue: '#60a5fa',
      magenta: '#c084fc',
      cyan: '#22d3ee',
      white: '#f1f5f9',
      brightBlack: '#475569',
      brightRed: '#fca5a5',
      brightGreen: '#86efac',
      brightYellow: '#fde047',
      brightBlue: '#93c5fd',
      brightMagenta: '#d8b4fe',
      brightCyan: '#67e8f9',
      brightWhite: '#ffffff',
    },
    allowProposedApi: true,
    scrollback: 5000,
  });

  const fitAddon = new window.FitAddon.FitAddon();
  term.loadAddon(fitAddon);
  const termEl = document.getElementById('terminal');
  term.open(termEl);
  function safeFit() {
    try { fitAddon.fit(); } catch (_) {}
  }
  safeFit();
  if (window.ResizeObserver) {
    new ResizeObserver(() => safeFit()).observe(termEl);
  }
  window.addEventListener('resize', safeFit);

  // ---- Status badges ----
  const bbBadge = document.getElementById('bb-badge');
  const astroBadge = document.getElementById('astro-badge');
  const fontSizeReadout = document.getElementById('font-size-val');

  function setBadge(el, state, label) {
    el.className = 'badge ' + state;
    el.textContent = label;
  }

  // ---- State ----
  let busyboxMod = null;
  let busyboxApplets = [];
  let astroCompiled = null;
  let sepl18Bytes = null;
  let cwd = '/home/web_user';
  const env = {
    USER: 'web_user',
    HOME: '/home/web_user',
    HOST: 'wasm-astro',
    SHELL: '/bin/sh',
    TERM: 'xterm-256color',
    PATH: '/bin:/usr/bin',
  };
  let lineBuf = '';
  let cursorPos = 0;
  let cmdHistory = [];
  let histIdx = -1;
  let running = false;

  // ---- FIGlet compact block font (A-Z, 0-9, space, punctuation) ----
  const FIG_FONT = {
    'A': ['  ▄█▄  ', ' █   █ ', ' █████ ', ' █   █ ', ' █   █ '],
    'B': [' ████▄ ', ' █   █ ', ' ████▄ ', ' █   █ ', ' ████▀ '],
    'C': ['  ████ ', ' █     ', ' █     ', ' █     ', '  ████ '],
    'D': [' ████▄ ', ' █   █ ', ' █   █ ', ' █   █ ', ' ████▀ '],
    'E': [' █████ ', ' █     ', ' ████  ', ' █     ', ' █████ '],
    'F': [' █████ ', ' █     ', ' ████  ', ' █     ', ' █     '],
    'G': ['  ████ ', ' █     ', ' █  ██ ', ' █   █ ', '  ████ '],
    'H': [' █   █ ', ' █   █ ', ' █████ ', ' █   █ ', ' █   █ '],
    'I': [' █████ ', '   █   ', '   █   ', '   █   ', ' █████ '],
    'J': ['   ███ ', '    █  ', '    █  ', ' █  █  ', '  ██   '],
    'K': [' █   █ ', ' █  █  ', ' ███   ', ' █  █  ', ' █   █ '],
    'L': [' █     ', ' █     ', ' █     ', ' █     ', ' █████ '],
    'M': [' █   █ ', ' ██ ██ ', ' █ █ █ ', ' █   █ ', ' █   █ '],
    'N': [' █   █ ', ' ██  █ ', ' █ █ █ ', ' █  ██ ', ' █   █ '],
    'O': ['  ███  ', ' █   █ ', ' █   █ ', ' █   █ ', '  ███  '],
    'P': [' ████▄ ', ' █   █ ', ' ████▀ ', ' █     ', ' █     '],
    'Q': ['  ███  ', ' █   █ ', ' █ █ █ ', ' █  █  ', '  ██ █ '],
    'R': [' ████▄ ', ' █   █ ', ' ████▀ ', ' █  █  ', ' █   █ '],
    'S': ['  ████ ', ' █     ', '  ███  ', '     █ ', ' ████  '],
    'T': [' █████ ', '   █   ', '   █   ', '   █   ', '   █   '],
    'U': [' █   █ ', ' █   █ ', ' █   █ ', ' █   █ ', '  ███  '],
    'V': [' █   █ ', ' █   █ ', '  █ █  ', '  █ █  ', '   █   '],
    'W': [' █   █ ', ' █   █ ', ' █ █ █ ', ' ██ ██ ', ' █   █ '],
    'X': [' █   █ ', '  █ █  ', '   █   ', '  █ █  ', ' █   █ '],
    'Y': [' █   █ ', '  █ █  ', '   █   ', '   █   ', '   █   '],
    'Z': [' █████ ', '    █  ', '   █   ', '  █    ', ' █████ '],
    '0': ['  ███  ', ' █  ██ ', ' █ █ █ ', ' ██  █ ', '  ███  '],
    '1': ['   █   ', '  ██   ', '   █   ', '   █   ', '  ███  '],
    '2': ['  ███  ', '     █ ', '  ███  ', ' █     ', ' █████ '],
    '3': ['  ███  ', '     █ ', '  ███  ', '     █ ', '  ███  '],
    '4': [' █   █ ', ' █   █ ', ' █████ ', '     █ ', '     █ '],
    '5': [' █████ ', ' █     ', ' ████  ', '     █ ', ' ████  '],
    '6': ['  ████ ', ' █     ', ' ████▄ ', ' █   █ ', '  ███  '],
    '7': [' █████ ', '    █  ', '   █   ', '  █    ', '  █    '],
    '8': ['  ███  ', ' █   █ ', '  ███  ', ' █   █ ', '  ███  '],
    '9': ['  ███  ', ' █   █ ', '  ████ ', '     █ ', '  ███  '],
    ' ': ['    ', '    ', '    ', '    ', '    '],
    '-': ['       ', '       ', '  ███  ', '       ', '       '],
    '.': ['   ', '   ', '   ', '   ', ' █ '],
    '!': [' █ ', ' █ ', ' █ ', '   ', ' █ '],
    ':': ['   ', ' █ ', '   ', ' █ ', '   '],
    '/': ['    █ ', '   █  ', '  █   ', ' █    ', '█     '],
  };

  function renderFiglet(text) {
    const up = (text || 'ASTRO').toUpperCase();
    const lines = ['', '', '', '', ''];
    for (const ch of up) {
      const g = FIG_FONT[ch] || FIG_FONT[' '];
      for (let r = 0; r < 5; r++) lines[r] += g[r];
    }
    return lines.join('\n') + '\n';
  }

  function renderLolcat(text) {
    const clean = text.replace(/\x1b\[[0-9;]*m/g, '');
    const out = [];
    const lines = clean.split('\n');
    for (let y = 0; y < lines.length; y++) {
      let row = '';
      for (let x = 0; x < lines[y].length; x++) {
        const ch = lines[y][x];
        if (ch === ' ' || ch === '\t') { row += ch; continue; }
        const freq = 0.16;
        const i = x + y * 2.1;
        const r = Math.round(Math.sin(freq * i + 0) * 127 + 128);
        const g = Math.round(Math.sin(freq * i + 2 * Math.PI / 3) * 127 + 128);
        const b = Math.round(Math.sin(freq * i + 4 * Math.PI / 3) * 127 + 128);
        row += `\x1b[38;2;${r};${g};${b}m${ch}`;
      }
      out.push(row + '\x1b[0m');
    }
    return out.join('\n');
  }

  const FORTUNES = [
    '"Astronomy compels the soul to look upward, and leads us from this world to another." — Plato',
    '"There is no shortage of faultfinding critics; wait for the Full Moon and look at the stars." — SwissEph Proverb',
    '"Keep it simple, keep it POSIX, compile it to WebAssembly."',
    '"A single self-contained HTML file walks into a browser... and needs zero server."',
    '"Astrology is a language. If you understand this language, the sky speaks to you." — Dane Rudhyar',
    '"Programs must be written for people to read, and only incidentally for machines to execute." — Abelson & Sussman',
    '"In BusyBox we trust: 48 coreutils in 222 KB of WASM."',
    '"The stars incline, they do not bind." — Classical Maxim',
    '"Simplicity is prerequisite for reliability." — Edsger W. Dijkstra',
    '"Everything is a file — even in memory inside a browser tab."',
  ];

  function renderCowsay(msg, variant) {
    const text = (msg || 'Moo! Try: astro chart').trim();
    const maxW = 44;
    const words = text.split(/\s+/);
    const lines = [];
    let cur = '';
    for (const w of words) {
      if ((cur + ' ' + w).trim().length > maxW) {
        if (cur) lines.push(cur);
        cur = w;
      } else {
        cur = (cur + ' ' + w).trim();
      }
    }
    if (cur) lines.push(cur);
    const w = Math.max(...lines.map(l => l.length), 4);
    const top = ' ' + '_'.repeat(w + 2);
    const bot = ' ' + '-'.repeat(w + 2);
    const body = lines.map((l, i) => {
      const pad = l + ' '.repeat(w - l.length);
      if (lines.length === 1) return `< ${pad} >`;
      if (i === 0) return `/ ${pad} \\`;
      if (i === lines.length - 1) return `\\ ${pad} /`;
      return `| ${pad} |`;
    }).join('\n');

    if (variant === 'tux') {
      return `${top}\n${body}\n${bot}\n` +
`   \\
    \\
        .--.
       |o_o |
       |:_/ |
      //   \\ \\
     (|     | )
    /'\\_   _/'\\
    \\___)=(___/\n`;
    }
    if (variant === 'dragon') {
      return `${top}\n${body}\n${bot}\n` +
`      \\                    / \\  //\\
       \\    |\\___/|      /   \\//  \\\\
            /0  0  \\__  /    //  | \\ \\
           /     /  \\/_/    //   |  \\  \\
           @_^_@'/   \\/_   //    |   \\   \\
           //_^_/     \\/_ //     |    \\    \\\n`;
    }
    return `${top}\n${body}\n${bot}\n` +
`        \\   ^__^
         \\  (oo)\\_______
            (__)\\       )\\/\\
                ||----w |
                ||     ||\n`;
  }

  function renderNeofetch() {
    const art = [
      '\x1b[36m        .  *   .      ',
      '\x1b[36m      .   _..._   .   ',
      '\x1b[34m     *  .:::::::.  *  ',
      '\x1b[34m    .  :::::::::::  . ',
      '\x1b[35m   ---:::::::::::::---',
      '\x1b[35m    .  :::::::::::  . ',
      '\x1b[34m     *  \':::::::\'  *  ',
      '\x1b[36m      .   \'\'\'\'\'   .   ',
      '\x1b[36m        *   .   *     ',
      '                      ',
    ];
    const ua = navigator.userAgent || 'Browser';
    const shortUA = ua.length > 36 ? ua.slice(0, 36) + '…' : ua;
    const cores = navigator.hardwareConcurrency || '?';
    const dims = `${term.cols}x${term.rows} (xterm.js 5.5.0)`;
    const info = [
      `\x1b[1;36m${env.USER}@${env.HOST}\x1b[0m`,
      '\x1b[90m---------------------------\x1b[0m',
      `\x1b[1;33mOS:\x1b[0m       Browser WASM32 Sandbox`,
      `\x1b[1;33mShell:\x1b[0m    BusyBox 1.37.0 WASM (${busyboxApplets.length} applets)`,
      `\x1b[1;33mAstro:\x1b[0m    sweetpotatopress/astro 0.78.8`,
      `\x1b[1;33mEphemeris:\x1b[0mSwissEph 3 (sepl_18.se3, 1800-2400)`,
      `\x1b[1;33mTerminal:\x1b[0m ${dims}`,
      `\x1b[1;33mCPU:\x1b[0m      ${cores} logical cores`,
      `\x1b[1;33mPlatform:\x1b[0m ${shortUA}`,
      `\x1b[1;33mRuntime:\x1b[0m  No COOP/COEP · No SharedArrayBuffer`,
    ];
    let out = '';
    for (let i = 0; i < Math.max(art.length, info.length); i++) {
      out += (art[i] || '                      ') + '  ' + (info[i] || '') + '\x1b[0m\n';
    }
    out += '\n                        ' +
      '\x1b[40m   \x1b[41m   \x1b[42m   \x1b[43m   \x1b[44m   \x1b[45m   \x1b[46m   \x1b[47m   \x1b[0m\n';
    return out;
  }

  // ---- Init BusyBox WASM ----
  async function initBusyBox() {
    let captureOut = '';
    let captureErr = '';
    setBadge(bbBadge, '', 'BusyBox: decoding…');
    const bbBytes = await loadAssetBytes('busyboxWasm', (window.__ASSET_BASE__ || './assets/') + 'busybox.wasm');

    busyboxMod = await window.BusyBoxModule({
      wasmBinary: bbBytes,
      thisProgram: 'busybox',
      noInitialRun: true,
      print: (s) => { captureOut += s + '\n'; },
      printErr: (s) => { captureErr += s + '\n'; },
    });

    // Seed virtual filesystem
    try { busyboxMod.FS.mkdirTree('/home/web_user'); } catch (_) {}
    try { busyboxMod.FS.mkdirTree('/etc'); } catch (_) {}
    try { busyboxMod.FS.mkdirTree('/tmp'); } catch (_) {}
    try { busyboxMod.FS.mkdirTree('/ephe'); } catch (_) {}

    busyboxMod.FS.writeFile('/home/web_user/README.txt',
`sweetpotatopress/astro — WebAssembly Browser Variant
=====================================================
This terminal runs two genuine WebAssembly binaries entirely in your browser:
  1. busybox.wasm (BusyBox 1.37.0, 48 real POSIX applets)
  2. astro.wasm   (Compiled from sweetpotatopress/astro + Swiss Ephemeris 3)

No server, no SharedArrayBuffer, and no COOP/COEP headers are required.

Try:
  astro                  Draw ASCII zodiac wheel & planetary ephemeris
  astro stars            All 33 fixed stars from sweetpotatopress/astro
  astro aspects          Major Ptolemaic aspects
  astro houses           House cusps (W/P/K/O/E/R/C/B/M)
  astro lots             7 Hellenistic lots
  astro eclipse          Next solar & lunar eclipses
  astro zr               Zodiacal Releasing (L1)
  astro firdaria         Firdaria time lords
  neofetch               System & WASM runtime info
  fortune | cowsay | lolcat
  figlet ASTRO | lolcat
  busybox --list         List all 48 compiled BusyBox applets
`);
    busyboxMod.FS.writeFile('/home/web_user/notes.txt',
`Default coordinates: Ann Arbor, MI (42.2808, -83.7430), Whole Sign ('W')
Example: astro chart 1995-07-14 12:30 40.7128 -74.0060 P
Example: astro houses 2026-12-23 19:52 51.5074 -0.1278 K
`);
    busyboxMod.FS.writeFile('/home/web_user/sample.sh',
`echo "Running inside real BusyBox WASM sh!"
seq 1 5 | awk '{print "  step " $1 " -> square = " $1*$1}'
`);
    busyboxMod.FS.writeFile('/etc/os-release',
`NAME="Astro-WASM BrowserOS"
VERSION="0.78.8"
ID=astrowasm
PRETTY_NAME="Astro-WASM (BusyBox 1.37.0 + SwissEph 3)"
`);
    busyboxMod.FS.chdir('/home/web_user');

    // Query compiled applet list
    captureOut = ''; captureErr = '';
    busyboxMod.callMain(['--list']);
    busyboxApplets = captureOut.trim().split(/\s+/).filter(Boolean);

    // Expose output capture helper
    busyboxMod.__run = function (argv, stdinStr) {
      captureOut = ''; captureErr = '';
      const stdinBytes = stdinStr ? new TextEncoder().encode(stdinStr) : new Uint8Array(0);
      let stdinPos = 0;
      const oldGetChar = busyboxMod.FS.getDevice(busyboxMod.FS.makedev(5, 0))?.stream_ops?.read;
      // Temporarily wire TTY input for piped commands
      const tty0 = busyboxMod.FS.streams[0]?.tty;
      const oldGet = tty0?.ops?.get_char;
      if (tty0 && tty0.ops) {
        tty0.ops.get_char = () => (stdinPos < stdinBytes.length ? stdinBytes[stdinPos++] : null);
      }
      // Make sure stdout/stderr flush clean
      const tty1 = busyboxMod.FS.streams[1]?.tty;
      const tty2 = busyboxMod.FS.streams[2]?.tty;
      if (tty1) tty1.output = [];
      if (tty2) tty2.output = [];
      try {
        busyboxMod.FS.chdir(cwd);
      } catch (_) {}
      let code = 0;
      try {
        busyboxMod.callMain(argv);
      } catch (e) {
        if (e && typeof e.status === 'number') code = e.status;
        else captureErr += String(e) + '\n';
      }
      if (tty1?.ops?.fsync) tty1.ops.fsync(tty1);
      if (tty2?.ops?.fsync) tty2.ops.fsync(tty2);
      if (tty0 && tty0.ops && oldGet) tty0.ops.get_char = oldGet;
      try { cwd = busyboxMod.FS.cwd(); } catch (_) {}
      return { out: captureOut, err: captureErr, code };
    };

    setBadge(bbBadge, 'ok', `BusyBox WASM · ${busyboxApplets.length} applets`);
  }

  // ---- Init astro.wasm (WASI preview1) ----
  async function initAstro() {
    setBadge(astroBadge, '', 'astro.wasm: decoding…');
    const [astroBytes, epheBytes] = await Promise.all([
      loadAssetBytes('astroWasm', (window.__ASSET_BASE__ || './assets/') + 'astro.wasm'),
      loadAssetBytes('sepl18', (window.__ASSET_BASE__ || './assets/') + 'sepl_18.se3'),
    ]);
    sepl18Bytes = epheBytes;
    astroCompiled = await WebAssembly.compile(astroBytes);
    setBadge(astroBadge, 'ok', 'astro.wasm · SwissEph 3');
  }

  async function runAstroWasm(args) {
    if (!astroCompiled || !sepl18Bytes) {
      return { out: '', err: 'astro.wasm is still loading...\n', code: 1 };
    }
    let out = '', errOut = '';
    const encoder = new TextEncoder();
    const decoder = new TextDecoder();
    let mem = null;
    const argv = ['astro', ...args];
    const argvBytes = argv.map(a => encoder.encode(a + '\0'));
    const WASI_EBADF = 8, WASI_ENOENT = 44, WASI_EINVAL = 28;
    const files = { 'sepl_18.se3': sepl18Bytes };
    const fds = new Map();
    let nextFd = 4;

    const wasi = {
      args_sizes_get(pargc, pargv_buf_size) {
        const dv = new DataView(mem.buffer);
        dv.setUint32(pargc, argvBytes.length, true);
        dv.setUint32(pargv_buf_size, argvBytes.reduce((s, b) => s + b.length, 0), true);
        return 0;
      },
      args_get(pargv, pargv_buf) {
        const dv = new DataView(mem.buffer);
        const u8 = new Uint8Array(mem.buffer);
        let off = pargv_buf;
        for (let i = 0; i < argvBytes.length; i++) {
          dv.setUint32(pargv + i * 4, off, true);
          u8.set(argvBytes[i], off);
          off += argvBytes[i].length;
        }
        return 0;
      },
      environ_sizes_get(pc, pb) {
        const dv = new DataView(mem.buffer);
        dv.setUint32(pc, 0, true); dv.setUint32(pb, 0, true); return 0;
      },
      environ_get() { return 0; },
      fd_prestat_get(fd, pbuf) {
        if (fd === 3) {
          const dv = new DataView(mem.buffer);
          dv.setUint8(pbuf, 0);
          dv.setUint32(pbuf + 4, 5, true);
          return 0;
        }
        return WASI_EBADF;
      },
      fd_prestat_dir_name(fd, pathPtr, pathLen) {
        if (fd !== 3) return WASI_EBADF;
        const u8 = new Uint8Array(mem.buffer);
        u8.set(encoder.encode('/ephe').subarray(0, pathLen), pathPtr);
        return 0;
      },
      fd_fdstat_get(fd, p) {
        const dv = new DataView(mem.buffer);
        if (fd <= 2) {
          dv.setUint8(p, 2);
          dv.setUint16(p + 2, 0, true);
          dv.setBigUint64(p + 8, 0n, true);
          dv.setBigUint64(p + 16, 0n, true);
          return 0;
        }
        if (fd === 3) {
          dv.setUint8(p, 3);
          dv.setUint16(p + 2, 0, true);
          dv.setBigUint64(p + 8, 0xffffffffffffffffn, true);
          dv.setBigUint64(p + 16, 0xffffffffffffffffn, true);
          return 0;
        }
        if (fds.has(fd)) {
          dv.setUint8(p, 4);
          dv.setUint16(p + 2, 0, true);
          dv.setBigUint64(p + 8, 0xffffffffffffffffn, true);
          dv.setBigUint64(p + 16, 0n, true);
          return 0;
        }
        return WASI_EBADF;
      },
      fd_fdstat_set_flags() { return 0; },
      path_open(dirfd, dirflags, pathPtr, pathLen, oflags, rightsBase, rightsInh, fdflags, pfd) {
        const u8 = new Uint8Array(mem.buffer);
        const name = decoder.decode(u8.subarray(pathPtr, pathPtr + pathLen)).replace(/^\.?\//, '');
        if (files[name]) {
          const fd = nextFd++;
          fds.set(fd, { data: files[name], pos: 0 });
          new DataView(mem.buffer).setUint32(pfd, fd, true);
          return 0;
        }
        return WASI_ENOENT;
      },
      fd_close(fd) { fds.delete(fd); return 0; },
      fd_read(fd, piovs, iovs_len, pnread) {
        const dv = new DataView(mem.buffer);
        const u8 = new Uint8Array(mem.buffer);
        const f = fds.get(fd);
        if (!f) { dv.setUint32(pnread, 0, true); return 0; }
        let total = 0;
        for (let i = 0; i < iovs_len; i++) {
          const ptr = dv.getUint32(piovs + i * 8, true);
          const len = dv.getUint32(piovs + i * 8 + 4, true);
          const rem = Math.max(0, f.data.length - f.pos);
          const n = Math.min(len, rem);
          if (n > 0) { u8.set(f.data.subarray(f.pos, f.pos + n), ptr); f.pos += n; total += n; }
          if (n < len) break;
        }
        dv.setUint32(pnread, total, true);
        return 0;
      },
      fd_seek(fd, offset, whence, pnewoffset) {
        const f = fds.get(fd);
        if (!f) return WASI_EBADF;
        const off = Number(offset);
        let next = f.pos;
        if (whence === 0) next = off;
        else if (whence === 1) next = f.pos + off;
        else if (whence === 2) next = f.data.length + off;
        else return WASI_EINVAL;
        if (next < 0) return WASI_EINVAL;
        f.pos = next;
        new DataView(mem.buffer).setBigUint64(pnewoffset, BigInt(f.pos), true);
        return 0;
      },
      fd_write(fd, piovs, iovs_len, pnwritten) {
        const dv = new DataView(mem.buffer);
        const u8 = new Uint8Array(mem.buffer);
        let written = 0;
        for (let i = 0; i < iovs_len; i++) {
          const ptr = dv.getUint32(piovs + i * 8, true);
          const len = dv.getUint32(piovs + i * 8 + 4, true);
          const chunk = decoder.decode(u8.subarray(ptr, ptr + len));
          if (fd === 1) out += chunk;
          else if (fd === 2) errOut += chunk;
          written += len;
        }
        dv.setUint32(pnwritten, written, true);
        return 0;
      },
      clock_time_get(_id, _prec, timePtr) {
        try {
          new DataView(mem.buffer).setBigUint64(timePtr, BigInt(Date.now()) * 1000000n, true);
          return 0;
        } catch (_) {
          return 0;
        }
      },
      random_get(bufPtr, bufLen) {
        const u8 = new Uint8Array(mem.buffer);
        if (globalThis.crypto && crypto.getRandomValues) {
          crypto.getRandomValues(u8.subarray(bufPtr, bufPtr + bufLen));
        } else {
          for (let i = 0; i < bufLen; i++) u8[bufPtr + i] = Math.floor(Math.random() * 256);
        }
        return 0;
      },
      proc_exit(code) { throw { __wasiExit: code }; },
    };

    const inst = await WebAssembly.instantiate(astroCompiled, { wasi_snapshot_preview1: wasi });
    mem = inst.exports.memory;
    let exitCode = 0;
    try { inst.exports._start(); } catch (e) {
      if (e && '__wasiExit' in e) exitCode = e.__wasiExit;
      else errOut += String(e) + '\n';
    }
    return { out, err: errOut, code: exitCode };
  }

  // ---- Built-in commands ----
  const BUILTINS = [
    'help', 'clear', 'cd', 'pwd', 'whoami', 'hostname', 'uname', 'history',
    'neofetch', 'cowsay', 'figlet', 'fortune', 'lolcat', 'astro', 'busybox',
    'export', 'reset'
  ];

  function resolvePath(p) {
    if (!p) return cwd;
    if (p.startsWith('~')) p = env.HOME + p.slice(1);
    const full = p.startsWith('/') ? p : (cwd + '/' + p);
    const parts = full.split('/').filter(Boolean);
    const norm = [];
    for (const part of parts) {
      if (part === '.') continue;
      if (part === '..') norm.pop();
      else norm.push(part);
    }
    return '/' + norm.join('/');
  }

  function showHelp() {
    return `\x1b[1;36mastro-wasm Shell — Available Commands\x1b[0m
\x1b[1;33mAstrology (real astro.wasm + Swiss Ephemeris 3 / sepl_18.se3, 1800-2400 AD):\x1b[0m
  astro [chart] [YYYY-MM-DD] [HH:MM] [lat] [lon] [sys]   Zodiac wheel & ephemeris
  astro stars   [YYYY-MM-DD] [HH:MM]                     33 fixed stars (swe_fixstar2_ut)
  astro aspects [YYYY-MM-DD] [HH:MM] [lat] [lon]         Major Ptolemaic aspects
  astro houses  [YYYY-MM-DD] [HH:MM] [lat] [lon] [sys]   House cusps (W/P/K/O/E/R/C/B/M)
  astro lots    [YYYY-MM-DD] [HH:MM] [lat] [lon]         7 Hellenistic lots
  astro eclipse [YYYY-MM-DD]                             Next solar & lunar eclipses
  astro zr      [YYYY-MM-DD] [HH:MM] [lat] [lon]         Zodiacal Releasing (L1)
  astro firdaria[YYYY-MM-DD] [HH:MM] [lat] [lon]         Firdaria time lords

\x1b[1;33mneofetch & Friends:\x1b[0m
  neofetch        System & WASM runtime summary with ANSI logo
  cowsay [-f cow|tux|dragon] <text>   ASCII speech bubble (pipe-friendly)
  figlet <text>   Large block banner text
  fortune         Random astronomy / Unix quote
  lolcat          24-bit truecolor rainbow filter (great with pipes!)
  uname [-a]      OS & WASM32 architecture info

\x1b[1;33mBusyBox 1.37.0 WASM (${busyboxApplets.length} real POSIX applets):\x1b[0m
  ${busyboxApplets.join(', ')}

\x1b[1;33mShell Features:\x1b[0m
  Pipes (\x1b[36m|\x1b[0m), redirects (\x1b[36m>\x1b[0m, \x1b[36m>>\x1b[0m), history (↑/↓), tab completion,
  Ctrl+A/E/U/K/W/L/C, \x1b[36mcd\x1b[0m, \x1b[36mclear\x1b[0m, \x1b[36mbusybox --list\x1b[0m.
  Try: \x1b[32mfortune | cowsay | lolcat\x1b[0m  or  \x1b[32mastro aspects | grep Trin\x1b[0m
`;
  }

  async function execSingle(tokens, stdinText) {
    if (!tokens.length) return { out: '', err: '', code: 0 };
    const cmd = tokens[0];
    const args = tokens.slice(1);

    if (cmd === 'clear' || cmd === 'reset') {
      term.clear();
      return { out: '', err: '', code: 0 };
    }
    if (cmd === 'help') return { out: showHelp(), err: '', code: 0 };
    if (cmd === 'whoami') return { out: env.USER + '\n', err: '', code: 0 };
    if (cmd === 'hostname') return { out: env.HOST + '\n', err: '', code: 0 };
    if (cmd === 'pwd') return { out: cwd + '\n', err: '', code: 0 };
    if (cmd === 'history') {
      return { out: cmdHistory.map((h, i) => `  ${i + 1}  ${h}`).join('\n') + (cmdHistory.length ? '\n' : ''), err: '', code: 0 };
    }
    if (cmd === 'cd') {
      const target = resolvePath(args[0] || env.HOME);
      try {
        const st = busyboxMod.FS.stat(target);
        if (!busyboxMod.FS.isDir(st.mode)) return { out: '', err: `cd: ${target}: Not a directory\n`, code: 1 };
        cwd = target;
        busyboxMod.FS.chdir(cwd);
        return { out: '', err: '', code: 0 };
      } catch (_) {
        return { out: '', err: `cd: ${args[0] || target}: No such file or directory\n`, code: 1 };
      }
    }
    if (cmd === 'export') {
      for (const a of args) {
        const eq = a.indexOf('=');
        if (eq > 0) env[a.slice(0, eq)] = a.slice(eq + 1);
      }
      return { out: '', err: '', code: 0 };
    }
    if (cmd === 'uname') {
      const flag = args.join('');
      if (flag.includes('a')) return { out: 'WASM-Linux wasm-astro 1.37.0-busybox #1 WASM32 SwissEph-3 Browser/JS\n', err: '', code: 0 };
      if (flag.includes('m')) return { out: 'wasm32\n', err: '', code: 0 };
      if (flag.includes('r')) return { out: '1.37.0-busybox\n', err: '', code: 0 };
      if (flag.includes('o')) return { out: 'Browser/WASM32\n', err: '', code: 0 };
      return { out: 'WASM-Linux\n', err: '', code: 0 };
    }
    if (cmd === 'neofetch') return { out: renderNeofetch(), err: '', code: 0 };
    if (cmd === 'fortune') {
      const pick = FORTUNES[Math.floor(Math.random() * FORTUNES.length)];
      return { out: pick + '\n', err: '', code: 0 };
    }
    if (cmd === 'cowsay') {
      let variant = 'cow';
      const rest = [];
      for (let i = 0; i < args.length; i++) {
        if (args[i] === '-f' && args[i + 1]) { variant = args[++i]; }
        else rest.push(args[i]);
      }
      const msg = rest.length ? rest.join(' ') : (stdinText || '');
      return { out: renderCowsay(msg, variant), err: '', code: 0 };
    }
    if (cmd === 'figlet') {
      const text = args.length ? args.join(' ') : (stdinText || 'ASTRO').trim();
      return { out: renderFiglet(text), err: '', code: 0 };
    }
    if (cmd === 'lolcat') {
      const text = args.length ? args.join(' ') : (stdinText || '');
      return { out: renderLolcat(text) + '\n', err: '', code: 0 };
    }
    if (cmd === 'astro') {
      return await runAstroWasm(args);
    }
    if (cmd === 'busybox') {
      return busyboxMod.__run(args, stdinText);
    }
    if (busyboxApplets.includes(cmd)) {
      return busyboxMod.__run([cmd, ...args], stdinText);
    }
    return { out: '', err: `${cmd}: command not found (type 'help' for available commands)\n`, code: 127 };
  }

  async function executeLine(rawLine) {
    const trimmed = rawLine.trim();
    if (!trimmed) return;
    cmdHistory.push(trimmed);
    histIdx = cmdHistory.length;

    // Split pipelines
    const segments = parseCommandLine(trimmed);
    let data = '';
    for (let i = 0; i < segments.length; i++) {
      let seg = segments[i];
      // Check output redirection on last segment: > or >>
      let redirectPath = null, append = false;
      const tokensRaw = tokenize(seg);
      const tokens = [];
      for (let t = 0; t < tokensRaw.length; t++) {
        if ((tokensRaw[t] === '>' || tokensRaw[t] === '>>') && tokensRaw[t + 1]) {
          append = tokensRaw[t] === '>>';
          redirectPath = resolvePath(tokensRaw[++t]);
        } else {
          tokens.push(tokensRaw[t]);
        }
      }
      const res = await execSingle(tokens, data);
      if (res.err) term.write(toCRLF(res.err));
      if (redirectPath) {
        try {
          let content = res.out;
          if (append) {
            try { content = busyboxMod.FS.readFile(redirectPath, { encoding: 'utf8' }) + content; } catch (_) {}
          }
          busyboxMod.FS.writeFile(redirectPath, content);
          data = '';
        } catch (e) {
          term.write(toCRLF(`redirect error: ${redirectPath}: ${e}\n`));
        }
      } else {
        data = res.out;
      }
    }
    if (data) term.write(toCRLF(data));
  }

  function promptStr() {
    const shortCwd = cwd.startsWith(env.HOME) ? '~' + cwd.slice(env.HOME.length) : cwd;
    return `\x1b[1;32m${env.USER}@${env.HOST}\x1b[0m:\x1b[1;34m${shortCwd}\x1b[0m$ `;
  }

  function writePrompt() {
    term.write(promptStr());
  }

  function redrawLine() {
    const p = promptStr();
    term.write('\r\x1b[2K' + p + lineBuf);
    const tail = lineBuf.length - cursorPos;
    if (tail > 0) term.write(`\x1b[${tail}D`);
  }

  async function submitLine(line) {
    term.write('\r\n');
    lineBuf = '';
    cursorPos = 0;
    running = true;
    try {
      await executeLine(line);
    } catch (e) {
      term.write(toCRLF(`error: ${e}\n`));
    }
    running = false;
    writePrompt();
  }

  async function runQuickCommand(cmd) {
    if (running) return;
    lineBuf = cmd;
    cursorPos = cmd.length;
    redrawLine();
    await submitLine(cmd);
    term.focus();
  }

  // ---- Autocomplete ----
  function handleTab() {
    const before = lineBuf.slice(0, cursorPos);
    const parts = before.split(/\s+/);
    const partial = parts[parts.length - 1] || '';
    if (parts.length <= 1) {
      const candidates = [...new Set([...BUILTINS, ...busyboxApplets])].filter(c => c.startsWith(partial)).sort();
      if (candidates.length === 1) {
        const add = candidates[0].slice(partial.length) + ' ';
        lineBuf = before + add + lineBuf.slice(cursorPos);
        cursorPos += add.length;
        redrawLine();
      } else if (candidates.length > 1) {
        term.write('\r\n' + candidates.join('  ') + '\r\n');
        redrawLine();
      }
    } else if (parts[0] === 'astro' && parts.length === 2) {
      const sub = ['chart', 'stars', 'aspects', 'houses', 'lots', 'eclipse', 'zr', 'firdaria', '-v', '-h']
        .filter(c => c.startsWith(partial));
      if (sub.length === 1) {
        const add = sub[0].slice(partial.length) + ' ';
        lineBuf = before + add + lineBuf.slice(cursorPos);
        cursorPos += add.length;
        redrawLine();
      } else if (sub.length > 1) {
        term.write('\r\n' + sub.join('  ') + '\r\n');
        redrawLine();
      }
    } else if (busyboxMod) {
      try {
        const dir = cwd;
        const entries = busyboxMod.FS.readdir(dir).filter(n => n !== '.' && n !== '..' && n.startsWith(partial));
        if (entries.length === 1) {
          const add = entries[0].slice(partial.length);
          lineBuf = before + add + lineBuf.slice(cursorPos);
          cursorPos += add.length;
          redrawLine();
        } else if (entries.length > 1) {
          term.write('\r\n' + entries.join('  ') + '\r\n');
          redrawLine();
        }
      } catch (_) {}
    }
  }

  // ---- Key handling ----
  term.onData((data) => {
    if (running) return;
    for (let i = 0; i < data.length; i++) {
      const code = data.charCodeAt(i);
      if (data.startsWith('\x1b[A', i)) { // Up
        if (cmdHistory.length && histIdx > 0) {
          histIdx--;
          lineBuf = cmdHistory[histIdx];
          cursorPos = lineBuf.length;
          redrawLine();
        }
        i += 2; continue;
      }
      if (data.startsWith('\x1b[B', i)) { // Down
        if (histIdx < cmdHistory.length - 1) {
          histIdx++;
          lineBuf = cmdHistory[histIdx];
        } else {
          histIdx = cmdHistory.length;
          lineBuf = '';
        }
        cursorPos = lineBuf.length;
        redrawLine();
        i += 2; continue;
      }
      if (data.startsWith('\x1b[C', i)) { // Right
        if (cursorPos < lineBuf.length) { cursorPos++; term.write('\x1b[C'); }
        i += 2; continue;
      }
      if (data.startsWith('\x1b[D', i)) { // Left
        if (cursorPos > 0) { cursorPos--; term.write('\x1b[D'); }
        i += 2; continue;
      }
      if (data.startsWith('\x1b[3~', i)) { // Delete
        if (cursorPos < lineBuf.length) {
          lineBuf = lineBuf.slice(0, cursorPos) + lineBuf.slice(cursorPos + 1);
          redrawLine();
        }
        i += 3; continue;
      }
      if (data.startsWith('\x1b[H', i) || code === 1) { // Home / Ctrl+A
        cursorPos = 0; redrawLine();
        if (data.startsWith('\x1b[H', i)) i += 2;
        continue;
      }
      if (data.startsWith('\x1b[F', i) || code === 5) { // End / Ctrl+E
        cursorPos = lineBuf.length; redrawLine();
        if (data.startsWith('\x1b[F', i)) i += 2;
        continue;
      }
      if (code === 13) { // Enter
        submitLine(lineBuf);
        return;
      }
      if (code === 127 || code === 8) { // Backspace
        if (cursorPos > 0) {
          lineBuf = lineBuf.slice(0, cursorPos - 1) + lineBuf.slice(cursorPos);
          cursorPos--;
          redrawLine();
        }
        continue;
      }
      if (code === 9) { // Tab
        handleTab();
        continue;
      }
      if (code === 12) { // Ctrl+L
        term.clear(); redrawLine();
        continue;
      }
      if (code === 3) { // Ctrl+C
        term.write('^C\r\n');
        lineBuf = ''; cursorPos = 0;
        writePrompt();
        continue;
      }
      if (code === 21) { // Ctrl+U
        lineBuf = lineBuf.slice(cursorPos);
        cursorPos = 0; redrawLine();
        continue;
      }
      if (code === 11) { // Ctrl+K
        lineBuf = lineBuf.slice(0, cursorPos);
        redrawLine();
        continue;
      }
      if (code === 23) { // Ctrl+W
        const left = lineBuf.slice(0, cursorPos).replace(/\S+\s*$/, '');
        lineBuf = left + lineBuf.slice(cursorPos);
        cursorPos = left.length;
        redrawLine();
        continue;
      }
      if (code >= 32) {
        const ch = data[i];
        lineBuf = lineBuf.slice(0, cursorPos) + ch + lineBuf.slice(cursorPos);
        cursorPos++;
        redrawLine();
      }
    }
  });

  // ---- Toolbar buttons ----
  document.querySelectorAll('[data-cmd]').forEach(btn => {
    btn.addEventListener('click', () => runQuickCommand(btn.getAttribute('data-cmd')));
  });
  document.getElementById('font-dec').addEventListener('click', () => {
    term.options.fontSize = Math.max(10, term.options.fontSize - 1);
    fontSizeReadout.textContent = term.options.fontSize + 'px';
    safeFit();
    term.focus();
  });
  document.getElementById('font-inc').addEventListener('click', () => {
    term.options.fontSize = Math.min(20, term.options.fontSize + 1);
    fontSizeReadout.textContent = term.options.fontSize + 'px';
    safeFit();
    term.focus();
  });

  // ---- Boot ----
  async function boot() {
    term.write('\x1b[1;36mBooting WebAssembly runtime (BusyBox 1.37.0 + astro.wasm / SwissEph 3)...\x1b[0m\r\n');
    try {
      await Promise.all([initBusyBox(), initAstro()]);
      safeFit();
      term.write('\x1b[32m✓ Ready.\x1b[0m Running zero-server, zero-COOP/COEP, in-browser WASM32.\r\n\r\n');
      term.write(toCRLF(renderNeofetch()));
      term.write('\r\nType \x1b[1;33mhelp\x1b[0m for commands, or click a quick-run pill above.\r\n');
      writePrompt();
      if (window.self === window.top) term.focus();
    } catch (e) {
      setBadge(bbBadge, 'err', 'Boot Error');
      setBadge(astroBadge, 'err', 'Boot Error');
      const msg = (e && e.stack) ? e.stack : String(e);
      term.write(toCRLF(`\x1b[31mFailed to initialize WASM runtime:\n${msg}\x1b[0m\n`));
      if (typeof console !== 'undefined' && console.error) console.error('astro-wasm boot error:', e);
    }
  }
  setTimeout(boot, 0);
})();
