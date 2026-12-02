// Browser side of the web build. web/sfml.cpp forwards the SFML calls the game makes to this
// object, which draws on the canvas, collects input and plays sound through Web Audio.

var Web = {
  canvas: null,
  ctx: null,
  events: [],          // [type, key or button, x, y], numbered like sf::Event and sf::Keyboard
  mouse: [-1, -1],
  images: new Map(),   // every asset, decoded before the game starts, keyed by path without extension
  sounds: new Map(),
  textures: [],
  buffers: [],
  voices: [],          // the source node each sf::Sound is playing, or null
  tracks: [],
  audio: new AudioContext(),
  unlocked: false,     // browsers only start audio after the first click or key press
  savedBest: null,

  KEYS: { KeyW: 0, KeyM: 1, Escape: 2, Space: 3, ArrowUp: 4 },
  GAINED_FOCUS: 2,
  KEY_PRESSED: 3,
  MOUSE_PRESSED: 4,
  BEST_KEY: 'jelly-drift-best',

  key(path) {
    return path.replace(/\.[^./]+$/, '');
  },

  async preload() {
    const list = await (await fetch('assets.json')).json();
    const images = list.images.map(async (path) => {
      const image = new Image();
      image.src = path;
      try {
        await image.decode();
        Web.images.set(Web.key(path), image);
      } catch (e) {
        console.error('Could not load ' + path);
      }
    });
    const sounds = list.sounds.map(async (base) => {
      const buffer = await Web.decode(base);
      if (buffer) Web.sounds.set(base, buffer);
    });
    await Promise.all([...images, ...sounds]);
  },

  // Ogg Vorbis is a tenth of the size; the WAV is there for browsers that can't decode it.
  async decode(base) {
    for (const ext of ['.ogg', '.wav']) {
      try {
        const response = await fetch(base + ext);
        if (response.ok) return await Web.audio.decodeAudioData(await response.arrayBuffer());
      } catch (e) {}
    }
    console.error('Could not load ' + base);
    return null;
  },

  // ---------------------------------------------------------------------------------------
  // Window and input
  // ---------------------------------------------------------------------------------------
  open(width, height) {
    const canvas = document.getElementById('game');
    canvas.width = width;
    canvas.height = height;
    Web.canvas = canvas;
    Web.ctx = canvas.getContext('2d', { alpha: false });
    Web.ctx.imageSmoothingEnabled = false;

    const toGame = (e) => {
      const r = canvas.getBoundingClientRect();
      return [Math.floor((e.clientX - r.left) * width / r.width),
              Math.floor((e.clientY - r.top) * height / r.height)];
    };
    addEventListener('keydown', (e) => {
      const key = Web.KEYS[e.code];
      if (key === undefined) return;
      e.preventDefault();
      Web.unlock();
      if (!e.repeat) Web.events.push([Web.KEY_PRESSED, key, 0, 0]);
    });
    addEventListener('pointerdown', (e) => {
      if (e.button !== 0) return;
      Web.unlock();
      Web.mouse = toGame(e);
      Web.events.push([Web.MOUSE_PRESSED, 0, Web.mouse[0], Web.mouse[1]]);
    });
    addEventListener('pointermove', (e) => { Web.mouse = toGame(e); });
    addEventListener('focus', () => Web.events.push([Web.GAINED_FOCUS, 0, 0, 0]));
  },

  unlock() {
    Web.unlocked = true;
    if (Web.audio.state !== 'running') Web.audio.resume();
  },

  // ---------------------------------------------------------------------------------------
  // Drawing
  // ---------------------------------------------------------------------------------------
  loadTexture(path) {
    const image = Web.images.get(Web.key(path));
    if (!image) return -1;
    Web.textures.push({
      image,
      width: image.naturalWidth,
      height: image.naturalHeight,
      repeated: false,
      tints: new Map(),
    });
    return Web.textures.length - 1;
  },

  clear(r, g, b) {
    const c = Web.ctx;
    c.setTransform(1, 0, 0, 1, 0, 0);
    c.globalAlpha = 1;
    c.fillStyle = `rgb(${r},${g},${b})`;
    c.fillRect(0, 0, Web.canvas.width, Web.canvas.height);
  },

  fillRect(x, y, w, h, r, g, b, a) {
    const c = Web.ctx;
    c.setTransform(1, 0, 0, 1, 0, 0);
    c.globalAlpha = a / 255;
    c.fillStyle = `rgb(${r},${g},${b})`;
    c.fillRect(x, y, w, h);
  },

  drawSprite(id, sx, sy, sw, sh, x, y, ox, oy, kx, ky, r, g, b, a) {
    const t = Web.textures[id];
    if (!t || a === 0 || sw <= 0 || sh <= 0) return;
    const c = Web.ctx;
    const src = (r & g & b) === 255 ? t.image : Web.tinted(t, r, g, b);
    c.globalAlpha = a / 255;
    c.setTransform(kx, 0, 0, ky, x, y);
    if (!t.repeated) {
      c.drawImage(src, sx, sy, sw, sh, -ox, -oy, sw, sh);
      return;
    }
    // a repeating texture wraps sideways, so draw the rect in pieces that each fit the image
    let u = ((sx % t.width) + t.width) % t.width;
    let dx = -ox;
    for (let left = sw; left > 0;) {
      const n = Math.min(left, t.width - u);
      c.drawImage(src, u, sy, n, sh, dx, -oy, n, sh);
      dx += n;
      left -= n;
      u = 0;
    }
  },

  // SFML multiplies a sprite's pixels by its colour. Each tint is made once and kept.
  tinted(t, r, g, b) {
    const key = (r << 16) | (g << 8) | b;
    let canvas = t.tints.get(key);
    if (!canvas) {
      canvas = document.createElement('canvas');
      canvas.width = t.width;
      canvas.height = t.height;
      const c = canvas.getContext('2d');
      c.drawImage(t.image, 0, 0);
      c.globalCompositeOperation = 'multiply';
      c.fillStyle = `rgb(${r},${g},${b})`;
      c.fillRect(0, 0, t.width, t.height);
      c.globalCompositeOperation = 'destination-in';
      c.drawImage(t.image, 0, 0);
      t.tints.set(key, canvas);
    }
    return canvas;
  },

  // ---------------------------------------------------------------------------------------
  // Sound
  // ---------------------------------------------------------------------------------------
  loadSound(path) {
    const buffer = Web.sounds.get(Web.key(path));
    if (!buffer) return -1;
    Web.buffers.push(buffer);
    return Web.buffers.length - 1;
  },

  newVoice() {
    Web.voices.push(null);
    return Web.voices.length - 1;
  },

  playVoice(v, buffer, volume, pitch, pan) {
    Web.stopVoice(v);
    // anything played before audio is allowed would all go off at once on the first click
    if (!Web.unlocked) return;
    const a = Web.audio;
    const src = new AudioBufferSourceNode(a, { buffer: Web.buffers[buffer], playbackRate: pitch });
    src.connect(new GainNode(a, { gain: volume }))
       .connect(new StereoPannerNode(a, { pan }))
       .connect(a.destination);
    src.onended = () => { if (Web.voices[v] === src) Web.voices[v] = null; };
    src.start();
    Web.voices[v] = src;
  },

  stopVoice(v) {
    const src = Web.voices[v];
    Web.voices[v] = null;
    if (src) src.stop();
  },

  openMusic(path) {
    const buffer = Web.sounds.get(Web.key(path));
    if (!buffer) return -1;
    Web.tracks.push({ buffer, loop: false, volume: 1, pitch: 1, status: 0,
                      source: null, gain: null, offset: 0, startedAt: 0 });
    return Web.tracks.length - 1;
  },

  // seconds into the track, counted at the speed it has been playing at
  musicPosition(m) {
    if (m.status !== 2) return m.offset;
    return (m.offset + (Web.audio.currentTime - m.startedAt) * m.pitch) % m.buffer.duration;
  },

  playMusic(id) {
    const m = Web.tracks[id];
    if (m.status === 2) return;
    const a = Web.audio;
    m.gain = new GainNode(a, { gain: m.volume });
    m.gain.connect(a.destination);
    m.source = new AudioBufferSourceNode(a, { buffer: m.buffer, loop: m.loop, playbackRate: m.pitch });
    m.source.connect(m.gain);
    m.source.start(0, m.offset);
    m.startedAt = a.currentTime;
    m.status = 2;
  },

  // status 1 pauses where it is, 0 stops and rewinds
  haltMusic(id, status) {
    const m = Web.tracks[id];
    m.offset = status === 1 ? Web.musicPosition(m) : 0;
    if (m.source) {
      m.source.stop();
      m.gain.disconnect();
      m.source = m.gain = null;
    }
    m.status = status;
  },

  setMusicVolume(id, volume) {
    const m = Web.tracks[id];
    m.volume = volume;
    if (m.gain) m.gain.gain.value = volume;
  },

  setMusicPitch(id, pitch) {
    const m = Web.tracks[id];
    if (m.pitch === pitch) return;
    m.offset = Web.musicPosition(m);
    m.startedAt = Web.audio.currentTime;
    m.pitch = pitch;
    if (m.source) m.source.playbackRate.value = pitch;
  },

  // ---------------------------------------------------------------------------------------
  // The game keeps its best score in data/best.txt. Here that file is copied to and from
  // localStorage so it survives a reload.
  // ---------------------------------------------------------------------------------------
  loadBest() {
    try {
      const best = localStorage.getItem(Web.BEST_KEY);
      if (best === null) return;
      FS.mkdirTree('/data');
      FS.writeFile('/data/best.txt', best);
      Web.savedBest = best;
    } catch (e) {}
  },

  saveBest() {
    try {
      const best = FS.readFile('/data/best.txt', { encoding: 'utf8' });
      if (best === Web.savedBest) return;
      localStorage.setItem(Web.BEST_KEY, best);
      Web.savedBest = best;
    } catch (e) {}
  },
};

Module.preRun = [() => {
  Web.loadBest();
  setInterval(Web.saveBest, 1000);
  addEventListener('pagehide', Web.saveBest);
  addRunDependency('assets');
  Web.preload().finally(() => removeRunDependency('assets'));
}];
