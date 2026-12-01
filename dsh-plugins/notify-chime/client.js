window.__ModuleLoader__.load({
  id: '@local/notify-chime',
  factory(require) {
    const React = require('react');
    const { useEffect, useRef } = React;

    // A short figure in two notes: A5 then D6, sine, soft attack, 240 ms decay.
    const NOTES = [
      { frequency: 880.0, offset: 0.0 },
      { frequency: 1174.66, offset: 0.085 },
    ];
    const PEAK_GAIN = 0.09;

    let audio = null;

    function audioContext() {
      if (!audio) {
        const Constructor = window.AudioContext || window.webkitAudioContext;
        if (!Constructor) return null;
        audio = new Constructor();
      }
      return audio;
    }

    function playChime() {
      const context = audioContext();
      if (!context) return;
      if (context.state === 'suspended') context.resume();

      const start = context.currentTime;
      for (const note of NOTES) {
        const at = start + note.offset;
        const oscillator = context.createOscillator();
        const envelope = context.createGain();
        oscillator.type = 'sine';
        oscillator.frequency.setValueAtTime(note.frequency, at);
        envelope.gain.setValueAtTime(0.0001, at);
        envelope.gain.exponentialRampToValueAtTime(PEAK_GAIN, at + 0.012);
        envelope.gain.exponentialRampToValueAtTime(0.0001, at + 0.24);
        oscillator.connect(envelope).connect(context.destination);
        oscillator.start(at);
        oscillator.stop(at + 0.26);
      }
    }

    function Chime({ useSession }) {
      const running = useSession((snapshot) => snapshot.running);
      const previous = useRef(running);

      // Browsers keep an audio context suspended until the page is touched;
      // arm it on the first pointer or key event so the next chime is audible.
      useEffect(() => {
        const arm = () => {
          const context = audioContext();
          if (context && context.state === 'suspended') context.resume();
        };
        window.addEventListener('pointerdown', arm, { passive: true });
        window.addEventListener('keydown', arm);
        return () => {
          window.removeEventListener('pointerdown', arm);
          window.removeEventListener('keydown', arm);
        };
      }, []);

      useEffect(() => {
        if (previous.current && !running) playChime();
        previous.current = running;
      }, [running]);

      return null;
    }

    return {
      inject: ['slots'],
      apply(ctx) {
        ctx.slots.inject('conversation.session.header.actions', () =>
          ctx.slots.register(
            {
              name: 'conversation.session.header.actions',
              id: 'notify-chime',
              order: 900,
            },
            Chime,
          ),
        );
      },
    };
  },
});
