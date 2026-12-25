// Plays the game's sound (44.1 kHz stereo) from a small reserve. The game and the sound card have different
// clocks, so the speed follows the reserve: by less than 1% normally, and down to 85% when the computer falls
// behind, because slower sound is less ugly than holes in it.
const TARGET = 3300;   // 75 ms
const LIMIT = 11025;   // 250 ms: beyond this the oldest sound is dropped

class GameSound extends AudioWorkletProcessor {
  constructor() {
    super();
    this.ring = new Float32Array(32768 * 2);
    this.written = 0;  // frames, ever
    this.read = 0;     // the same, with a fraction
    this.playing = false;
    this.gain = 0;     // fades at each start and stop: a sudden step is a click
    this.last = [0, 0];
    this.gaps = 0;
    this.blocks = 0;
    this.port.onmessage = ({ data }) => {
      for (let i = 0; i < data.length; i += 2) {
        const at = (this.written++ & 32767) * 2;
        this.ring[at] = data[i];
        this.ring[at + 1] = data[i + 1];
      }
      if (this.written - this.read > LIMIT) this.read = this.written - TARGET;
    };
  }

  process(_inputs, [output]) {
    const left = output[0];
    const right = output[1] || output[0];
    const reserve = this.written - this.read;
    if (!this.playing && reserve >= TARGET) this.playing = true;
    let speed = 1 + Math.max(-0.008, Math.min(0.008, (reserve - TARGET) / TARGET * 0.008));
    if (reserve < TARGET / 3) speed = 0.85 + 0.14 * reserve / (TARGET / 3);
    const step = 44100 / sampleRate * speed;
    for (let i = 0; i < left.length; i++) {
      if (this.playing && this.written - this.read < 2) { this.playing = false; this.gaps++; }
      if (this.playing) {
        const whole = Math.floor(this.read);
        const part = this.read - whole;
        const a = (whole & 32767) * 2;
        const b = ((whole + 1) & 32767) * 2;
        this.last[0] = this.ring[a] + (this.ring[b] - this.ring[a]) * part;
        this.last[1] = this.ring[a + 1] + (this.ring[b + 1] - this.ring[a + 1]) * part;
        this.read += step;
      }
      this.gain = Math.max(0, Math.min(1, this.gain + (this.playing ? 0.004 : -0.004)));
      left[i] = this.last[0] * this.gain;
      right[i] = this.last[1] * this.gain;
    }
    if (++this.blocks % 128 === 0) this.port.postMessage({ gaps: this.gaps, reserve: Math.round(reserve / 44.1) });
    return true;
  }
}
registerProcessor("game-sound", GameSound);
