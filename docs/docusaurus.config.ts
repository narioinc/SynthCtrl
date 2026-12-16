import {themes as prismThemes} from 'prism-react-renderer';
import type {Config} from '@docusaurus/types';
import type * as Preset from '@docusaurus/preset-classic';

const config: Config = {
  title: 'SynthCtrl',
  tagline: 'Standalone Dual-MCU USB MIDI Synth Sequencer (ESP32-P4 + ESP32-C6)',
  favicon: 'img/logo.svg',

  url: 'https://narioinc.github.io',
  baseUrl: '/SynthCtrl/',

  organizationName: 'narioinc',
  projectName: 'SynthCtrl',
  trailingSlash: false,

  onBrokenLinks: 'throw',
  onBrokenMarkdownLinks: 'warn',

  i18n: {
    defaultLocale: 'en',
    locales: ['en'],
  },

  presets: [
    [
      'classic',
      {
        docs: {
          sidebarPath: './sidebars.ts',
          editUrl: 'https://github.com/narioinc/SynthCtrl/tree/main/docs/',
        },
        blog: false,
        theme: {
          customCss: './src/css/custom.css',
        },
      } satisfies Preset.Options,
    ],
  ],

  themeConfig: {
    image: 'img/synthctrl-poster.svg',
    colorMode: {
      defaultMode: 'dark',
      disableSwitch: false,
      respectPrefersColorScheme: false,
    },
    navbar: {
      title: 'SynthCtrl',
      logo: {
        alt: 'SynthCtrl Logo',
        src: 'img/logo.svg',
      },
      items: [
        {
          type: 'docSidebar',
          sidebarId: 'docsSidebar',
          position: 'left',
          label: 'Docs',
        },
        {
          href: 'https://github.com/narioinc/SynthCtrl/releases',
          label: 'Releases',
          position: 'right',
        },
        {
          href: 'https://github.com/narioinc/SynthCtrl',
          label: 'GitHub',
          position: 'right',
        },
      ],
    },
    footer: {
      style: 'dark',
      links: [
        {
          title: 'Documentation',
          items: [
            {label: 'Introduction', to: '/docs/intro'},
            {label: 'Hardware & Pinout', to: '/docs/hardware'},
            {label: 'Flashing & OTA', to: '/docs/flashing'},
            {label: '8-Track Sequencer', to: '/docs/sequencer/overview'},
            {label: 'M-VAVE FM-1 & Presets', to: '/docs/presets/overview'},
          ],
        },
        {
          title: 'Project',
          items: [
            {label: 'GitHub Repository', href: 'https://github.com/narioinc/SynthCtrl'},
            {label: 'Firmware Releases', href: 'https://github.com/narioinc/SynthCtrl/releases'},
            {label: 'Waveshare ESP32-P4-WIFI6', href: 'https://docs.waveshare.com/ESP32-P4-WIFI6-DEV-KIT'},
          ],
        },
      ],
      copyright: `Copyright © ${new Date().getFullYear()} SynthCtrl Contributors. Built with Docusaurus.`,
    },
    prism: {
      theme: prismThemes.github,
      darkTheme: prismThemes.dracula,
      additionalLanguages: ['c', 'bash', 'json'],
    },
  } satisfies Preset.ThemeConfig,
};

export default config;
