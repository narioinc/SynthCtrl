import type {SidebarsConfig} from '@docusaurus/plugin-content-docs';

const sidebars: SidebarsConfig = {
  docsSidebar: [
    {
      type: 'category',
      label: 'Getting Started',
      collapsed: false,
      items: ['intro', 'hardware', 'flashing', 'enclosure'],
    },
    {
      type: 'category',
      label: '8-Track Sequencer',
      collapsed: false,
      items: [
        'sequencer/overview',
        {
          type: 'category',
          label: 'Piano Roll (Keys & Chords)',
          items: [
            'sequencer/piano-roll/basics',
            'sequencer/piano-roll/expression',
            'sequencer/piano-roll/scales-ghosts',
          ],
        },
        {
          type: 'category',
          label: '8×8 Pad Matrix (Drums & Samples)',
          items: [
            'sequencer/pads/drum-pads',
            'sequencer/pads/step-euclidean',
            'sequencer/pads/isomorphic-scenes',
          ],
        },
        {
          type: 'category',
          label: 'Timing, Mixer & Song Mode',
          items: [
            'sequencer/arrangement/timing-engine',
            'sequencer/arrangement/mixer-channels',
            'sequencer/arrangement/song-mode',
          ],
        },
      ],
    },
    {
      type: 'category',
      label: 'Synth Presets (8 Slots)',
      collapsed: false,
      items: [
        'presets/overview',
        'presets/mvave-fm1-sloop',
        'presets/mvave-fm1-jiant',
        'presets/custom-slots',
      ],
    },
    {
      type: 'category',
      label: 'M-VAVE FM-1 Flasher',
      collapsed: false,
      items: [
        'fm1-flasher/overview',
        'fm1-flasher/fm1-modes',
        'fm1-flasher/backup-troubleshooting',
      ],
    },
    'architecture',
  ],
};

export default sidebars;
